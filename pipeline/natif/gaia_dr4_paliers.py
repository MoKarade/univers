#!/usr/bin/env python3
"""Téléchargement vérifié MD5 et intégration des Paliers 1 et 2 de Gaia DR4 (ESA, 2 déc. 2026).

Palier 1 (~1,2 Go SI au total, 14 jeux officiels) :
- Performance_verification/GaiaExoplanetCandidates (exoplanètes candidates/confirmées DR4)
- Performance_verification/NearestStarsDynamics (dynamique 66 mois étoiles proches)
- Bright_stars/BrightSourceAstrometry (étoiles les plus brillantes du ciel)
- Performance_verification/M31M33Members (étoiles membres d'Andromède et du Triangle)
- Performance_verification/AstrometricSatelliteDetections + AstrometricSatellitePhysModel (lunes d'astéroïdes)
- Astrophysical_parameters/TotalGalacticExtinctionMapOpt (carte d'extinction galactique DR4)
- Extra-galactic/GravLensCombination + GravLensRedshift (lentilles gravitationnelles fortes & redshifts)
- Non-single_stars/NssMasses + NssMultipleOrbits (masses et systèmes multiples)
- Variability/VariCompactCompanion + VariPlanetaryTransit (compagnons compacts & transits)
- Solar_system/SsoSource (objets du Système solaire DR4)

Palier 2 (~35,3 Go SI, 3 jeux officiels) :
- GaiaSourceWithRv (84,3 M étoiles avec vitesse radiale mesurée)
- Performance_verification/LmcSmcMembers (étoiles membres LMC / SMC)
- Non-single_stars/NssTwoBodyOrbit (orbites astrométriques/spectroscopiques à deux corps)

Chaque fichier est vérifié par `_MD5SUM.txt` officiel ESA CDN77, écrit atomiquement (`.part` -> final),
avec respect strict du seuil disque `>= 150 Go` libres et de la pause jeu/GPU (`pause_carte.txt`).

Usages :
  python pipeline/natif/gaia_dr4_paliers.py --palier 1 [--telecharger-seulement] [--simultanes 12]
  python pipeline/natif/gaia_dr4_paliers.py --palier 2 [--simultanes 8]
  python pipeline/natif/gaia_dr4_paliers.py --schemas
"""
from __future__ import annotations

import argparse
import concurrent.futures as cf
import datetime as dt
import hashlib
import http.client
import json
import math
import os
import shutil
import sys
import threading
import time
import urllib.parse
from dataclasses import dataclass

if hasattr(sys.stdout, 'reconfigure'):
    sys.stdout.reconfigure(encoding='utf-8')

ICI = os.path.dirname(os.path.abspath(__file__))
if ICI not in sys.path:
    sys.path.insert(0, ICI)

import gaia_dr4_cdn as dr4  # noqa: E402

BASE_URL_DR4 = 'https://cdn.gea.esac.esa.int/Gaia/gdr4/'
DEFAUT_CACHE_DR4 = r'C:\tmp\natif\gaia_dr4'

PALIER1_DATASETS: tuple[tuple[str, str], ...] = (
    ('exoplanetes', 'Performance_verification/GaiaExoplanetCandidates'),
    ('etoiles_proches', 'Performance_verification/NearestStarsDynamics'),
    ('etoiles_brillantes', 'Bright_stars/BrightSourceAstrometry'),
    ('m31_m33', 'Performance_verification/M31M33Members'),
    ('sat_detections', 'Performance_verification/AstrometricSatelliteDetections'),
    ('sat_modele', 'Performance_verification/AstrometricSatellitePhysModel'),
    ('extinction', 'Astrophysical_parameters/TotalGalacticExtinctionMapOpt'),
    ('gravlens_comb', 'Extra-galactic/GravLensCombination'),
    ('gravlens_z', 'Extra-galactic/GravLensRedshift'),
    ('nss_masses', 'Non-single_stars/NssMasses'),
    ('nss_multiples', 'Non-single_stars/NssMultipleOrbits'),
    ('vari_compact', 'Variability/VariCompactCompanion'),
    ('vari_transit', 'Variability/VariPlanetaryTransit'),
    ('sso_source', 'Solar_system/SsoSource'),
)

PALIER2_DATASETS: tuple[tuple[str, str], ...] = (
    ('gaia_rv', 'GaiaSourceWithRv'),
    ('lmc_smc', 'Performance_verification/LmcSmcMembers'),
    ('nss_twobody', 'Non-single_stars/NssTwoBodyOrbit'),
)


@dataclass
class KeepAliveFetcher:
    """Client HTTP/1.1 Keep-Alive par thread pour télécharger rapidement des milliers de Parquet ESA CDN77."""
    host: str = 'cdn.gea.esac.esa.int'
    timeout_s: float = 45.0
    _tls: threading.local = None  # type: ignore[assignment]

    def __post_init__(self) -> None:
        self._tls = threading.local()

    def _conn(self) -> http.client.HTTPSConnection:
        c = getattr(self._tls, 'conn', None)
        if c is None:
            c = http.client.HTTPSConnection(self.host, timeout=self.timeout_s)
            self._tls.conn = c
        return c

    def _reset(self) -> None:
        c = getattr(self._tls, 'conn', None)
        if c is not None:
            try:
                c.close()
            except Exception:
                pass
            self._tls.conn = None

    def get_bytes(self, path: str, max_essais: int = 5) -> bytes:
        for essai in range(max_essais):
            try:
                conn = self._conn()
                conn.request('GET', path, headers={'User-Agent': dr4.USER_AGENT, 'Connection': 'keep-alive'})
                resp = conn.getresponse()
                data = resp.read()
                if resp.status == 200:
                    return data
                if resp.status in dr4.CODES_HTTP_REESSAI:
                    self._reset()
                    time.sleep(dr4.delai_backoff(essai, 1.0, 30.0))
                    continue
                raise RuntimeError(f'HTTP {resp.status} sur https://{self.host}{path}')
            except (http.client.HTTPException, OSError, TimeoutError) as e:
                self._reset()
                if essai + 1 >= max_essais:
                    raise RuntimeError(f'Échec HTTP {path}: {e}') from e
                time.sleep(dr4.delai_backoff(essai, 1.0, 30.0))
        raise RuntimeError(f'Échec HTTP {path}')

    def download_verified(self, url_path: str, dest: str, expected_md5: str, max_essais: int = 5) -> int:
        if os.path.exists(dest):
            if dr4.calculer_empreinte(dest, 'md5').lower() == expected_md5.lower():
                return -1
            os.remove(dest)
        os.makedirs(os.path.dirname(dest), exist_ok=True)
        tmp = dest + '.part'
        for essai in range(max_essais):
            try:
                conn = self._conn()
                conn.request('GET', url_path, headers={'User-Agent': dr4.USER_AGENT, 'Connection': 'keep-alive'})
                resp = conn.getresponse()
                if resp.status != 200:
                    _ = resp.read()
                    if resp.status in dr4.CODES_HTTP_REESSAI and essai + 1 < max_essais:
                        self._reset()
                        time.sleep(dr4.delai_backoff(essai, 1.5, 45.0))
                        continue
                    raise RuntimeError(f'HTTP {resp.status} sur {url_path}')
                h = hashlib.md5()
                nbytes = 0
                with open(tmp, 'wb') as out:
                    while True:
                        bloc = resp.read(1 << 20)
                        if not bloc:
                            break
                        out.write(bloc)
                        h.update(bloc)
                        nbytes += len(bloc)
                got = h.hexdigest().lower()
                if got != expected_md5.lower():
                    if os.path.exists(tmp):
                        os.remove(tmp)
                    raise RuntimeError(f'MD5 mismatch {url_path}: {got} != {expected_md5}')
                os.replace(tmp, dest)
                return nbytes
            except (http.client.HTTPException, OSError, TimeoutError, RuntimeError) as e:
                if os.path.exists(tmp):
                    try:
                        os.remove(tmp)
                    except OSError:
                        pass
                self._reset()
                if essai + 1 >= max_essais:
                    raise RuntimeError(f'Échec {url_path}: {e}') from e
                time.sleep(dr4.delai_backoff(essai, 1.5, 45.0))
        raise RuntimeError(f'Échec {url_path}')


def _lire_liste_md5(fetcher: KeepAliveFetcher, rel_dir: str) -> list[tuple[str, str]]:
    txt = fetcher.get_bytes(f'/Gaia/gdr4/{rel_dir}/_MD5SUM.txt').decode('utf-8', errors='replace')
    return dr4.parser_liste_sommes(txt)


def telecharger_dataset(
    fetcher: KeepAliveFetcher,
    cle: str,
    rel_dir: str,
    racine_cache: str,
    *,
    simultanes: int = 12,
    min_libre_go: float = dr4.SEUIL_ESPACE_DISQUE_GO,
    pause_fichier: str = dr4.PAUSE_FICHIER,
    progress_cb=None,
) -> dict:
    """Télécharge et contrôle en MD5 tous les fichiers d'un jeu Gaia DR4."""
    dossier = os.path.join(racine_cache, cle)
    os.makedirs(dossier, exist_ok=True)
    dr4.verifier_espace_disque(dossier, min_libre_go)
    entrees = _lire_liste_md5(fetcher, rel_dir)
    if not entrees:
        raise RuntimeError(f'Liste MD5 vide pour {rel_dir}')

    # Vérification rapide si tous les fichiers existent déjà à bonne empreinte
    manquants: list[tuple[str, str]] = []
    deja = 0
    for rel_file, md5 in entrees:
        cible = os.path.join(dossier, rel_file.replace('/', os.sep))
        if os.path.exists(cible):
            deja += 1
        else:
            manquants.append((rel_file, md5))

    # Contrôle d'intégrité si marqué complet, sinon on passe chaque élément dans download_verified (qui re-vérifie)
    a_traiter = entrees if manquants or not os.path.exists(os.path.join(dossier, '_COMPLET.json')) else []
    nouveaux_octets = 0
    verifies = 0
    if not a_traiter:
        with open(os.path.join(dossier, '_COMPLET.json'), encoding='utf-8') as f:
            meta = json.load(f)
        return meta

    t0 = time.time()
    lock = threading.Lock()
    faits = 0

    def _job(item: tuple[str, str]) -> int:
        rel_file, md5 = item
        if dr4.est_en_pause(pause_fichier):
            cfg = dr4.ConfigDR4(pause_fichier=pause_fichier, min_libre_go=min_libre_go, bloquer_sur_pause=True)
            dr4.attendre_fin_pause(cfg)
        dr4.verifier_espace_disque(dossier, min_libre_go)
        cible = os.path.join(dossier, rel_file.replace('/', os.sep))
        url_path = f'/Gaia/gdr4/{rel_dir}/{rel_file}'
        return fetcher.download_verified(url_path, cible, md5)

    with cf.ThreadPoolExecutor(max_workers=max(1, simultanes)) as ex:
        futurs = [ex.submit(_job, item) for item in a_traiter]
        for fu in cf.as_completed(futurs):
            nb = fu.result()
            with lock:
                faits += 1
                if nb >= 0:
                    nouveaux_octets += nb
                else:
                    verifies += 1
                if progress_cb and (faits % 100 == 0 or faits == len(a_traiter)):
                    progress_cb(cle, faits, len(a_traiter), nouveaux_octets)

    total_octets = 0
    for rel_file, _ in entrees:
        cible = os.path.join(dossier, rel_file.replace('/', os.sep))
        total_octets += os.path.getsize(cible)

    meta = {
        'cle': cle,
        'rel_dir': rel_dir,
        'fichiers': len(entrees),
        'octets': total_octets,
        'nouveaux_octets': nouveaux_octets,
        'cache_verifies': verifies,
        'duree_s': round(time.time() - t0, 2),
        'maj': dt.datetime.now(dt.timezone.utc).strftime('%Y-%m-%dT%H:%M:%SZ'),
    }
    tmp = os.path.join(dossier, '_COMPLET.json.tmp')
    with open(tmp, 'w', encoding='utf-8') as f:
        json.dump(meta, f, ensure_ascii=False, indent=2)
    os.replace(tmp, os.path.join(dossier, '_COMPLET.json'))
    return meta


def inspecter_schemas(racine_cache: str) -> dict[str, list[str]]:
    import pyarrow.parquet as pq

    out: dict[str, list[str]] = {}
    for sous in ('palier1', 'palier2'):
        base = os.path.join(racine_cache, sous)
        if not os.path.isdir(base):
            continue
        for cle in sorted(os.listdir(base)):
            d = os.path.join(base, cle)
            if not os.path.isdir(d):
                continue
            sample = None
            for root, _, files in os.walk(d):
                for fn in sorted(files):
                    if fn.endswith('.parquet'):
                        sample = os.path.join(root, fn)
                        break
                if sample:
                    break
            if sample:
                sch = pq.read_schema(sample)
                out[f'{sous}/{cle}'] = [f'{f.name}:{f.type}' for f in sch]
    return out


def telecharger_palier(
    palier: int,
    racine_cache: str = DEFAUT_CACHE_DR4,
    *,
    simultanes: int = 12,
    min_libre_go: float = dr4.SEUIL_ESPACE_DISQUE_GO,
    pause_fichier: str = dr4.PAUSE_FICHIER,
) -> list[dict]:
    datasets = PALIER1_DATASETS if palier == 1 else PALIER2_DATASETS
    cible = os.path.join(racine_cache, f'palier{palier}')
    os.makedirs(cible, exist_ok=True)
    fetcher = KeepAliveFetcher(timeout_s=60.0)
    debut = dr4.iso_local()
    total_ds = len(datasets)
    resultats = []

    def _cb(cle: str, f_done: int, f_tot: int, octets: int) -> None:
        print(f'  [{cle}] {f_done}/{f_tot} ({octets / 1e6:.1f} Mo téléchargés)', flush=True)

    for idx, (cle, rel_dir) in enumerate(datasets, 1):
        print(f'=== Palier {palier} ({idx}/{total_ds}) : {cle} ({rel_dir}) ===', flush=True)
        dr4.ecrire_avancement(
            dr4.AVANCEMENT_FICHIER,
            nom=f'Gaia DR4 Palier {palier}',
            fait=idx - 1,
            total=total_ds,
            unite='jeux',
            debut=debut,
            etat='en cours',
            detail=f'Téléchargement {cle} ({rel_dir})',
        )
        meta = telecharger_dataset(
            fetcher, cle, rel_dir, cible, simultanes=simultanes, min_libre_go=min_libre_go,
            pause_fichier=pause_fichier, progress_cb=_cb,
        )
        resultats.append(meta)
        print(f'  -> OK {meta["fichiers"]} fichiers, {meta["octets"] / 1e6:.2f} Mo en {meta["duree_s"]} s', flush=True)

    dr4.ecrire_avancement(
        dr4.AVANCEMENT_FICHIER,
        nom=f'Gaia DR4 Palier {palier}',
        fait=total_ds,
        total=total_ds,
        unite='jeux',
        debut=debut,
        etat='terminé',
        detail=f'Palier {palier} vérifié MD5 ({sum(m["octets"] for m in resultats) / 1e9:.2f} Go)',
    )
    return resultats


def main() -> None:
    ap = argparse.ArgumentParser(description='Téléchargement & intégration Gaia DR4 Paliers 1 & 2')
    ap.add_argument('--palier', type=int, choices=[1, 2], help='Palier à télécharger (1 ou 2)')
    ap.add_argument('--cache', default=DEFAUT_CACHE_DR4)
    ap.add_argument('--simultanes', type=int, default=12)
    ap.add_argument('--min-libre-go', type=float, default=dr4.SEUIL_ESPACE_DISQUE_GO)
    ap.add_argument('--schemas', action='store_true', help='Affiche les schémas Parquet locaux')
    args = ap.parse_args()

    if args.palier:
        telecharger_palier(args.palier, args.cache, simultanes=args.simultanes, min_libre_go=args.min_libre_go)
    if args.schemas:
        sch = inspecter_schemas(args.cache)
        for k, cols in sch.items():
            print(f'\n--- {k} ({len(cols)} cols) ---')
            print(', '.join(cols))


if __name__ == '__main__':
    main()
