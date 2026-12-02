#!/usr/bin/env python3
"""Tests unitaires pour le kit de reprise Film 20M (vingt-fin) et Colab 20M/50M (sans GPU).

Vérifie :
1. Intégrité de `C:\\tmp\\natif\\vingt-fin\\film\\reprise.npz` et `film.json` (si présents sur la machine).
2. Durcissement de `pipeline/fusion/carte.py` :
   - détection `pause_carte.txt` + libération explicite des pools CuPy (`free_all_blocks`) ;
   - bureau Windows 4K idle (~4,1 Go répartis sur ~25 petits processus) -> `libre` (aucun faux positif) ;
   - seuil VRAM `1500 Mo` par processus individuel autre (ex. jeu 1 800 Mo) -> détecté + libération CuPy ;
   - plafond global agrégé `5500 Mo` et marge libre minimale `1500 Mo` en calcul actif -> détecté + libération CuPy ;
   - utilisation GPU `> 25 %` par un autre processus et détection jeu DX12/Vulkan ;
   - non-régression pour `univers.exe` (essais cachés) et `dwm.exe` ;
   - commandes `--pause` / `--reprendre` en 1 ligne.
3. Syntaxe PowerShell stricte (`Parser::ParseFile`, 0 erreur) et mode `-Pause`/`-Reprendre` isolé de `reprendre_vingt_fin.ps1`.
4. Validité JSON / nbformat 4 / cellules (20M/50M, gaz 1/2, Drive, reprise) de `univers_colab_20m_50m.ipynb`.
5. Syntaxe bash (`bash -n`) de `lancer_colab.sh` et `lancer_rencontre.sh`, et absence de chemins Windows codés en dur dans `lancer_colab.sh`.

Usage : python -B pipeline/fusion/test_reprise_colab.py
"""
from __future__ import annotations

import json
import os
import shutil
import subprocess
import sys
import tempfile
import types
import unittest

import numpy as np

ICI = os.path.dirname(os.path.abspath(__file__))
if ICI not in sys.path:
    sys.path.insert(0, ICI)

import carte  # noqa: E402

VINGT_FIN = r'C:\tmp\natif\vingt-fin'
REPRISE_NPZ = os.path.join(VINGT_FIN, 'film', 'reprise.npz')
FILM_JSON = os.path.join(VINGT_FIN, 'film', 'film.json')
PS1_SCRIPT = os.path.join(ICI, 'reprendre_vingt_fin.ps1')
COLAB_NB = os.path.join(ICI, 'univers_colab_20m_50m.ipynb')
COLAB_SH = os.path.join(ICI, 'lancer_colab.sh')
RENCONTRE_SH = os.path.join(ICI, 'lancer_rencontre.sh')


class FakePool:
    def __init__(self):
        self.freed = 0

    def free_all_blocks(self):
        self.freed += 1


def make_fake_cupy():
    default_pool = FakePool()
    pinned_pool = FakePool()
    mod = types.SimpleNamespace(
        get_default_memory_pool=lambda: default_pool,
        get_default_pinned_memory_pool=lambda: pinned_pool,
    )
    return mod, default_pool, pinned_pool


def find_bash() -> str | None:
    for cand in (r'C:\Program Files\Git\bin\bash.exe', shutil.which('bash')):
        if cand and os.path.exists(cand):
            return cand
    return None


def find_pwsh() -> str | None:
    for name in ('pwsh', 'powershell'):
        exe = shutil.which(name)
        if exe:
            return exe
    return None


class TestRepriseEtColab(unittest.TestCase):
    def test_integrite_reprise_vingt_fin_si_present(self):
        if not os.path.exists(REPRISE_NPZ):
            self.skipTest(f'{REPRISE_NPZ} absent sur cette machine')

        self.assertTrue(os.path.exists(FILM_JSON))
        with open(FILM_JSON, encoding='utf-8') as f:
            fj = json.load(f)
        self.assertEqual(fj.get('version'), 3)
        dates = fj.get('dates', [])
        self.assertGreater(len(dates), 1000)
        self.assertGreaterEqual(float(dates[-1]['t']), 6.0)

        attendues = {'t', 'pos', 'vel', 'm', 'eps', 'kind', 'gid', 'h_gaz', 'naissance', 'age0'}
        with np.load(REPRISE_NPZ, allow_pickle=False) as z:
            self.assertTrue(attendues.issubset(set(z.files)), f'Clés manquantes : {attendues - set(z.files)}')
            t_rep = float(z['t'])
            self.assertGreaterEqual(t_rep, 6.0)
            self.assertLessEqual(t_rep, 10.0)
            n = z['pos'].shape[0]
            self.assertEqual(z['pos'].shape, (n, 3))
            self.assertEqual(z['vel'].shape, (n, 3))
            self.assertGreater(n, 20_000_000)
            for k in ('pos', 'vel', 'm', 'eps', 'h_gaz'):
                self.assertEqual(int(np.count_nonzero(~np.isfinite(z[k]))), 0, f'valeurs non finies dans {k}')

    def test_carte_pause_et_liberation_cupy(self):
        with tempfile.TemporaryDirectory() as td:
            pause = os.path.join(td, 'pause_carte.txt')
            fake_cp, p_def, p_pin = make_fake_cupy()

            carte.poser_pause('jeu test', chemin=pause)
            self.assertTrue(os.path.exists(pause))
            self.assertFalse(os.path.exists(pause + '.tmp'))

            raison = carte.prise(12000.0, pause_fichier=pause, cp_module=fake_cp)
            self.assertIsNotNone(raison)
            self.assertIn('pause demandée', raison)
            self.assertEqual(p_def.freed, 1)
            self.assertEqual(p_pin.freed, 1)

            self.assertTrue(carte.lever_pause(chemin=pause))
            self.assertFalse(os.path.exists(pause))
            self.assertFalse(carte.lever_pause(chemin=pause))

    def test_carte_bureau_idle_seuil_proc_1500_et_plafond_global_5500(self):
        with tempfile.TemporaryDirectory() as td:
            no_pause = os.path.join(td, 'absent.txt')

            def smi_bureau_4k(args):
                if '--query-compute-apps=name' in args:
                    return ''
                if '--query-gpu=memory.used,utilization.gpu,memory.total' in args:
                    return '4069, 0, 16303\n'
                return '# gpu pid type sm mem enc dec jpg ofa command\n0 999 C+G 0 1 - - - - dwm.exe\n'

            # 1. Bureau 4K Windows idle : 4 069 Mo répartis sur ~15 petits processus (< 1 500 Mo chacun, total < 5 500 Mo) -> libre !
            petits_procs = [(1000 + i, f'chrome_{i}', 250.0) for i in range(12)] + [(500, 'dwm', 1800.0)]
            r_idle = carte.prise(
                0.0,
                pause_fichier=no_pause,
                smi_fn=smi_bureau_4k,
                procs_fn=lambda: ['explorer.exe', 'chrome.exe'],
                mem_par_proc_fn=lambda: petits_procs,
            )
            self.assertIsNone(r_idle)

            # 2. Un seul autre processus dépasse 1 500 Mo (ex. jeu non listé à 1 850 Mo) -> détecté + libération CuPy
            fake_cp_p, p_def_p, p_pin_p = make_fake_cupy()
            r_proc = carte.prise(
                0.0,
                pause_fichier=no_pause,
                cp_module=fake_cp_p,
                smi_fn=smi_bureau_4k,
                procs_fn=lambda: ['explorer.exe', 'newgame.exe'],
                mem_par_proc_fn=lambda: [(2001, 'chrome', 300.0), (4242, 'NewGame', 1850.0)],
            )
            self.assertIsNotNone(r_proc)
            self.assertIn('NewGame', r_proc)
            self.assertIn('1500 Mo', r_proc)
            self.assertEqual(p_def_p.freed, 1)
            self.assertEqual(p_pin_p.freed, 1)

            # 3. Plafond global agrégé 5 500 Mo dépassé (même sans processus individuel > 1 500 Mo) -> détecté + libération CuPy
            fake_cp_g, p_def_g, _ = make_fake_cupy()

            def smi_global_haut(args):
                if '--query-compute-apps=name' in args:
                    return ''
                if '--query-gpu=memory.used,utilization.gpu,memory.total' in args:
                    return '6100, 4, 16303\n'
                return ''

            r_glob = carte.prise(
                0.0,
                pause_fichier=no_pause,
                cp_module=fake_cp_g,
                smi_fn=smi_global_haut,
                procs_fn=lambda: ['explorer.exe'],
                mem_par_proc_fn=lambda: [(3000 + i, f'app_{i}', 900.0) for i in range(6)],
            )
            self.assertIsNotNone(r_glob)
            self.assertIn('5500 Mo', r_glob)
            self.assertEqual(p_def_g.freed, 1)

            # 4a. Calcul 20 M normal sur bureau 4K (15 430 / 16 303 Mo -> 873 Mo libres >= 384 Mo) -> autorisé !
            def smi_20m_normal(args):
                if '--query-compute-apps=name' in args:
                    return 'python.exe\n'
                if '--query-gpu=memory.used,utilization.gpu,memory.total' in args:
                    return '15430, 98, 16303\n'
                return ''

            r_20m = carte.prise(
                12700.0,
                pause_fichier=no_pause,
                smi_fn=smi_20m_normal,
                procs_fn=lambda: ['explorer.exe', 'python.exe'],
                mem_par_proc_fn=lambda: [(os.getpid(), 'python', 12700.0), (2001, 'chrome', 900.0)],
            )
            self.assertIsNone(r_20m)

            # 4b. Marge VRAM libre critique (< 384 Mo) pendant calcul actif (16 000 / 16 303 Mo) -> détecté anti-TDR
            fake_cp_oom, p_def_oom, _ = make_fake_cupy()

            def smi_quasi_plein(args):
                if '--query-compute-apps=name' in args:
                    return 'python.exe\n'
                if '--query-gpu=memory.used,utilization.gpu,memory.total' in args:
                    return '16000, 10, 16303\n'
                return ''

            r_oom = carte.prise(
                12000.0,
                pause_fichier=no_pause,
                cp_module=fake_cp_oom,
                smi_fn=smi_quasi_plein,
                procs_fn=lambda: ['explorer.exe', 'python.exe'],
                mem_par_proc_fn=lambda: [(os.getpid(), 'python', 12000.0), (2001, 'chrome', 900.0)],
            )
            self.assertIsNotNone(r_oom)
            self.assertIn('VRAM libre critique', r_oom)
            self.assertGreaterEqual(p_def_oom.freed, 1)

    def test_carte_jeux_pmon_et_univers_exe(self):
        with tempfile.TemporaryDirectory() as td:
            no_pause = os.path.join(td, 'absent.txt')

            def smi_libre(args):
                if '--query-compute-apps=name' in args:
                    return 'python.exe\n'
                if '--query-gpu=memory.used,utilization.gpu,memory.total' in args:
                    return '12500, 12, 16303\n'
                return '# gpu pid type sm mem enc dec jpg ofa command\n0 99999 C 5 2 - - - - dwm.exe\n'

            # 1. Jeu Windows DX12/Vulkan détecté via tasklist
            fake_cp, p_def, _ = make_fake_cupy()
            r_jeu = carte.prise(
                12000.0,
                pause_fichier=no_pause,
                cp_module=fake_cp,
                smi_fn=smi_libre,
                procs_fn=lambda: ['explorer.exe', 'Cyberpunk2077.exe'],
                mem_par_proc_fn=lambda: [],
            )
            self.assertIsNotNone(r_jeu)
            self.assertIn('cyberpunk2077.exe', r_jeu.lower())
            self.assertEqual(p_def.freed, 1)

            # 2. Autre processus GPU > 25 % dans pmon -> détecté
            def smi_pmon_haut(args):
                if '--query-compute-apps=name' in args:
                    return 'python.exe\n'
                if '--query-gpu=memory.used,utilization.gpu,memory.total' in args:
                    return '12500, 50, 16303\n'
                return '# gpu pid type sm mem enc dec jpg ofa command\n0 42424 G 64 20 - - - - blender.exe\n'

            r_pmon = carte.prise(
                12000.0,
                pause_fichier=no_pause,
                smi_fn=smi_pmon_haut,
                procs_fn=lambda: ['explorer.exe'],
                mem_par_proc_fn=lambda: [(os.getpid(), 'python', 12000.0)],
            )
            self.assertIsNotNone(r_pmon)
            self.assertIn('64 %', r_pmon)
            self.assertIn('blender.exe', r_pmon)

            # 3. Essai headless `univers.exe` sur la carte -> ne bloque pas le calcul
            def smi_univers_essai(args):
                if '--query-compute-apps=name' in args:
                    return 'C:\\tmp\\natif\\build\\univers.exe\n'
                return '15000, 40, 16303\n'

            r_univ = carte.prise(
                0.0,
                pause_fichier=no_pause,
                smi_fn=smi_univers_essai,
                procs_fn=lambda: ['univers.exe'],
            )
            self.assertIsNone(r_univ)

    def test_syntaxe_powershell_reprendre_vingt_fin(self):
        self.assertTrue(os.path.exists(PS1_SCRIPT))
        pwsh = find_pwsh()
        if not pwsh:
            self.skipTest('pwsh/powershell absent')

        cmd = (
            "$errs = $null; "
            f"[void][System.Management.Automation.Language.Parser]::ParseFile('{PS1_SCRIPT}', [ref]$null, [ref]$errs); "
            "if ($errs.Count -gt 0) { $errs | ForEach-Object { Write-Error $_.Message }; exit 1 } else { Write-Output 'PARSE_OK' }"
        )
        res = subprocess.run([pwsh, '-NoProfile', '-Command', cmd], capture_output=True, text=True, errors='replace', timeout=30)
        self.assertEqual(res.returncode, 0, f'Erreur syntaxe PowerShell : {res.stdout} {res.stderr}')
        self.assertIn('PARSE_OK', res.stdout)

        with tempfile.TemporaryDirectory() as td:
            p_tmp = os.path.join(td, 'pause_test.txt')
            r_p = subprocess.run(
                [pwsh, '-NoProfile', '-File', PS1_SCRIPT, '-Pause', '-PauseFichier', p_tmp],
                capture_output=True, text=True, errors='replace', timeout=30,
            )
            self.assertEqual(r_p.returncode, 0, r_p.stderr)
            self.assertTrue(os.path.exists(p_tmp))

            r_r = subprocess.run(
                [pwsh, '-NoProfile', '-File', PS1_SCRIPT, '-Reprendre', '-PauseFichier', p_tmp],
                capture_output=True, text=True, errors='replace', timeout=30,
            )
            self.assertEqual(r_r.returncode, 0, r_r.stderr)
            self.assertFalse(os.path.exists(p_tmp))

    def test_validite_notebook_colab_20m_50m(self):
        self.assertTrue(os.path.exists(COLAB_NB))
        with open(COLAB_NB, encoding='utf-8') as f:
            nb = json.load(f)

        self.assertEqual(nb.get('nbformat'), 4)
        self.assertIn('cells', nb)
        self.assertGreaterEqual(len(nb['cells']), 6)

        tout_source = ''
        for idx, cell in enumerate(nb['cells']):
            self.assertIn(cell.get('cell_type'), ('markdown', 'code'), f'cell {idx}')
            self.assertIsInstance(cell.get('source'), list)
            src = ''.join(cell['source'])
            tout_source += '\n' + src
            if cell['cell_type'] == 'code':
                self.assertIn('outputs', cell)
                self.assertIn('execution_count', cell)
                compile(src, f'{COLAB_NB}#cell{idx}', 'exec')

        for attendu in ('drive.mount', 'FACTEUR_F', 'MODE_GAZ', 'lancer_colab.sh', 'reprise.npz', 'SAUVEGARDE_MA', 'appli-pc'):
            self.assertIn(attendu, tout_source, f'{attendu} absent du notebook Colab')

    def test_syntaxe_bash_scripts_fusion(self):
        bash = find_bash()
        if not bash:
            self.skipTest('bash absent')

        for script in (COLAB_SH, RENCONTRE_SH):
            self.assertTrue(os.path.exists(script), f'{script} introuvable')
            res = subprocess.run([bash, '-n', script], capture_output=True, text=True, errors='replace', timeout=20)
            self.assertEqual(res.returncode, 0, f'bash -n a échoué sur {script} : {res.stderr}')

        with open(COLAB_SH, encoding='utf-8') as f:
            contenu_colab = f.read()
        for interdit in ('C:/tmp', 'C:\\tmp', 'AppData', '/c/tmp'):
            self.assertNotIn(interdit, contenu_colab, f'chemin Windows interdit ({interdit}) dans lancer_colab.sh')
        self.assertIn('0|1|2', contenu_colab)
        self.assertLess(contenu_colab.index('film/reprise.npz'), contenu_colab.index('UNIVERS_DONNEES:?'))


if __name__ == '__main__':
    unittest.main(verbosity=2)
