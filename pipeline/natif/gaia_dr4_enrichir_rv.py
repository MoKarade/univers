"""Enrichit `gaia.bin` (`UNIVGAI1`) avec les vitesses radiales et mouvements propres 66 mois de Gaia DR4 (`GaiaSourceWithRv`).

Préserve exactement l'octree, les feuilles, les positions (x, y, z), magnitudes absolues, couleurs,
rééquilibrage (bits 2-7 de `f` et colonne `dm` des vitesses) et résumés. Seules les vitesses 3D
`(vx, vy, vz)` au pas `V_PAS = 0.05` km/s et les bits `0` (`kVitesseRadiale`) et `1` (`kOrbiteFiable`)
sont mis à jour pour les `source_id` appariés dans `gaia_ids.bin` (`UNIVIDS1`).

Usage :
  python pipeline/natif/gaia_dr4_enrichir_rv.py
"""
from __future__ import annotations

import datetime as dt
import glob
import json
import math
import os
import shutil
import struct
import sys
import time

import numpy as np
import pyarrow.parquet as pq

LY_PER_PC = 3.2615638
EPS = math.radians(84381.448 / 3600.0)
KAPPA = 4.740470446
V_PAS = 0.05
SEUIL_VITESSE = 10.0

DEFAUT_GAIA_DIR = r'C:\tmp\natif\gaia'
DEFAUT_RV_DIR = r'C:\tmp\natif\gaia_dr4\palier2\gaia_rv'
DEFAUT_SORTIE_DR4 = r'C:\tmp\natif\gaia_dr4\gaia.bin'
DEFAUT_PC_DIR = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'donnees', 'pc'))

DTYPE_ETOILE = np.dtype([('x', '<f4'), ('y', '<f4'), ('z', '<f4'), ('m', '<f2'), ('c', 'u1'), ('f', 'u1')])


def _aligner64(n: int) -> int:
    return ((n + 63) // 64) * 64


def calculer_vitesses_ecliptiques(
    ra_deg: np.ndarray,
    dec_deg: np.ndarray,
    plx_mas: np.ndarray,
    plx_err: np.ndarray,
    pmra: np.ndarray,
    pmra_err: np.ndarray,
    pmdec: np.ndarray,
    pmdec_err: np.ndarray,
    rv_kms: np.ndarray,
    rv_err: np.ndarray,
    seuil_kms: float = SEUIL_VITESSE,
) -> tuple[np.ndarray, np.ndarray]:
    """Calcule `(vel_i16[N, 3], fiable_bool[N])` en écliptique J2000 selon `gaia_convertir.py`."""
    ra = np.radians(ra_deg.astype(np.float64))
    de = np.radians(dec_deg.astype(np.float64))
    plx = plx_mas.astype(np.float64)
    ca, sa, cd, sd = np.cos(ra), np.sin(ra), np.cos(de), np.sin(de)
    ce, se = math.cos(EPS), math.sin(EPS)

    va = KAPPA * pmra.astype(np.float64) / plx
    vd = KAPPA * pmdec.astype(np.float64) / plx
    vr = rv_kms.astype(np.float64)

    vx_icrs = vr * cd * ca - va * sa - vd * sd * ca
    vy_icrs = vr * cd * sa + va * ca - vd * sd * sa
    vz_icrs = vr * sd + vd * cd

    vx = vx_icrs
    vy = ce * vy_icrs + se * vz_icrs
    vz = -se * vy_icrs + ce * vz_icrs
    v = np.stack([vx, vy, vz], axis=1)
    vel_i16 = np.clip(np.rint(v / V_PAS), -32767, 32767).astype('<i2')

    vt = np.hypot(va, vd)
    s_vt2 = (KAPPA / plx) ** 2 * (pmra_err.astype(np.float64) ** 2 + pmdec_err.astype(np.float64) ** 2) + (
        vt * plx_err.astype(np.float64) / plx
    ) ** 2
    s_v = np.sqrt(s_vt2 + rv_err.astype(np.float64) ** 2)
    fiable = np.isfinite(s_v) & (s_v < seuil_kms)
    return vel_i16, fiable


def lire_gaia_ids(chemin_ids: str, n_attendu: int) -> np.ndarray:
    """Charge `gaia_ids.bin` (`UNIVIDS1` + `u64 n` + `i64[n]`)."""
    with open(chemin_ids, 'rb') as f:
        entete = f.read(16)
    if len(entete) < 16 or entete[:8] != b'UNIVIDS1':
        raise ValueError(f'En-tête UNIVIDS1 invalide dans {chemin_ids}')
    (n_ids,) = struct.unpack('<Q', entete[8:16])
    if n_ids != n_attendu:
        raise ValueError(f'{chemin_ids} contient {n_ids} IDs, attendu {n_attendu}')
    return np.memmap(chemin_ids, dtype='<i8', mode='r', offset=16, shape=(n_ids,))


def compter_rv_voisinage_10pc(rec: np.memmap, feuilles: np.memmap, r_ly: float = 10.0 * LY_PER_PC) -> tuple[int, int]:
    """Reproduit exactement `completude::lireGaiaVoisinage` sur les feuilles à < 10 pc."""
    r2 = r_ly * r_ly
    n10 = 0
    vr10 = 0
    for fe in feuilles:
        mn = fe['min'].astype(np.float64)
        mx = fe['max'].astype(np.float64)
        n = int(fe['n'])
        if n == 0:
            continue
        clamped = np.clip(0.0, mn, mx)
        if float(np.dot(clamped, clamped)) >= r2:
            continue
        lo = int(fe['premier'])
        sub = rec[lo:lo + n]
        p = np.stack([sub['x'], sub['y'], sub['z']], axis=1).astype(np.float64)
        dans = (p[:, 0] ** 2 + p[:, 1] ** 2 + p[:, 2] ** 2) < r2
        n10 += int(dans.sum())
        vr10 += int((dans & ((sub['f'] & 1) != 0)).sum())
    return n10, vr10


def enrichir_binaire(
    gaia_bin_src: str,
    gaia_ids_bin: str,
    rv_dir: str,
    gaia_bin_dst: str,
    *,
    hardlink_targets: list[str] | None = None,
    backup_dr3: str | None = None,
) -> dict[str, int | float | str]:
    t0 = time.time()
    os.makedirs(os.path.dirname(os.path.abspath(gaia_bin_dst)), exist_ok=True)
    partiel = gaia_bin_dst + '.partiel'
    if os.path.exists(partiel):
        os.unlink(partiel)

    with open(gaia_bin_src, 'rb') as f:
        head = f.read(4096)
    if len(head) < 4096 or head[:8] != b'UNIVGAI1':
        raise ValueError(f'En-tête UNIVGAI1 invalide : {gaia_bin_src}')
    n_stars = int(struct.unpack('<Q', head[8:16])[0])
    leaf_count = int(struct.unpack('<I', head[16:20])[0])

    off_leaves = 4096
    off_stars = off_leaves + _aligner64(leaf_count * 48)
    off_vel = off_stars + _aligner64(n_stars * 16)
    taille_src = os.path.getsize(gaia_bin_src)
    if taille_src < off_vel + n_stars * 8:
        raise ValueError(f'Fichier gaia.bin tronqué ({taille_src} < {off_vel + n_stars * 8})')

    print(f'[1/4] Chargement des {n_stars:,} source_id et construction de l index trié...')
    ids = lire_gaia_ids(gaia_ids_bin, n_stars)
    ids_mem = np.asarray(ids, dtype='<i8')
    ordre = np.argsort(ids_mem, kind='quicksort')
    ids_tries = ids_mem[ordre]
    del ids_mem, ids

    print(f'[2/4] Copie de travail -> {partiel} ({taille_src / 1e9:.2f} Go)...')
    shutil.copy2(gaia_bin_src, partiel)

    dtype_leaf = np.dtype([('min', '<f4', 3), ('n', '<u4'), ('max', '<f4', 3), ('r0', '<u4'), ('premier', '<u8'), ('r1', '<u8')])
    feuilles = np.memmap(partiel, dtype=dtype_leaf, mode='r', offset=off_leaves, shape=(leaf_count,))
    rec = np.memmap(partiel, dtype=DTYPE_ETOILE, mode='r+', offset=off_stars, shape=(n_stars,))
    vel = np.memmap(partiel, dtype='<i2', mode='r+', offset=off_vel, shape=(n_stars, 4))

    rv_avant = int(((rec['f'] & 1) != 0).sum())
    fiable_avant = int(((rec['f'] & 2) != 0).sum())
    n10_avant, vr10_avant = compter_rv_voisinage_10pc(rec, feuilles)
    print(f'      Avant DR4 : RV={rv_avant:,} | Fiables={fiable_avant:,} | 10 pc: {n10_avant} étoiles dont {vr10_avant} avec RV')

    parquets = sorted(glob.glob(os.path.join(rv_dir, '**', '*.parquet'), recursive=True))
    if not parquets:
        raise FileNotFoundError(f'Aucun fichier .parquet dans {rv_dir}')

    cols = [
        'source_id', 'ra', 'dec', 'parallax', 'parallax_error',
        'pmra', 'pmra_error', 'pmdec', 'pmdec_error',
        'radial_velocity', 'radial_velocity_error',
    ]
    total_lignes_dr4 = 0
    total_matches = 0
    print(f'[3/4] Parcours de {len(parquets)} fichiers GaiaSourceWithRv...')
    for idx_f, pq_path in enumerate(parquets, 1):
        tb = pq.read_table(pq_path, columns=cols)
        total_lignes_dr4 += tb.num_rows
        sids = tb['source_id'].to_numpy(zero_copy_only=False).astype(np.int64)
        plx = tb['parallax'].to_numpy(zero_copy_only=False).astype(np.float64)
        pmra = tb['pmra'].to_numpy(zero_copy_only=False).astype(np.float64)
        pmdec = tb['pmdec'].to_numpy(zero_copy_only=False).astype(np.float64)
        rv = tb['radial_velocity'].to_numpy(zero_copy_only=False).astype(np.float64)

        valide = np.isfinite(plx) & (plx > 0.0) & np.isfinite(pmra) & np.isfinite(pmdec) & np.isfinite(rv)
        if not valide.any():
            continue

        sids_v = sids[valide]
        pos = np.searchsorted(ids_tries, sids_v)
        dans_bornes = pos < n_stars
        pos_b = np.where(dans_bornes, pos, 0)
        correspond = dans_bornes & (ids_tries[pos_b] == sids_v)
        if not correspond.any():
            continue

        cibles = ordre[pos_b[correspond]]
        total_matches += len(cibles)

        sel = np.nonzero(valide)[0][correspond]
        vel_i16, fiable = calculer_vitesses_ecliptiques(
            tb['ra'].to_numpy(zero_copy_only=False)[sel],
            tb['dec'].to_numpy(zero_copy_only=False)[sel],
            plx[sel],
            tb['parallax_error'].to_numpy(zero_copy_only=False)[sel],
            pmra[sel],
            tb['pmra_error'].to_numpy(zero_copy_only=False)[sel],
            pmdec[sel],
            tb['pmdec_error'].to_numpy(zero_copy_only=False)[sel],
            rv[sel],
            tb['radial_velocity_error'].to_numpy(zero_copy_only=False)[sel],
        )
        vel[cibles, :3] = vel_i16
        f_old = rec['f'][cibles]
        rec['f'][cibles] = (f_old & np.uint8(0xFC)) | np.uint8(1) | (fiable.astype(np.uint8) << 1)

        if idx_f % 200 == 0 or idx_f == len(parquets):
            print(f'      [{idx_f}/{len(parquets)}] {total_lignes_dr4:,} étoiles DR4 lues, {total_matches:,} enrichies')

    rv_apres = int(((rec['f'] & 1) != 0).sum())
    fiable_apres = int(((rec['f'] & 2) != 0).sum())
    n10_apres, vr10_apres = compter_rv_voisinage_10pc(rec, feuilles)

    rec.flush()
    vel.flush()
    del feuilles, rec, vel

    os.replace(partiel, gaia_bin_dst)

    if backup_dr3 and os.path.exists(gaia_bin_src) and not os.path.exists(backup_dr3):
        os.link(gaia_bin_src, backup_dr3)

    if hardlink_targets:
        for cible in hardlink_targets:
            os.makedirs(os.path.dirname(os.path.abspath(cible)), exist_ok=True)
            tmp_link = cible + '.dr4lien'
            if os.path.exists(tmp_link):
                os.unlink(tmp_link)
            os.link(gaia_bin_dst, tmp_link)
            os.replace(tmp_link, cible)

    duree = round(time.time() - t0, 1)
    resume = {
        'etoiles_gaia_bin': int(n_stars),
        'lignes_dr4_rv_lues': int(total_lignes_dr4),
        'etoiles_enrichies_dr4': int(total_matches),
        'rv_avant': int(rv_avant),
        'rv_apres': int(rv_apres),
        'orbite_fiable_avant': int(fiable_avant),
        'orbite_fiable_apres': int(fiable_apres),
        'voisinage_10pc_etoiles': int(n10_apres),
        'voisinage_10pc_rv_avant': int(vr10_avant),
        'voisinage_10pc_rv_apres': int(vr10_apres),
        'duree_s': duree,
    }
    print(f'[4/4] Terminé en {duree} s -> {resume}')
    return resume


def main() -> None:
    gaia_dir = DEFAUT_GAIA_DIR
    rv_dir = DEFAUT_RV_DIR
    dst = DEFAUT_SORTIE_DR4
    pc_dir = DEFAUT_PC_DIR
    gaia_src = os.path.join(gaia_dir, 'gaia.bin')
    gaia_ids = os.path.join(gaia_dir, 'gaia_ids.bin')
    backup = os.path.join(gaia_dir, 'gaia.bin.dr3.bak')

    # Important : sauvegarder d'abord si gaia_src pointe encore vers DR3 (st_nlink = 12),
    # puis créer dst et remplacer les liens durs sans jamais écraser en place.
    resume = enrichir_binaire(
        gaia_src,
        gaia_ids,
        rv_dir,
        dst,
        hardlink_targets=[gaia_src, os.path.join(pc_dir, 'gaia.bin')],
        backup_dr3=backup,
    )

    manifeste_path = os.path.join(pc_dir, 'gaia_dr4_manifeste.json')
    manifeste: dict = {}
    if os.path.exists(manifeste_path):
        with open(manifeste_path, 'r', encoding='utf-8') as f:
            manifeste = json.load(f)
    manifeste['maj_locale'] = dt.datetime.now(dt.timezone.utc).strftime('%Y-%m-%dT%H:%M:%SZ')
    palier2 = manifeste.setdefault('palier2', {})
    palier2['enrichissement_gaia_bin'] = resume
    tmp = manifeste_path + '.partiel'
    with open(tmp, 'w', encoding='utf-8') as f:
        json.dump(manifeste, f, ensure_ascii=False, indent=2)
    os.replace(tmp, manifeste_path)

    st = os.stat(os.path.join(pc_dir, 'gaia.bin'))
    print(f'Liens durs donnees/pc/gaia.bin : st_nlink = {st.st_nlink}')


if __name__ == '__main__':
    main()
