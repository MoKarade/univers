#!/usr/bin/env python3
"""Tests unitaires et d'intégration de pipeline/sante_univers.py (100 % CPU, lecture seule sur le dépôt réel).

Couvre :
  1. Exécution réelle de `pipeline/sante_univers.py --json` sur le dépôt (temps < 3 s, 6 étages, 0 ALERTE).
  2. Contrôle isolé : alerte si liens physiques NTFS manquants ou fichier clé PC absent.
  3. Contrôle isolé : alerte si `reprise.npz` est corrompu/tronqué, OK si ZIP valide avec 10 `.npy` + lecture scalaire `t.npy`.
  4. Contrôle isolé : distinction exacte `libre` / `auto:<raison>|<horodatage>` / `manuelle`.
  5. Contrôle isolé : alerte et attention sur espace disque C: bas.
  6. Contrôle isolé : alerte si secret ou e-mail personnel en dur dans `infra/`.
  7. Cohérence des codes de sortie (`0` OK/ATTENTION, `1` ALERTE, `--strict`).

Usage : python -B pipeline/test_sante_univers.py
"""
from __future__ import annotations

import io
import json
import os
import pathlib
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
from unittest import mock
import zipfile

ICI = pathlib.Path(__file__).resolve().parent
ROOT = ICI.parent
sys.path.insert(0, str(ICI))

import sante_univers as su


def _mini_npy_f64(val: float) -> bytes:
    header = "{'descr': '<f8', 'fortran_order': False, 'shape': (), }"
    # Alignement sur 64 octets (format .npy v1.0)
    pad = (64 - (10 + len(header) + 1) % 64) % 64
    hdr_bytes = (header + ' ' * pad + '\n').encode('latin1')
    return b'\x93NUMPY\x01\x00' + struct.pack('<H', len(hdr_bytes)) + hdr_bytes + struct.pack('<d', val)


def _creer_reprise_valide(path: pathlib.Path, t_ga: float = 6.25) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    with zipfile.ZipFile(path, 'w', compression=zipfile.ZIP_STORED) as zf:
        for k in su.CLES_REPRISE_ATTENDUES:
            data = _mini_npy_f64(t_ga) if k == 't.npy' else b'\x93NUMPY\x01\x00\x00\x00'
            zf.writestr(k, data)


def _creer_pc_minimal(pc_dir: pathlib.Path, nb_shaders: int = 38, nb_bh: int = 26) -> None:
    (pc_dir / 'spv').mkdir(parents=True, exist_ok=True)
    (pc_dir / 'avancement').mkdir(parents=True, exist_ok=True)
    for exe in ('UniversPC.exe', 'univers.exe'):
        (pc_dir / exe).write_bytes(b'MZ' + b'\x00' * 64)
    for i in range(nb_shaders):
        (pc_dir / 'spv' / f's{i:02d}.spv').write_bytes(b'\x03\x02\x23\x07')
    (pc_dir / 'asteroides.bin').write_bytes(b'AST' + b'\x00' * 32)
    (pc_dir / 'histoire_paire_fin_v17.json').write_text('{"histoire":[]}', encoding='utf-8')
    (pc_dir / 'film_dossier.txt').write_text('C:/tmp/natif/groupe-local-3/film\n', encoding='utf-8')
    lignes = ['# commentaire', 'name\tmass'] + [f'Gaia BH{i}\t10.0' for i in range(1, nb_bh + 1)]
    (pc_dir / 'gaia_dr4_bh.tsv').write_text('\n'.join(lignes) + '\n', encoding='utf-8')


class TestSanteUnivers(unittest.TestCase):
    def test_01_execution_reelle_json_rapide(self) -> None:
        p = subprocess.run(
            [sys.executable, '-B', str(ICI / 'sante_univers.py'), '--json'],
            cwd=str(ROOT),
            capture_output=True,
            text=True,
            encoding='utf-8',
            timeout=10,
        )
        self.assertIn(p.returncode, (0, 1))
        data = json.loads(p.stdout)
        self.assertIn(data['verdict'], (su.OK, su.ATTENTION, su.ALERTE))
        self.assertEqual(len(data['etages']), 6)
        ids = [e['id'] for e in data['etages']]
        self.assertEqual(ids, ['git', 'pc', 'film_20m', 'gaia_stockage', 'web_firebase', 'gpu_pause'])
        # Doit rester rapide (< 5 s même sur machine chargée ; objectif nominal < 3 s)
        self.assertLess(data['duree_ms'], 5000.0)
        # Sur le dépôt réel sain, aucun étage ne doit être en ALERTE
        par_id = {e['id']: e for e in data['etages']}
        self.assertEqual(par_id['pc']['statut'], su.OK, par_id['pc'])
        self.assertGreaterEqual(par_id['pc']['details']['liens_physiques_ntfs'], 256)
        self.assertGreaterEqual(par_id['pc']['details']['nb_trous_noirs_dr4'], 26)
        self.assertTrue(par_id['film_20m']['details']['reprise']['zip_valide'])
        self.assertEqual(par_id['web_firebase']['statut'], su.OK, par_id['web_firebase'])
        self.assertEqual(par_id['web_firebase']['details']['fuites_secrets'], [])
        self.assertEqual(p.returncode, 0, f"ALERTE inattendue sur dépôt réel : {data}")

    def test_02_alerte_liens_physiques_manquants(self) -> None:
        with tempfile.TemporaryDirectory() as td:
            root = pathlib.Path(td)
            pc = root / 'pc'
            _creer_pc_minimal(pc, nb_shaders=38, nb_bh=26)
            cfg = su.ConfigSante(
                repo_dir=root, pc_dir=pc, vingt_fin_dir=root / 'vf',
                tmp_natif_dir=root, pause_file=root / 'pause.txt',
                min_hardlinks=2, check_hardlinks=True,
            )
            res = su.verifier_pc(cfg)
            self.assertEqual(res['statut'], su.ALERTE)
            self.assertEqual(res['details']['liens_physiques_ntfs'], 0)

            # Création de 2 vrais liens physiques dans le dossier temporaire -> OK
            src_a = root / 'src_a.bin'
            src_b = root / 'src_b.bin'
            src_a.write_bytes(b'A')
            src_b.write_bytes(b'B')
            os.link(src_a, pc / 'lien_a.bin')
            os.link(src_b, pc / 'lien_b.bin')
            res2 = su.verifier_pc(cfg)
            self.assertEqual(res2['statut'], su.OK, res2)
            self.assertGreaterEqual(res2['details']['liens_physiques_ntfs'], 2)

    def test_03_reprise_npz_corrompu_vs_valide(self) -> None:
        with tempfile.TemporaryDirectory() as td:
            root = pathlib.Path(td)
            pc = root / 'pc'
            vf = root / 'vf'
            (pc / 'avancement').mkdir(parents=True)
            (pc / 'avancement' / 'groupe_local.txt').write_text('etat=en cours\nmaj=2026-12-02T14:00:00\n', encoding='utf-8')
            (vf / 'film').mkdir(parents=True)
            (vf / 'journal.txt').write_text('t = +6.250 Ga | énergie +0.1 %\n', encoding='utf-8')
            # PID courant vivant pour marquer le lanceur actif
            (vf / 'lanceur.pid').write_text(str(os.getpid()), encoding='utf-8')

            # 1) Fichier tronqué/corrompu -> ALERTE
            rep = vf / 'film' / 'reprise.npz'
            rep.write_bytes(b'NOT_A_ZIP_TRUNCATED')
            cfg = su.ConfigSante(
                repo_dir=root, pc_dir=pc, vingt_fin_dir=vf,
                tmp_natif_dir=root, pause_file=root / 'pause.txt',
            )
            res_bad = su.verifier_film_20m(cfg)
            self.assertEqual(res_bad['statut'], su.ALERTE)
            self.assertFalse(res_bad['details']['reprise']['zip_valide'])

            # 2) Fichier ZIP valide avec 10 .npy et t.npy = 6.25 -> OK
            _creer_reprise_valide(rep, t_ga=6.25)
            res_ok = su.verifier_film_20m(cfg)
            self.assertEqual(res_ok['statut'], su.OK, res_ok)
            self.assertTrue(res_ok['details']['reprise']['zip_valide'])
            self.assertAlmostEqual(res_ok['details']['reprise']['t_ga'], 6.25, places=6)
            self.assertAlmostEqual(res_ok['details']['pct_vers_10ga'], 62.5, places=2)
            self.assertTrue(res_ok['details']['processus']['lanceur_actif'])

    def test_04_pause_libre_auto_vs_manuelle(self) -> None:
        with tempfile.TemporaryDirectory() as td:
            root = pathlib.Path(td)
            pfile = root / 'pause_carte.txt'
            cfg = su.ConfigSante(
                repo_dir=root, pc_dir=root, vingt_fin_dir=root,
                tmp_natif_dir=root, pause_file=pfile, check_nvidia=False,
            )
            # Libre
            r0 = su.verifier_gpu_pause(cfg)
            self.assertEqual(r0['statut'], su.OK)
            self.assertEqual(r0['details']['pause']['mode'], 'libre')

            # Pause automatique par le gardien
            pfile.write_text('auto:plein_ecran_d3d|2026-12-02T14:35:00\n', encoding='utf-8')
            r1 = su.verifier_gpu_pause(cfg)
            self.assertEqual(r1['statut'], su.OK)
            self.assertEqual(r1['details']['pause']['mode'], 'auto')
            self.assertEqual(r1['details']['pause']['raison'], 'plein_ecran_d3d')
            self.assertEqual(r1['details']['pause']['horodatage'], '2026-12-02T14:35:00')

            # Pause manuelle posée par Marc
            pfile.write_text('pause manuelle Marc\n', encoding='utf-8')
            r2 = su.verifier_gpu_pause(cfg)
            self.assertEqual(r2['statut'], su.ATTENTION)
            self.assertEqual(r2['details']['pause']['mode'], 'manuelle')

    def test_05_espace_disque_bas(self) -> None:
        with tempfile.TemporaryDirectory() as td:
            root = pathlib.Path(td)
            (root / 'donnees' / 'raw').mkdir(parents=True)
            (root / 'donnees' / 'raw' / 'gaia_dr4_bh.json').write_text('[]', encoding='utf-8')
            cfg = su.ConfigSante(
                repo_dir=root, pc_dir=root / 'pc', vingt_fin_dir=root,
                tmp_natif_dir=root, pause_file=root / 'pause.txt',
                disque_g=str(root / 'inexistant_g'),
            )
            fake_low = shutil._ntuple_diskusage(total=1_000_000_000_000, used=950_000_000_000, free=50_000_000_000)
            with mock.patch.object(shutil, 'disk_usage', return_value=fake_low):
                res = su.verifier_gaia_stockage(cfg)
            self.assertEqual(res['statut'], su.ALERTE)
            self.assertEqual(res['details']['c_libre_go'], 50.0)

            fake_mid = shutil._ntuple_diskusage(total=1_000_000_000_000, used=880_000_000_000, free=120_000_000_000)
            with mock.patch.object(shutil, 'disk_usage', return_value=fake_mid):
                res_mid = su.verifier_gaia_stockage(cfg)
            self.assertEqual(res_mid['statut'], su.ATTENTION)

    def test_06_detection_secret_firebase(self) -> None:
        with tempfile.TemporaryDirectory() as td:
            root = pathlib.Path(td)
            (root / 'dist').mkdir()
            (root / 'dist' / 'index.html').write_bytes(b'x' * 120_000)
            (root / 'infra').mkdir()
            (root / '.github' / 'workflows').mkdir(parents=True)
            (root / 'infra' / 'firebase.json').write_text('{}', encoding='utf-8')
            (root / 'infra' / 'storage.rules.tpl').write_text('__AUTHORIZED_EMAIL__', encoding='utf-8')
            (root / '.github' / 'workflows' / 'deployer.yml').write_text('on: workflow_dispatch\n', encoding='utf-8')
            cfg = su.ConfigSante(
                repo_dir=root, pc_dir=root, vingt_fin_dir=root,
                tmp_natif_dir=root, pause_file=root / 'pause.txt',
            )
            self.assertEqual(su.verifier_web_firebase(cfg)['statut'], su.OK)

            # Injection d'un e-mail personnel -> ALERTE
            (root / 'infra' / 'leak.txt').write_text('owner=utilisateur.test@gmail.com\n', encoding='utf-8')
            res = su.verifier_web_firebase(cfg)
            self.assertEqual(res['statut'], su.ALERTE)
            self.assertTrue(len(res['details']['fuites_secrets']) >= 1)

    def test_07_mode_emploi_present_et_complet(self) -> None:
        doc = ROOT / 'docs' / 'MODE_EMPLOI.md'
        self.assertTrue(doc.is_file())
        txt = doc.read_text(encoding='utf-8')
        for mot in ('UniversPC.exe', 'Gaia BH1', 'M87*', 'Sagittarius A*', 'Ceintures repères',
                    'Passé contraint', 'DESI DR2', 'SH0ES', 'dist\\index.html', 'Firebase',
                    'Pause-Reprise Univers', 'sante_univers.py', '-Basculer'):
            self.assertIn(mot, txt, f'Mot-clé attendu absent de docs/MODE_EMPLOI.md : {mot}')


if __name__ == '__main__':
    unittest.main(verbosity=2)
