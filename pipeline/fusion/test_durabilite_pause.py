#!/usr/bin/env python3
"""Tests unitaires pour la pause automatique jeu/GPU et la durabilité des calculs (100 % CPU, 0 GPU).

Ne touche JAMAIS `C:/tmp/natif/pause_carte.txt` ni le calcul 20 M en cours : tous les tests de fichiers
utilisent des répertoires temporaires isolés.

Couvre :
- distinction `auto:<raison>|<horodatage>` vs pause manuelle dans `carte.py` (priorité manuelle stricte) ;
- détection plein écran D3D/Vulkan (`SHQueryUserNotificationState`), température GPU > 83 °C, disque < 80 Go ;
- syntaxe PowerShell stricte (`Parser::ParseFile`, 0 erreur) de `gardien_univers.ps1` et `reprendre_vingt_fin.ps1` ;
- modes `-InstallerTache -Simuler`, `-BasculerPause` isolé et `-Statut` lecture seule de `gardien_univers.ps1` ;
- sauvegarde tournante atomique `reprise.prev.npz` + repli automatique sur corruption dans `rencontre.py` et
  `reprendre_vingt_fin.ps1 -ReparerSiCorrompu`.

Usage : python -B pipeline/fusion/test_durabilite_pause.py
"""
from __future__ import annotations

import os
import shutil
import subprocess
import sys
import tempfile
import types
import unittest
from collections import namedtuple

import numpy as np

ICI = os.path.dirname(os.path.abspath(__file__))
if ICI not in sys.path:
    sys.path.insert(0, ICI)

import carte  # noqa: E402
import rencontre  # noqa: E402

GARDIEN_PS1 = os.path.join(ICI, 'gardien_univers.ps1')
REPRENDRE_PS1 = os.path.join(ICI, 'reprendre_vingt_fin.ps1')
FakeUsage = namedtuple('FakeUsage', ['total', 'used', 'free'])


class FakePool:
    def __init__(self):
        self.freed = 0

    def free_all_blocks(self):
        self.freed += 1


def make_fake_cupy():
    p_def, p_pin = FakePool(), FakePool()
    mod = types.SimpleNamespace(
        get_default_memory_pool=lambda: p_def,
        get_default_pinned_memory_pool=lambda: p_pin,
    )
    return mod, p_def, p_pin


def find_pwsh() -> str | None:
    for name in ('pwsh', 'powershell'):
        exe = shutil.which(name)
        if exe:
            return exe
    return None


def sample_state(n: int = 8) -> dict:
    return {
        'pos': np.ones((n, 3), dtype=np.float64),
        'vel': np.zeros((n, 3), dtype=np.float64),
        'm': np.ones((n,), dtype=np.float64),
        'eps': np.full((n,), 0.05, dtype=np.float64),
        'kind': np.ones((n,), dtype=np.int8),
        'gid': np.zeros((n,), dtype=np.int8),
    }


class TestDurabiliteEtPauseAuto(unittest.TestCase):
    def test_distinction_auto_vs_manuelle_dans_carte(self):
        with tempfile.TemporaryDirectory() as td:
            pf = os.path.join(td, 'pause_carte.txt')
            self.assertEqual(carte.lire_etat_pause(pf)['mode'], 'libre')

            # 1. Pose pause auto -> format auto:<raison>|<ts>
            carte.poser_pause('jeu plein ecran', chemin=pf, auto=True)
            e1 = carte.lire_etat_pause(pf)
            self.assertTrue(e1['actif'])
            self.assertEqual(e1['mode'], 'auto')
            self.assertEqual(e1['raison'], 'jeu plein ecran')
            self.assertTrue(e1['horodatage'])

            fake_cp, p_def, p_pin = make_fake_cupy()
            r1 = carte.prise(12000.0, pause_fichier=pf, cp_module=fake_cp)
            self.assertIn('pause automatique', r1)
            self.assertEqual(p_def.freed, 1)
            self.assertEqual(p_pin.freed, 1)

            # 2. Levée auto retire bien la pause auto
            self.assertTrue(carte.lever_pause(pf, seulement_si_auto=True))
            self.assertFalse(os.path.exists(pf))

            # 3. Pose pause manuelle -> une pause auto NE L'ÉCRASE JAMAIS et lever_pause(seulement_si_auto=True) NE LA RETIRE JAMAIS
            carte.poser_pause('pause manuelle Marc', chemin=pf, auto=False)
            e2 = carte.lire_etat_pause(pf)
            self.assertEqual(e2['mode'], 'manuel')

            carte.poser_pause('jeu detecte', chemin=pf, auto=True)
            self.assertEqual(carte.lire_etat_pause(pf)['mode'], 'manuel')

            self.assertFalse(carte.lever_pause(pf, seulement_si_auto=True))
            self.assertTrue(os.path.exists(pf))

            r2 = carte.prise(12000.0, pause_fichier=pf)
            self.assertIn('pause demandée', r2)

            # Levée explicite (manuelle) la retire bien
            self.assertTrue(carte.lever_pause(pf, seulement_si_auto=False))
            self.assertFalse(os.path.exists(pf))

    def test_securites_plein_ecran_temperature_et_disque(self):
        go = 1024 ** 3
        with tempfile.TemporaryDirectory() as td:
            no_pause = os.path.join(td, 'absent.txt')

            def smi_ok(args):
                if '--query-compute-apps=name' in args:
                    return ''
                if '--query-gpu=memory.used,utilization.gpu,memory.total' in args:
                    return '3200, 2, 16303\n'
                if '--query-gpu=temperature.gpu' in args:
                    return '52\n'
                return ''

            # 1. Plein écran D3D/Vulkan -> déclenche pause + free CuPy
            cp1, d1, _ = make_fake_cupy()
            r_pe = carte.prise(
                0.0,
                pause_fichier=no_pause,
                cp_module=cp1,
                smi_fn=smi_ok,
                procs_fn=lambda: ['explorer.exe'],
                plein_ecran_fn=lambda: 'application plein écran DirectX/Vulkan détectée (QUNS=3)',
                disk_usage_fn=lambda _: FakeUsage(1000 * go, 400 * go, 600 * go),
                mem_par_proc_fn=lambda: [],
            )
            self.assertIsNotNone(r_pe)
            self.assertIn('plein écran', r_pe)
            self.assertEqual(d1.freed, 1)

            # 2. Température GPU > 83 °C -> déclenche sécurité thermique + free CuPy
            cp2, d2, _ = make_fake_cupy()

            def smi_chaud(args):
                if '--query-compute-apps=name' in args:
                    return ''
                if '--query-gpu=memory.used,utilization.gpu,memory.total' in args:
                    return '12000, 99, 16303\n'
                if '--query-gpu=temperature.gpu' in args:
                    return '87\n'
                return ''

            r_t = carte.prise(
                12000.0,
                pause_fichier=no_pause,
                cp_module=cp2,
                smi_fn=smi_chaud,
                procs_fn=lambda: ['explorer.exe'],
                plein_ecran_fn=lambda: None,
                disk_usage_fn=lambda _: FakeUsage(1000 * go, 400 * go, 600 * go),
                mem_par_proc_fn=lambda: [(os.getpid(), 'python', 12000.0)],
            )
            self.assertIsNotNone(r_t)
            self.assertIn('87 °C', r_t)
            self.assertEqual(d2.freed, 1)

            # 3. Espace disque < 80 Go -> déclenche sécurité disque + free CuPy
            cp3, d3, _ = make_fake_cupy()
            r_d = carte.prise(
                0.0,
                pause_fichier=no_pause,
                cp_module=cp3,
                smi_fn=smi_ok,
                procs_fn=lambda: ['explorer.exe'],
                plein_ecran_fn=lambda: None,
                disk_usage_fn=lambda _: FakeUsage(1000 * go, 950 * go, 50 * go),
                mem_par_proc_fn=lambda: [],
            )
            self.assertIsNotNone(r_d)
            self.assertIn('espace disque critique', r_d)
            self.assertEqual(d3.freed, 1)

    def test_rencontre_attendre_cede_immediatement_sur_pause_fichier(self):
        import time

        with tempfile.TemporaryDirectory() as td:
            pf = os.path.join(td, 'pause_carte.txt')
            fake_cp, p_def, p_pin = make_fake_cupy()
            sim = object.__new__(rencontre.Calcul)
            sim.cp = fake_cp
            sim.t_check = time.time()  # < 30 s : l'ancien garde-fou aurait ignoré pause_carte.txt

            # 1. Sans pause_carte.txt et t_check récent : retour immédiat (~10 µs) sans toucher aux pools
            t0 = time.perf_counter()
            sim.attendre(pause_fichier=pf)
            self.assertLess(time.perf_counter() - t0, 0.5)
            self.assertEqual(p_def.freed, 0)

            # 2. Avec pause_carte.txt + UNIVERS_CEDER=1 : libère CuPy et sort code 3 en < 1 s même si t_check < 30 s
            carte.poser_pause('UniversPC.exe actif', chemin=pf, auto=True)
            prev_ceder = os.environ.get('UNIVERS_CEDER')
            os.environ['UNIVERS_CEDER'] = '1'
            try:
                t1 = time.perf_counter()
                with self.assertRaises(SystemExit) as cm:
                    sim.attendre(pause_fichier=pf)
                dt = time.perf_counter() - t1
                self.assertEqual(cm.exception.code, 3)
                self.assertLess(dt, 1.0)
                self.assertGreaterEqual(p_def.freed, 1)
                self.assertGreaterEqual(p_pin.freed, 1)
            finally:
                if prev_ceder is None:
                    os.environ.pop('UNIVERS_CEDER', None)
                else:
                    os.environ['UNIVERS_CEDER'] = prev_ceder

    def test_sauvegarde_tournante_reprise_prev_et_repli_corruption(self):
        with tempfile.TemporaryDirectory() as td:
            # 1er checkpoint t = 1.0 -> reprise.npz créé, pas encore de prev
            rencontre.sauvegarder_reprise(td, 1.0, sample_state(8))
            p_main = os.path.join(td, 'reprise.npz')
            p_prev = os.path.join(td, 'reprise.prev.npz')
            self.assertTrue(rencontre.verifier_reprise_npz(p_main))
            self.assertFalse(os.path.exists(p_prev))
            self.assertFalse(os.path.exists(os.path.join(td, 'reprise.tmp.npz')))

            # 2e checkpoint t = 2.0 -> t=1.0 bascule dans reprise.prev.npz, t=2.0 dans reprise.npz
            rencontre.sauvegarder_reprise(td, 2.0, sample_state(10))
            self.assertTrue(rencontre.verifier_reprise_npz(p_main))
            self.assertTrue(rencontre.verifier_reprise_npz(p_prev))
            with np.load(p_main) as z:
                self.assertAlmostEqual(float(z['t']), 2.0)
            with np.load(p_prev) as z:
                self.assertAlmostEqual(float(z['t']), 1.0)

            # Corruption/troncature de reprise.npz -> choisir_reprise_valide bascule automatiquement sur reprise.prev.npz
            with open(p_main, 'wb') as f:
                f.write(b'CORROMPU_TRONQUE')
            self.assertFalse(rencontre.verifier_reprise_npz(p_main))
            choisi = rencontre.choisir_reprise_valide(td)
            self.assertEqual(choisi, p_prev)

            # Test du réparateur PowerShell -ReparerSiCorrompu sur un dossier film/ temporaire
            pwsh = find_pwsh()
            if pwsh:
                film = os.path.join(td, 'film')
                os.makedirs(film, exist_ok=True)
                shutil.copy2(p_prev, os.path.join(film, 'reprise.prev.npz'))
                with open(os.path.join(film, 'reprise.npz'), 'wb') as f:
                    f.write(b'TRONQUE')
                res = subprocess.run(
                    [pwsh, '-NoProfile', '-File', REPRENDRE_PS1, '-ReparerSiCorrompu', '-Sortie', td, '-PythonExe', sys.executable],
                    capture_output=True, text=True, errors='replace', timeout=30,
                )
                self.assertEqual(res.returncode, 0, f'ReparerSiCorrompu échoué : {res.stdout} {res.stderr}')
                self.assertTrue(rencontre.verifier_reprise_npz(os.path.join(film, 'reprise.npz')))
                self.assertTrue(any(n.startswith('reprise.corrompu.') for n in os.listdir(film)))

    def test_powershell_gardien_et_reprendre_syntaxe_et_modes_isoles(self):
        pwsh = find_pwsh()
        if not pwsh:
            self.skipTest('pwsh/powershell absent')

        # 1. Parser::ParseFile sur les deux scripts PowerShell (0 erreur)
        for script in (GARDIEN_PS1, REPRENDRE_PS1):
            self.assertTrue(os.path.isfile(script))
            cmd = (
                "$errs = $null; "
                f"[void][System.Management.Automation.Language.Parser]::ParseFile('{script}', [ref]$null, [ref]$errs); "
                "if ($errs.Count -gt 0) { $errs | ForEach-Object { Write-Error $_.Message }; exit 1 } else { Write-Output 'PARSE_OK' }"
            )
            res = subprocess.run([pwsh, '-NoProfile', '-Command', cmd], capture_output=True, text=True, errors='replace', timeout=30)
            self.assertEqual(res.returncode, 0, f'Syntaxe PS invalide ({script}) : {res.stdout} {res.stderr}')
            self.assertIn('PARSE_OK', res.stdout)

        # 2. -InstallerTache -Simuler (0 modification système)
        res_sim = subprocess.run(
            [pwsh, '-NoProfile', '-File', GARDIEN_PS1, '-InstallerTache', '-Simuler'],
            capture_output=True, text=True, errors='replace', timeout=30,
        )
        self.assertEqual(res_sim.returncode, 0, res_sim.stderr)
        self.assertIn('[SIMULATION]', res_sim.stdout)
        self.assertIn('Pause-Reprise Univers.lnk', res_sim.stdout)
        self.assertIn('Univers-Gardien-GPU', res_sim.stdout)

        # 3. -BasculerPause isolé sur fichier temporaire (libre -> manuel -> libre ; auto -> manuel)
        with tempfile.TemporaryDirectory() as td:
            pf = os.path.join(td, 'pause.txt')
            lf = os.path.join(td, 'gardien.log')

            r1 = subprocess.run(
                [pwsh, '-NoProfile', '-File', GARDIEN_PS1, '-BasculerPause', '-PauseFichier', pf, '-LogFichier', lf],
                capture_output=True, text=True, errors='replace', timeout=30,
            )
            self.assertEqual(r1.returncode, 0, r1.stderr)
            self.assertEqual(carte.lire_etat_pause(pf)['mode'], 'manuel')

            r2 = subprocess.run(
                [pwsh, '-NoProfile', '-File', GARDIEN_PS1, '-BasculerPause', '-PauseFichier', pf, '-LogFichier', lf],
                capture_output=True, text=True, errors='replace', timeout=30,
            )
            self.assertEqual(r2.returncode, 0, r2.stderr)
            self.assertEqual(carte.lire_etat_pause(pf)['mode'], 'libre')

            # Si pause auto active, le clic Bureau bascule en pause manuelle
            carte.poser_pause('plein ecran', chemin=pf, auto=True)
            r3 = subprocess.run(
                [pwsh, '-NoProfile', '-File', GARDIEN_PS1, '-BasculerPause', '-PauseFichier', pf, '-LogFichier', lf],
                capture_output=True, text=True, errors='replace', timeout=30,
            )
            self.assertEqual(r3.returncode, 0, r3.stderr)
            self.assertEqual(carte.lire_etat_pause(pf)['mode'], 'manuel')

        # 4. -Statut lecture seule
        res_st = subprocess.run(
            [pwsh, '-NoProfile', '-File', GARDIEN_PS1, '-Statut'],
            capture_output=True, text=True, errors='replace', timeout=30,
        )
        self.assertEqual(res_st.returncode, 0, res_st.stderr)
        self.assertIn('Etat du Gardien Univers', res_st.stdout)


if __name__ == '__main__':
    unittest.main(verbosity=2)
