#!/usr/bin/env python3
"""Tests unitaires et d'intégration de pipeline/sante_univers.py (100 % CPU, lecture seule sur le dépôt réel).

Couvre :
  1. Exécution réelle de `pipeline/sante_univers.py --json` sur le dépôt (temps < 3 s, 6 étages, 0 ALERTE).
  2. Contrôle isolé : alerte si liens physiques NTFS manquants ou fichier clé PC absent.
  3. Contrôle isolé : alerte si `reprise.npz` est corrompu/tronqué, OK si ZIP valide avec 10 `.npy` + lecture scalaire `t.npy`.
  4. Contrôle isolé : distinction exacte `libre` / `auto:<raison>|<horodatage>` (`auto:web-live`) / `manuelle`,
     et isolation des préfixes `lever_pause(..., prefixe_auto=..., exclure_prefixes_auto=...)` dans `carte.py`.
  5. Contrôle isolé : alerte et attention sur espace disque C: bas.
  6. Contrôle isolé : étage 5 (`pipeline/web_bridge/` requis, `/health` HTTP local ok/ko, PID `cloudflared`,
     détection secret / e-mail personnel / token Cloudflare Tunnel en dur -> ALERTE).
  7. Contrôle `docs/MODE_EMPLOI.md` unifié (appli PC affinée + diffusion live `univers.hubperso.com` + pause auto).

Usage : python -B pipeline/test_sante_univers.py
"""
from __future__ import annotations

import http.server
import json
import os
import pathlib
import shutil
import struct
import subprocess
import sys
import tempfile
import threading
import unittest
from unittest import mock
import zipfile

ICI = pathlib.Path(__file__).resolve().parent
ROOT = ICI.parent
sys.path.insert(0, str(ICI))
sys.path.insert(0, str(ICI / 'fusion'))

import sante_univers as su
import carte


def _mini_npy_f64(val: float) -> bytes:
    header = "{'descr': '<f8', 'fortran_order': False, 'shape': (), }"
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


def _creer_web_bridge_minimal(root: pathlib.Path) -> pathlib.Path:
    wb = root / 'pipeline' / 'web_bridge'
    wb.mkdir(parents=True, exist_ok=True)
    (wb / 'serveur_univers.py').write_text('# pont web\n', encoding='utf-8')
    (wb / 'client.html').write_text('<!doctype html><title>Univers</title>\n', encoding='utf-8')
    (wb / 'lancer_tunnel_univers.ps1').write_text('Write-Output "OK"\n', encoding='utf-8')
    return wb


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
        self.assertLess(data['duree_ms'], 5000.0)

        par_id = {e['id']: e for e in data['etages']}
        self.assertEqual(par_id['pc']['statut'], su.OK, par_id['pc'])
        self.assertGreaterEqual(par_id['pc']['details']['liens_physiques_ntfs'], 256)
        self.assertGreaterEqual(par_id['pc']['details']['nb_trous_noirs_dr4'], 26)
        self.assertTrue(par_id['film_20m']['details']['reprise']['zip_valide'])
        self.assertEqual(par_id['web_firebase']['details']['fuites_secrets'], [])
        self.assertEqual(par_id['web_firebase']['statut'], su.OK, par_id['web_firebase'])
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
            (vf / 'lanceur.pid').write_text(str(os.getpid()), encoding='utf-8')

            rep = vf / 'film' / 'reprise.npz'
            rep.write_bytes(b'NOT_A_ZIP_TRUNCATED')
            cfg = su.ConfigSante(
                repo_dir=root, pc_dir=pc, vingt_fin_dir=vf,
                tmp_natif_dir=root, pause_file=root / 'pause.txt',
            )
            res_bad = su.verifier_film_20m(cfg)
            self.assertEqual(res_bad['statut'], su.ALERTE)
            self.assertFalse(res_bad['details']['reprise']['zip_valide'])

            _creer_reprise_valide(rep, t_ga=6.25)
            res_ok = su.verifier_film_20m(cfg)
            self.assertEqual(res_ok['statut'], su.OK, res_ok)
            self.assertTrue(res_ok['details']['reprise']['zip_valide'])
            self.assertAlmostEqual(res_ok['details']['reprise']['t_ga'], 6.25, places=6)
            self.assertAlmostEqual(res_ok['details']['pct_vers_10ga'], 62.5, places=2)
            self.assertTrue(res_ok['details']['processus']['lanceur_actif'])

    def test_04_pause_libre_auto_web_live_vs_manuelle(self) -> None:
        with tempfile.TemporaryDirectory() as td:
            root = pathlib.Path(td)
            pfile = root / 'pause_carte.txt'
            cfg = su.ConfigSante(
                repo_dir=root, pc_dir=root, vingt_fin_dir=root,
                tmp_natif_dir=root, pause_file=pfile, check_nvidia=False,
            )
            r0 = su.verifier_gpu_pause(cfg)
            self.assertEqual(r0['statut'], su.OK)
            self.assertEqual(r0['details']['pause']['mode'], 'libre')

            # Pause auto:web-live posée par le pont web
            carte.poser_pause('web-live', chemin=str(pfile), auto=True)
            r1 = su.verifier_gpu_pause(cfg)
            self.assertEqual(r1['statut'], su.OK)
            self.assertEqual(r1['details']['pause']['mode'], 'auto')
            self.assertEqual(r1['details']['pause']['raison'], 'web-live')

            # Le gardien (exclure_prefixes_auto=('auto:web-live',)) NE retire PAS auto:web-live
            self.assertFalse(carte.lever_pause(str(pfile), seulement_si_auto=True, exclure_prefixes_auto=('auto:web-live',)))
            self.assertTrue(pfile.exists())

            # Un appel poser_pause auto avec protection ne l'écrase pas non plus
            carte.poser_pause('jeu detecte', chemin=str(pfile), auto=True, proteger_prefixes_auto=('auto:web-live',))
            self.assertEqual(carte.lire_etat_pause(str(pfile))['raison'], 'web-live')

            # Le pont web (prefixe_auto='auto:web-live') retire bien SA pause
            self.assertTrue(carte.lever_pause(str(pfile), seulement_si_auto=True, prefixe_auto='auto:web-live'))
            self.assertFalse(pfile.exists())

            # Inversement, le pont web ne retire PAS une pause auto du gardien ni une pause manuelle
            carte.poser_pause('plein ecran D3D', chemin=str(pfile), auto=True)
            self.assertFalse(carte.lever_pause(str(pfile), prefixe_auto='auto:web-live'))
            self.assertTrue(pfile.exists())
            self.assertTrue(carte.lever_pause(str(pfile), seulement_si_auto=True, exclure_prefixes_auto=('auto:web-live',)))
            self.assertFalse(pfile.exists())

            # Pause manuelle posée par Marc -> ni web-live ni gardien ne la touche
            pfile.write_text('pause manuelle Marc\n', encoding='utf-8')
            r2 = su.verifier_gpu_pause(cfg)
            self.assertEqual(r2['statut'], su.ATTENTION)
            self.assertEqual(r2['details']['pause']['mode'], 'manuelle')
            self.assertFalse(carte.lever_pause(str(pfile), prefixe_auto='auto:web-live'))
            self.assertTrue(pfile.exists())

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

    def test_06_web_bridge_fichiers_health_cloudflared_et_secrets(self) -> None:
        with tempfile.TemporaryDirectory() as td:
            root = pathlib.Path(td)
            cfg_vide = su.ConfigSante(
                repo_dir=root, pc_dir=root, vingt_fin_dir=root,
                tmp_natif_dir=root, pause_file=root / 'pause.txt',
                check_web_live=False,
            )
            # 1) Fichiers web_bridge absents -> ALERTE
            r_miss = su.verifier_web_firebase(cfg_vide)
            self.assertEqual(r_miss['statut'], su.ALERTE)
            self.assertEqual(len(r_miss['details']['web_bridge_fichiers_manquants']), 3)

            # 2) Fichiers présents + serveur /health local mocké + PID cloudflared vivant -> OK
            wb = _creer_web_bridge_minimal(root)
            (root / 'cloudflared_univers.pid').write_text(str(os.getpid()), encoding='utf-8')

            payload = {'ok': True, 'engine_running': False, 'clients': 0, 'pause_owner': None, 'idle_seconds': 0}

            class Handler(http.server.BaseHTTPRequestHandler):
                def do_GET(self):
                    body = json.dumps(payload).encode('utf-8')
                    self.send_response(200)
                    self.send_header('Content-Type', 'application/json')
                    self.send_header('Content-Length', str(len(body)))
                    self.end_headers()
                    self.wfile.write(body)

                def log_message(self, *args):
                    pass

            srv = http.server.ThreadingHTTPServer(('127.0.0.1', 0), Handler)
            port = srv.server_address[1]
            th = threading.Thread(target=srv.serve_forever, daemon=True)
            th.start()
            try:
                cfg_live = su.ConfigSante(
                    repo_dir=root, pc_dir=root, vingt_fin_dir=root,
                    tmp_natif_dir=root, pause_file=root / 'pause.txt',
                    check_web_live=True,
                    web_bridge_health_url=f'http://127.0.0.1:{port}/health',
                )
                r_ok = su.verifier_web_firebase(cfg_live)
                self.assertEqual(r_ok['statut'], su.OK, r_ok)
                self.assertTrue(r_ok['details']['pont_web']['actif'])
                self.assertEqual(r_ok['details']['pont_web']['clients'], 0)
                self.assertTrue(r_ok['details']['cloudflared']['actif'])
                self.assertEqual(r_ok['details']['cloudflared']['pid'], os.getpid())

                # 3) /health renvoie ok=False -> ALERTE
                payload['ok'] = False
                r_bad_health = su.verifier_web_firebase(cfg_live)
                self.assertEqual(r_bad_health['statut'], su.ALERTE)
                payload['ok'] = True
            finally:
                srv.shutdown()
                srv.server_close()

            # 4) Injection d'un faux token Cloudflare Tunnel dans web_bridge/ -> ALERTE
            faux_tok = 'eyJhIjoi' + ('A' * 48)
            leak_cf = wb / 'leak_token.txt'
            leak_cf.write_text(f'TOKEN={faux_tok}\n', encoding='utf-8')
            r_cf = su.verifier_web_firebase(cfg_vide)
            self.assertEqual(r_cf['statut'], su.ALERTE)
            self.assertTrue(any('Cloudflare' in f for f in r_cf['details']['fuites_secrets']), r_cf['details'])
            leak_cf.unlink()

            # 5) Injection d'un e-mail personnel dans infra/ -> ALERTE
            (root / 'infra').mkdir(exist_ok=True)
            (root / 'infra' / 'leak.txt').write_text('owner=utilisateur.test@gmail.com\n', encoding='utf-8')
            r_mail = su.verifier_web_firebase(cfg_vide)
            self.assertEqual(r_mail['statut'], su.ALERTE)
            self.assertTrue(len(r_mail['details']['fuites_secrets']) >= 1)

    def test_07_mode_emploi_present_et_complet(self) -> None:
        doc = ROOT / 'docs' / 'MODE_EMPLOI.md'
        self.assertTrue(doc.is_file())
        txt = doc.read_text(encoding='utf-8')
        for mot in (
            'UniversPC.exe', 'univers.hubperso.com', 'Cloudflare',
            'Gaia BH1', 'M87*', 'Sagittarius A*', 'Ceintures repères',
            'Passé contraint', 'DESI DR2', 'SH0ES', 'Mode cinéma',
            'auto:web-live', 'Pause-Reprise Univers', 'sante_univers.py', '-Basculer',
        ):
            self.assertIn(mot, txt, f'Mot-clé attendu absent de docs/MODE_EMPLOI.md : {mot}')

    def test_08_gardien_ps1_protection_auto_web_live(self) -> None:
        pwsh = shutil.which('pwsh') or shutil.which('powershell')
        if not pwsh:
            self.skipTest('pwsh/powershell absent')
        gardien = ROOT / 'pipeline' / 'fusion' / 'gardien_univers.ps1'
        with tempfile.TemporaryDirectory() as td:
            pf = pathlib.Path(td) / 'pause_carte.txt'
            cmd = (
                f". '{gardien}' -ChargerFonctionsSeulement -PauseFichier '{pf}'; "
                f"[System.IO.File]::WriteAllText('{pf}', \"auto:web-live|2026-12-02T16:00:00`n\", [System.Text.UTF8Encoding]::new($false)); "
                f"$e1 = Get-PauseEtat '{pf}'; "
                "if (-not (Test-EstPauseWebLive $e1)) { throw 'web-live non reconnu' }; "
                f"if (Set-PauseAuto 'UniversPC.exe' '{pf}') {{ throw 'Set-PauseAuto a ecrase web-live' }}; "
                f"if (Clear-PauseAuto '{pf}') {{ throw 'Clear-PauseAuto par defaut a retire web-live' }}; "
                f"if (-not (Test-Path -LiteralPath '{pf}')) {{ throw 'pause web-live disparue' }}; "
                f"if (-not (Clear-PauseAuto '{pf}' -PrefixeAuto 'auto:web-live' -ExclurePrefixes @())) {{ throw 'nettoyage orphelin web-live echoue' }}; "
                f"if (Test-Path -LiteralPath '{pf}') {{ throw 'pause orpheline non supprimee' }}; "
                f"if (-not (Set-PauseAuto 'jeu detecte' '{pf}')) {{ throw 'Set-PauseAuto jeu echoue' }}; "
                f"if (-not (Clear-PauseAuto '{pf}')) {{ throw 'Clear-PauseAuto jeu echoue' }}; "
                f"Set-PauseManuelle 'pause manuelle Marc' '{pf}'; "
                f"if (Clear-PauseAuto '{pf}' -PrefixeAuto 'auto:web-live' -ExclurePrefixes @()) {{ throw 'pause manuelle retiree' }}; "
                "Write-Output 'GARDIEN_WEB_LIVE_OK'"
            )
            res = subprocess.run([pwsh, '-NoProfile', '-Command', cmd], capture_output=True, text=True, errors='replace', timeout=20)
            self.assertEqual(res.returncode, 0, f'{res.stdout}\n{res.stderr}')
            self.assertIn('GARDIEN_WEB_LIVE_OK', res.stdout)


if __name__ == '__main__':
    unittest.main(verbosity=2)
