r"""Archive les lots bruts Gaia DR4 (Paliers 1 et 2) vers Google Drive en paquets `.tar`, puis libère `C:`.

Pour éviter des milliers d'appels DriveFS sur les ~12 000 petits `.parquet`, chaque jeu est
regroupé en paquets `.tar` non compressés (~2 Go chacun ; les `.parquet` sont déjà compressés),
copié atomiquement sur `G:\...\archives\gaia_dr4\paquets\`, vérifié (taille exacte + SHA-256 inscrit
dans `SHA256SUMS.txt`), puis le `.tar` local ET les fichiers sources locaux archivés sont supprimés.

Ne touche JAMAIS `gaia.bin` (`st_nlink = 3` dans `C:\tmp\natif\gaia_dr4\gaia.bin`).

Usage :
  python pipeline/natif/gaia_dr4_archiver_drive.py
"""
from __future__ import annotations

import argparse
import hashlib
import os
import sys
import tarfile
import time

_ICI = os.path.dirname(os.path.abspath(__file__))
if _ICI not in sys.path:
    sys.path.insert(0, _ICI)

from gaia_dr4_flux_complet import (  # noqa: E402
    DEFAUT_BASE_DIR,
    DEFAUT_PC_DIR,
    attendre_file_drivefs,
    copier_vers_drive_atomique,
    resoudre_dossier_drive_dr4,
)


def _sha256(chemin: str) -> str:
    h = hashlib.sha256()
    with open(chemin, 'rb') as f:
        while True:
            b = f.read(1 << 20)
            if not b:
                break
            h.update(b)
    return h.hexdigest().lower()


def _lire_manifeste_sha256(chemin: str) -> dict[str, tuple[str, int]]:
    deja: dict[str, tuple[str, int]] = {}
    if not os.path.exists(chemin):
        return deja
    with open(chemin, 'r', encoding='utf-8') as f:
        for line in f:
            parts = line.strip().split()
            if len(parts) >= 3:
                try:
                    deja[parts[2]] = (parts[0], int(parts[1]))
                except ValueError:
                    pass
    return deja


def archiver_dossier_en_paquets(
    source_dir: str,
    prefixe_paquet: str,
    paquets_drive_dir: str,
    tampon_dir: str,
    *,
    taille_paquet_octets: int = 2_000_000_000,
    seuil_drivefs_ops: int = 150,
    min_libre_go: float = 150.0,
    verifier_drivefs: bool = True,
) -> dict[str, int]:
    """Empaquette les fichiers de `source_dir` en `.tar` de ~2 Go sur `paquets_drive_dir` et les supprime."""
    if not os.path.isdir(source_dir):
        return {'paquets': 0, 'fichiers_supprimes': 0, 'octets_archives': 0}

    fichiers: list[tuple[str, str, int]] = []
    for root, _, names in os.walk(source_dir):
        for n in sorted(names):
            full = os.path.join(root, n)
            if os.path.isfile(full):
                rel = os.path.relpath(full, source_dir)
                fichiers.append((full, rel, os.path.getsize(full)))
    fichiers.sort(key=lambda x: x[1])
    if not fichiers:
        return {'paquets': 0, 'fichiers_supprimes': 0, 'octets_archives': 0}

    os.makedirs(paquets_drive_dir, exist_ok=True)
    os.makedirs(tampon_dir, exist_ok=True)
    sha_path = os.path.join(paquets_drive_dir, 'SHA256SUMS.txt')
    deja = _lire_manifeste_sha256(sha_path)

    lots: list[list[tuple[str, str, int]]] = []
    cur: list[tuple[str, str, int]] = []
    cur_sz = 0
    for item in fichiers:
        if cur and cur_sz + item[2] > taille_paquet_octets:
            lots.append(cur)
            cur = []
            cur_sz = 0
        cur.append(item)
        cur_sz += item[2]
    if cur:
        lots.append(cur)

    nb_paquets = 0
    nb_suppr = 0
    total_octets = 0

    for idx, lot in enumerate(lots, 1):
        nom_tar = f'{prefixe_paquet}_{idx:03d}.tar' if len(lots) > 1 else f'{prefixe_paquet}.tar'
        dst_drive = os.path.join(paquets_drive_dir, nom_tar)
        tmp_tar = os.path.join(tampon_dir, nom_tar + '.part')

        # Si déjà présent sur Drive avec taille attendue dans SHA256SUMS, on supprime simplement les sources
        if nom_tar in deja and os.path.exists(dst_drive) and os.path.getsize(dst_drive) == deja[nom_tar][1]:
            for full, _, sz in lot:
                if os.path.exists(full):
                    os.unlink(full)
                    nb_suppr += 1
                    total_octets += sz
            continue

        if verifier_drivefs:
            attendre_file_drivefs(
                tampon_dir,
                seuil_ops=seuil_drivefs_ops,
                min_libre_go=min_libre_go,
                sortie_dir=paquets_drive_dir,
            )

        with tarfile.open(tmp_tar, 'w') as tf:
            for full, rel, _ in lot:
                tf.add(full, arcname=rel.replace(os.sep, '/'))

        taille_tar = os.path.getsize(tmp_tar)
        digest = _sha256(tmp_tar)
        copier_vers_drive_atomique(tmp_tar, dst_drive)
        os.unlink(tmp_tar)

        with open(sha_path, 'a', encoding='utf-8') as f:
            f.write(f'{digest}  {taille_tar}  {nom_tar}\n')

        for full, _, sz in lot:
            if os.path.exists(full):
                os.unlink(full)
                nb_suppr += 1
                total_octets += sz
        nb_paquets += 1
        print(
            f'  [Archive] {nom_tar} ({taille_tar / 1e9:.2f} Go, sha256={digest[:12]}) -> Drive OK ; '
            f'{len(lot)} fichiers locaux libérés',
            flush=True,
        )

    # Nettoyer les sous-dossiers devenus vides sans toucher la racine si non vide
    for root, dirs, files in os.walk(source_dir, topdown=False):
        if not dirs and not files:
            try:
                os.rmdir(root)
            except OSError:
                pass
        elif not files:
            restant = [d for d in dirs if os.path.exists(os.path.join(root, d))]
            if not restant:
                try:
                    os.rmdir(root)
                except OSError:
                    pass

    return {'paquets': nb_paquets, 'fichiers_supprimes': nb_suppr, 'octets_archives': total_octets}


def main() -> None:
    p = argparse.ArgumentParser(description='Archive Palier 1 & 2 Gaia DR4 sur Google Drive et libère C:')
    p.add_argument('--base-dir', default=DEFAUT_BASE_DIR)
    p.add_argument('--drive-dir', default=None)
    p.add_argument('--seuil-drivefs-ops', type=int, default=150)
    args = p.parse_args()

    drive_dr4 = args.drive_dir or resoudre_dossier_drive_dr4(DEFAUT_PC_DIR)
    if not drive_dr4:
        raise SystemExit('Dossier Google Drive introuvable via donnees/pc/tuiles_dossier.txt')

    paquets_dir = os.path.join(drive_dr4, 'paquets')
    tampon_dir = os.path.join(args.base_dir, 'tampon_archive')
    print(f'Archivage Paliers 1–2 : {args.base_dir} -> {paquets_dir}', flush=True)

    cibles = [
        (os.path.join(args.base_dir, 'palier1'), 'palier1'),
        (os.path.join(args.base_dir, 'palier2', 'lmc_smc'), 'palier2_lmc_smc'),
        (os.path.join(args.base_dir, 'palier2', 'nss_twobody'), 'palier2_nss_twobody'),
        (os.path.join(args.base_dir, 'palier2', 'gaia_rv'), 'palier2_gaia_rv'),
    ]
    for src, nom in cibles:
        if os.path.isdir(src):
            print(f'=== {nom} ({src}) ===', flush=True)
            res = archiver_dossier_en_paquets(
                src,
                nom,
                paquets_dir,
                tampon_dir,
                seuil_drivefs_ops=args.seuil_drivefs_ops,
            )
            print(f'  -> {res}', flush=True)

    for rel in ('palier2', 'tampon_archive'):
        d = os.path.join(args.base_dir, rel)
        if os.path.isdir(d) and not os.listdir(d):
            os.rmdir(d)
    print(f'Archivage terminé ({time.strftime("%Y-%m-%d %H:%M:%S")}).', flush=True)


if __name__ == '__main__':
    main()
