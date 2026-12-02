r"""Streaming complet Gaia DR4 (`Gaia/gdr4/GaiaSource/`, 2 813 VOParquet / ~586 Go SI).

Télécharge chaque partition Parquet dans un petit tampon local (`tampon/`), vérifie son MD5,
extrait immédiatement vers le stockage de destination (Google Drive `G:\...\archives\gaia_dr4`
détecté via `donnees/pc/tuiles_dossier.txt`, sinon dossier local) :
  - Jeu A : parallaxe > 0 et parallax / parallax_error > 10  -> `flux_a/<shard>.npz`
  - Jeu B : parallaxe > 0 et 5 < parallax / parallax_error <= 10 -> `flux_b/<shard>.npz`
  - Jeu C : toutes les sources avec magnitude G accumulées en HEALPix NESTED ordre 7
            (`hp7 = source_id >> 45`, 196 608 cellules) -> `flux_c_healpix7.npz`
puis supprime immédiatement le `.parquet` brut de `tampon/` afin de maintenir l'empreinte
sur `C:` minimale (`< 2 Go`) et de préserver au moins 150 Go libres sur `C:`.

Usage :
  python pipeline/natif/gaia_dr4_flux_complet.py [--simultanes 4] [--max-lots 0]
"""
from __future__ import annotations

import argparse
import concurrent.futures as cf
import datetime as dt
import glob
import json
import os
import shutil
import sqlite3
import sys
import tempfile
import threading
import time

import numpy as np
import pyarrow.parquet as pq

_ICI = os.path.dirname(os.path.abspath(__file__))
if _ICI not in sys.path:
    sys.path.insert(0, _ICI)

from gaia_dr4_cdn import (  # noqa: E402
    ConfigDR4,
    PAUSE_FICHIER,
    SEUIL_ESPACE_DISQUE_GO,
    attendre_fin_pause,
    ecrire_avancement,
    parser_liste_sommes,
    verifier_espace_disque,
)
from gaia_dr4_paliers import KeepAliveFetcher  # noqa: E402

HOTE_CDN = 'cdn.gea.esac.esa.int'
PREFIXE_GAIA_SOURCE = 'Gaia/gdr4/GaiaSource/'
HEALPIX_ORDRE = 7
N_HEALPIX_C = 12 * (4 ** HEALPIX_ORDRE)  # 196 608 cellules NESTED ordre 7

DEFAUT_BASE_DIR = r'C:\tmp\natif\gaia_dr4'
DEFAUT_PC_DIR = os.path.normpath(os.path.join(_ICI, '..', '..', 'donnees', 'pc'))
DEFAUT_AVANCEMENT = os.path.join(DEFAUT_PC_DIR, 'avancement', 'gaia_dr4.txt')

COLONNES_SHARD = [
    'source_id', 'ra', 'dec', 'parallax', 'parallax_error',
    'pmra', 'pmdec', 'phot_g_mean_mag', 'bp_rp', 'ruwe',
]


def resoudre_dossier_drive_dr4(pc_dir: str = DEFAUT_PC_DIR) -> str | None:
    """Résout `<parent de tuiles_dossier.txt>/archives/gaia_dr4` sans chemin personnel figé dans le code."""
    tuiles_txt = os.path.join(pc_dir, 'tuiles_dossier.txt')
    if not os.path.exists(tuiles_txt):
        return None
    with open(tuiles_txt, 'r', encoding='utf-8', errors='replace') as f:
        ligne = ''
        for raw in f:
            s = raw.strip()
            if s:
                ligne = s
                break
    if not ligne:
        return None
    parent = os.path.dirname(ligne.rstrip('/\\'))
    if not parent or not os.path.isdir(parent):
        return None
    return os.path.join(parent, 'archives', 'gaia_dr4')


def compter_operations_drivefs() -> int:
    """Lit en lecture seule le nombre d'opérations en attente dans Drive pour ordinateur (DriveFS)."""
    motif = os.path.expandvars(r'%LOCALAPPDATA%\Google\DriveFS\*\metadata_sqlite_db')
    dbs = sorted(glob.glob(motif))
    if not dbs:
        return 0
    for db in dbs:
        try:
            conn = sqlite3.connect(f'file:{db}?mode=ro', uri=True, timeout=2.0)
            try:
                row = conn.execute('SELECT count(*) FROM operations').fetchone()
                return int(row[0]) if row else 0
            finally:
                conn.close()
        except sqlite3.Error:
            continue
    return 0


def attendre_file_drivefs(
    tampon_dir: str,
    *,
    seuil_ops: int = 150,
    min_libre_go: float = SEUIL_ESPACE_DISQUE_GO,
    sortie_dir: str | None = None,
    min_drive_libre_go: float = 50.0,
) -> float:
    """Freine si la file DriveFS dépasse `seuil_ops` ou si l'espace libre passe sous le seuil."""
    while True:
        libre_c = verifier_espace_disque(tampon_dir, min_libre_go)
        if sortie_dir and os.path.exists(sortie_dir):
            verifier_espace_disque(sortie_dir, min_drive_libre_go)
        ops = compter_operations_drivefs() if seuil_ops > 0 else 0
        if ops <= seuil_ops:
            return libre_c
        print(f'  [DriveFS] {ops} opérations en file (seuil {seuil_ops}), C: libre={libre_c:.1f} Go — pause 10 s', flush=True)
        time.sleep(10)


def copier_vers_drive_atomique(src_local: str, dst_cible: str) -> int:
    """Copie un fichier local vers `dst_cible` avec `.part`, contrôle de taille et renommage atomique."""
    os.makedirs(os.path.dirname(os.path.abspath(dst_cible)), exist_ok=True)
    taille = os.path.getsize(src_local)
    part = dst_cible + '.part'
    shutil.copyfile(src_local, part)
    for _ in range(60):
        if os.path.exists(part) and os.path.getsize(part) == taille:
            break
        time.sleep(1)
    if not os.path.exists(part) or os.path.getsize(part) != taille:
        raise IOError(f'Taille divergente après copie Drive pour {dst_cible}')
    os.replace(part, dst_cible)
    return taille


def _ecrire_json_atomique(chemin: str, donnees: dict) -> None:
    os.makedirs(os.path.dirname(os.path.abspath(chemin)), exist_ok=True)
    tmp = chemin + '.partiel'
    with open(tmp, 'w', encoding='utf-8') as f:
        json.dump(donnees, f, ensure_ascii=False, indent=2)
    os.replace(tmp, chemin)


def healpix_nested_ordre7(source_ids: np.ndarray) -> np.ndarray:
    """Extrait l'indice HEALPix NESTED ordre 7 (`0..196607`) depuis le `source_id` Gaia DR3/DR4."""
    return np.right_shift(source_ids.astype(np.uint64), np.uint64(45))


def traiter_shard_parquet(
    chemin_parquet: str,
    flux_a_dir: str,
    flux_b_dir: str,
    stem: str,
    *,
    staging_dir: str | None = None,
) -> dict[str, np.ndarray | int]:
    """Lit un `.parquet` GaiaSource, écrit `flux_a`/`flux_b` et renvoie les accumulateurs HEALPix ordre 7."""
    dispo = set(pq.read_schema(chemin_parquet).names)
    cols = [c for c in COLONNES_SHARD if c in dispo]
    tb = pq.read_table(chemin_parquet, columns=cols)
    n_total = int(tb.num_rows)

    def _col(nom: str, dtype) -> np.ndarray:
        if nom in tb.column_names:
            return tb[nom].to_numpy(zero_copy_only=False).astype(dtype)
        return np.full(n_total, np.nan, dtype=dtype)

    sid = _col('source_id', np.int64)
    ra = _col('ra', np.float64)
    dec = _col('dec', np.float64)
    plx = _col('parallax', np.float32)
    plx_err = _col('parallax_error', np.float32)
    pmra = _col('pmra', np.float32)
    pmdec = _col('pmdec', np.float32)
    g = _col('phot_g_mean_mag', np.float32)
    bprp = _col('bp_rp', np.float32)
    ruwe = _col('ruwe', np.float32)

    g_ok = np.isfinite(g)
    plx_pos = g_ok & np.isfinite(plx) & (plx > 0) & np.isfinite(plx_err) & (plx_err > 0)
    poe = np.zeros(n_total, dtype=np.float32)
    poe[plx_pos] = plx[plx_pos] / plx_err[plx_pos]

    masque_a = plx_pos & (poe > 10.0)
    masque_b = plx_pos & (poe > 5.0) & (poe <= 10.0)

    def _sauver_jeu(dossier: str, masque: np.ndarray, tag: str) -> int:
        if not masque.any():
            return 0
        os.makedirs(dossier, exist_ok=True)
        cible = os.path.join(dossier, f'{stem}.npz')
        if staging_dir:
            os.makedirs(staging_dir, exist_ok=True)
            fd, tmp_local = tempfile.mkstemp(prefix=f'{stem}_{tag}_', suffix='.npz', dir=staging_dir)
            os.close(fd)
            try:
                np.savez_compressed(
                    tmp_local,
                    source_id=sid[masque],
                    ra=ra[masque],
                    dec=dec[masque],
                    parallax=plx[masque],
                    parallax_error=plx_err[masque],
                    pmra=pmra[masque],
                    pmdec=pmdec[masque],
                    phot_g_mean_mag=g[masque],
                    bp_rp=bprp[masque],
                    ruwe=ruwe[masque],
                )
                copier_vers_drive_atomique(tmp_local, cible)
            finally:
                if os.path.exists(tmp_local):
                    os.unlink(tmp_local)
        else:
            tmp = os.path.join(dossier, f'{stem}.tmp.npz')
            np.savez_compressed(
                tmp,
                source_id=sid[masque],
                ra=ra[masque],
                dec=dec[masque],
                parallax=plx[masque],
                parallax_error=plx_err[masque],
                pmra=pmra[masque],
                pmdec=pmdec[masque],
                phot_g_mean_mag=g[masque],
                bp_rp=bprp[masque],
                ruwe=ruwe[masque],
            )
            os.replace(tmp, cible)
        return int(masque.sum())

    n_a = _sauver_jeu(flux_a_dir, masque_a, 'a')
    n_b = _sauver_jeu(flux_b_dir, masque_b, 'b')

    c_count = np.zeros(N_HEALPIX_C, dtype=np.uint64)
    c_flux_g = np.zeros(N_HEALPIX_C, dtype=np.float64)
    c_count_bprp = np.zeros(N_HEALPIX_C, dtype=np.uint64)
    c_flux_g_bprp = np.zeros(N_HEALPIX_C, dtype=np.float64)

    if g_ok.any():
        hp = healpix_nested_ordre7(sid[g_ok])
        valide_hp = hp < N_HEALPIX_C
        if valide_hp.any():
            hp_v = hp[valide_hp]
            g_v = g[g_ok][valide_hp].astype(np.float64)
            bprp_v = bprp[g_ok][valide_hp].astype(np.float64)
            fg = np.power(10.0, -0.4 * g_v)
            c_count = np.bincount(hp_v, minlength=N_HEALPIX_C).astype(np.uint64)
            c_flux_g = np.bincount(hp_v, weights=fg, minlength=N_HEALPIX_C)
            m_col = np.isfinite(bprp_v)
            if m_col.any():
                c_count_bprp = np.bincount(hp_v[m_col], minlength=N_HEALPIX_C).astype(np.uint64)
                c_flux_g_bprp = np.bincount(hp_v[m_col], weights=fg[m_col] * bprp_v[m_col], minlength=N_HEALPIX_C)

    return {
        'n_total': n_total,
        'n_a': n_a,
        'n_b': n_b,
        'c_count': c_count,
        'c_flux_g': c_flux_g,
        'c_count_bprp': c_count_bprp,
        'c_flux_g_bprp': c_flux_g_bprp,
    }


def sauvegarder_healpix_c(
    chemin: str,
    c_count: np.ndarray,
    c_flux_g: np.ndarray,
    c_count_bprp: np.ndarray,
    c_flux_g_bprp: np.ndarray,
) -> None:
    os.makedirs(os.path.dirname(os.path.abspath(chemin)), exist_ok=True)
    tmp = chemin + '.tmp.npz'
    np.savez_compressed(
        tmp,
        healpix_ordre=np.int32(HEALPIX_ORDRE),
        count=c_count,
        flux_g=c_flux_g,
        count_bprp=c_count_bprp,
        flux_g_bprp=c_flux_g_bprp,
    )
    os.replace(tmp, chemin)


def executer_streaming(
    *,
    base_dir: str = DEFAUT_BASE_DIR,
    tampon_dir: str | None = None,
    sortie_dir: str | None = None,
    avancement_fichier: str = DEFAUT_AVANCEMENT,
    pause_fichier: str = PAUSE_FICHIER,
    simultanes: int = 4,
    max_lots: int = 0,
    min_libre_go: float = SEUIL_ESPACE_DISQUE_GO,
    seuil_drivefs_ops: int = 150,
) -> dict:
    tampon_dir = tampon_dir or os.path.join(base_dir, 'tampon')
    if sortie_dir is None:
        if os.path.abspath(base_dir) == os.path.abspath(DEFAUT_BASE_DIR):
            sortie_dir = resoudre_dossier_drive_dr4(DEFAUT_PC_DIR) or base_dir
        else:
            sortie_dir = base_dir

    flux_a_dir = os.path.join(sortie_dir, 'flux_a')
    flux_b_dir = os.path.join(sortie_dir, 'flux_b')
    prog_path = os.path.join(sortie_dir, 'progression.json')
    healpix_path = os.path.join(sortie_dir, 'flux_c_healpix7.npz')
    os.makedirs(tampon_dir, exist_ok=True)
    os.makedirs(flux_a_dir, exist_ok=True)
    os.makedirs(flux_b_dir, exist_ok=True)

    utilise_drive = os.path.splitdrive(tampon_dir)[0].upper() != os.path.splitdrive(sortie_dir)[0].upper() or (
        'drive' in sortie_dir.lower()
    )
    staging = tampon_dir if utilise_drive else None

    cfg = ConfigDR4(min_libre_go=min_libre_go, pause_fichier=pause_fichier, avancement_fichier=avancement_fichier)
    fetcher = KeepAliveFetcher(HOTE_CDN)
    md5_txt = fetcher.get_bytes('/' + PREFIXE_GAIA_SOURCE + '_MD5SUM.txt')
    entrees = parser_liste_sommes(md5_txt.decode('utf-8', 'replace'))
    parquets = [(rel, h) for rel, h in entrees if rel.endswith('.parquet')]
    total_shards = len(parquets)
    if total_shards == 0:
        raise RuntimeError('Aucune partition .parquet trouvée dans GaiaSource/_MD5SUM.txt')

    progression: dict = {
        'jeu': 'GaiaSource (Gaia DR4 complet)',
        'sortie_dir': sortie_dir,
        'total_lots': total_shards,
        'lots_termines': [],
        'sources_lues': 0,
        'sources_a': 0,
        'sources_b': 0,
        'octets_bruts_telecharges': 0,
        'debut': time.strftime('%Y-%m-%dT%H:%M:%SZ', time.gmtime()),
        'maj': time.strftime('%Y-%m-%dT%H:%M:%SZ', time.gmtime()),
        'etat': 'en cours',
    }
    if os.path.exists(prog_path):
        with open(prog_path, 'r', encoding='utf-8') as f:
            progression.update(json.load(f))
            progression['total_lots'] = total_shards
            progression['sortie_dir'] = sortie_dir

    faits_set = set(progression.get('lots_termines', []))
    c_count = np.zeros(N_HEALPIX_C, dtype=np.uint64)
    c_flux_g = np.zeros(N_HEALPIX_C, dtype=np.float64)
    c_count_bprp = np.zeros(N_HEALPIX_C, dtype=np.uint64)
    c_flux_g_bprp = np.zeros(N_HEALPIX_C, dtype=np.float64)
    if os.path.exists(healpix_path):
        with np.load(healpix_path) as z:
            c_count = z['count'].astype(np.uint64)
            c_flux_g = z['flux_g'].astype(np.float64)
            c_count_bprp = z['count_bprp'].astype(np.uint64)
            c_flux_g_bprp = z['flux_g_bprp'].astype(np.float64)

    restants = [(rel, h) for rel, h in parquets if rel not in faits_set]
    if max_lots > 0:
        restants = restants[:max_lots]

    debut_ts = float(progression.get('debut_epoch', time.time()))
    progression['debut_epoch'] = debut_ts
    ecrire_avancement(
        avancement_fichier,
        nom='Gaia DR4 complet (flux -> Drive)',
        fait=len(faits_set),
        total=total_shards,
        unite='lots',
        debut=debut_ts,
        etat='en cours' if restants else 'fini',
        detail=f'dest={sortie_dir} A={progression["sources_a"]:,} B={progression["sources_b"]:,}',
    )

    verrou = threading.Lock()
    compteur_session = {'faits': 0}

    def _traiter_un(item: tuple[str, str]) -> str:
        rel, attendu_md5 = item
        if pause_fichier:
            attendre_fin_pause(cfg)
        if utilise_drive:
            attendre_file_drivefs(
                tampon_dir,
                seuil_ops=seuil_drivefs_ops,
                min_libre_go=min_libre_go,
                sortie_dir=sortie_dir,
            )
        else:
            verifier_espace_disque(tampon_dir, min_libre_go)
        nom_fichier = os.path.basename(rel)
        stem = os.path.splitext(nom_fichier)[0]
        chemin_pq = os.path.join(tampon_dir, nom_fichier)
        url_path = '/' + PREFIXE_GAIA_SOURCE + rel.lstrip('/')
        nb = fetcher.download_verified(url_path, chemin_pq, attendu_md5)
        taille = nb if nb >= 0 else os.path.getsize(chemin_pq)

        try:
            res = traiter_shard_parquet(chemin_pq, flux_a_dir, flux_b_dir, stem, staging_dir=staging)
        finally:
            if os.path.exists(chemin_pq):
                os.unlink(chemin_pq)

        with verrou:
            nonlocal c_count, c_flux_g, c_count_bprp, c_flux_g_bprp
            c_count += res['c_count']
            c_flux_g += res['c_flux_g']
            c_count_bprp += res['c_count_bprp']
            c_flux_g_bprp += res['c_flux_g_bprp']
            faits_set.add(rel)
            progression['lots_termines'] = sorted(faits_set)
            progression['sources_lues'] += int(res['n_total'])
            progression['sources_a'] += int(res['n_a'])
            progression['sources_b'] += int(res['n_b'])
            progression['octets_bruts_telecharges'] += int(taille)
            progression['maj'] = dt.datetime.now(dt.timezone.utc).strftime('%Y-%m-%dT%H:%M:%SZ')
            compteur_session['faits'] += 1
            if len(faits_set) >= total_shards:
                progression['etat'] = 'fini'
            if compteur_session['faits'] % 10 == 0 or len(faits_set) >= total_shards:
                sauvegarder_healpix_c(healpix_path, c_count, c_flux_g, c_count_bprp, c_flux_g_bprp)
            _ecrire_json_atomique(prog_path, progression)
            ecrire_avancement(
                avancement_fichier,
                nom='Gaia DR4 complet (flux -> Drive)',
                fait=len(faits_set),
                total=total_shards,
                unite='lots',
                debut=debut_ts,
                etat='fini' if len(faits_set) >= total_shards else 'en cours',
                detail=f'lues={progression["sources_lues"]:,} A={progression["sources_a"]:,} B={progression["sources_b"]:,}',
            )
        return rel

    if restants:
        with cf.ThreadPoolExecutor(max_workers=max(1, simultanes)) as ex:
            futs = [ex.submit(_traiter_un, it) for it in restants]
            for fut in cf.as_completed(futs):
                rel = fut.result()
                if len(faits_set) % 25 == 0 or len(faits_set) == total_shards or max_lots > 0:
                    libre = verifier_espace_disque(tampon_dir, min_libre_go)
                    print(
                        f'  [GaiaSource] {len(faits_set)}/{total_shards} lots ({rel}) | '
                        f'lues={progression["sources_lues"]:,} A={progression["sources_a"]:,} '
                        f'B={progression["sources_b"]:,} | C: libre={libre:.1f} Go -> {sortie_dir}',
                        flush=True,
                    )

    sauvegarder_healpix_c(healpix_path, c_count, c_flux_g, c_count_bprp, c_flux_g_bprp)
    progression['etat'] = 'fini' if len(faits_set) >= total_shards else 'en pause'
    _ecrire_json_atomique(prog_path, progression)
    ecrire_avancement(
        avancement_fichier,
        nom='Gaia DR4 complet (flux -> Drive)',
        fait=len(faits_set),
        total=total_shards,
        unite='lots',
        debut=debut_ts,
        etat='fini' if len(faits_set) >= total_shards else 'en cours',
        detail=f'lues={progression["sources_lues"]:,} A={progression["sources_a"]:,} B={progression["sources_b"]:,}',
    )
    return progression


def main() -> None:
    p = argparse.ArgumentParser(description='Streaming résumable GaiaSource DR4 -> Google Drive')
    p.add_argument('--simultanes', type=int, default=4, help='Téléchargements parallèles (défaut : 4)')
    p.add_argument('--max-lots', type=int, default=0, help='Borner le nombre de lots pour essai (0 = tous)')
    p.add_argument('--base-dir', default=DEFAUT_BASE_DIR)
    p.add_argument('--tampon-dir', default=None)
    p.add_argument('--sortie-dir', default=None, help='Destination finale (défaut : résolue depuis tuiles_dossier.txt)')
    p.add_argument('--avancement-fichier', default=DEFAUT_AVANCEMENT)
    p.add_argument('--pause-fichier', default=PAUSE_FICHIER)
    p.add_argument('--seuil-drivefs-ops', type=int, default=150)
    args = p.parse_args()
    executer_streaming(
        base_dir=args.base_dir,
        tampon_dir=args.tampon_dir,
        sortie_dir=args.sortie_dir,
        avancement_fichier=args.avancement_fichier,
        pause_fichier=args.pause_fichier,
        simultanes=args.simultanes,
        max_lots=args.max_lots,
        seuil_drivefs_ops=args.seuil_drivefs_ops,
    )


if __name__ == '__main__':
    main()
