#!/usr/bin/env python3
"""Tests de régression permanents (Tier 5) couvrant GAP-01..GAP-08.

Exécution autonome (zéro dépendance tiers, zéro écriture dans le dépôt) :
  python -B pipeline/test_hardening_tier5.py
"""
from __future__ import annotations

import os
import re
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parent.parent


def _clean_env(extra: dict[str, str] | None = None, remove: tuple[str, ...] = ()) -> dict[str, str]:
    env = os.environ.copy()
    env["PYTHONDONTWRITEBYTECODE"] = "1"
    for k in remove:
        env.pop(k, None)
    if extra:
        env.update(extra)
    return env


def _git_bash() -> str | None:
    if sys.platform == "win32":
        cand = Path(r"C:\Program Files\Git\bin\bash.exe")
        if cand.is_file():
            return str(cand)
    return shutil.which("bash")


class TestTier5Hardening(unittest.TestCase):
    def test_gap01_veilleur_calcul_launcher_resolution(self) -> None:
        ps1 = REPO_ROOT / "pipeline" / "fusion" / "veilleur_calcul.ps1"
        text = ps1.read_text(encoding="utf-8")
        self.assertNotIn("analyse-architecture", text)
        self.assertIn("Join-Path $PSScriptRoot 'lancer_rencontre.sh'", text)
        self.assertTrue((ps1.parent / "lancer_rencontre.sh").is_file())

        if sys.platform == "win32":
            ps_exe = shutil.which("powershell.exe") or shutil.which("pwsh")
            self.assertIsNotNone(ps_exe, "powershell.exe requis sous Windows")
            probe = (
                f"$PSScriptRoot = '{ps1.parent}'; "
                "$l = Join-Path $PSScriptRoot 'lancer_rencontre.sh'; "
                "if (-not (Test-Path $l -PathType Leaf)) { exit 2 }; "
                "Write-Output (Resolve-Path $l).Path"
            )
            res = subprocess.run(
                [ps_exe, "-NoProfile", "-Command", probe],
                capture_output=True,
                text=True,
                timeout=15,
            )
            self.assertEqual(res.returncode, 0, res.stderr)
            self.assertEqual(
                Path(res.stdout.strip()).resolve(),
                (REPO_ROOT / "pipeline" / "fusion" / "lancer_rencontre.sh").resolve(),
            )

    def test_gap02_ondes_import_safety_and_lib_fallback(self) -> None:
        ondes_dir = REPO_ROOT / "pipeline" / "ondes"
        with tempfile.TemporaryDirectory(prefix="t5_gap02_") as tmp:
            tmp_path = Path(tmp)
            ondes_data = tmp_path / "ondes_data"
            pc_data = tmp_path / "pc_data"
            ondes_data.mkdir()
            pc_data.mkdir()

            code = (
                "import os, sys; "
                f"sys.path.insert(0, {str(ondes_dir)!r}); "
                "import avancement, lot_irsa; "
                "assert avancement.D == os.environ['UNIVERS_ONDES_DATA'], avancement.D; "
                "assert avancement.PC == os.environ['UNIVERS_PC_DIR'], avancement.PC; "
                "assert lot_irsa.D == os.environ['UNIVERS_ONDES_DATA'], lot_irsa.D; "
                "assert lot_irsa.PC == os.environ['UNIVERS_PC_DIR'], lot_irsa.PC; "
                "assert lot_irsa.progres('bande_inconnue') == 'bande_inconnue'; "
                "print('IMPORT_OK')"
            )
            env = _clean_env(
                extra={
                    "UNIVERS_ONDES_DATA": str(ondes_data),
                    "UNIVERS_PC_DIR": str(pc_data),
                },
                remove=("LOCALAPPDATA",),
            )
            res = subprocess.run(
                [sys.executable, "-B", "-c", code],
                env=env,
                capture_output=True,
                text=True,
                timeout=5,
            )
            self.assertEqual(res.returncode, 0, res.stderr)
            self.assertIn("IMPORT_OK", res.stdout)
            self.assertEqual(list(ondes_data.rglob("*")), [])
            self.assertEqual(list(pc_data.rglob("*")), [])

            # Vérifie que lot_irsa.main() échoue proprement si LOCALAPPDATA est absent
            res_main = subprocess.run(
                [sys.executable, "-B", "-c", f"import sys; sys.path.insert(0, {str(ondes_dir)!r}); import lot_irsa; lot_irsa.main()"],
                env=env,
                capture_output=True,
                text=True,
                timeout=5,
            )
            self.assertNotEqual(res_main.returncode, 0)
            self.assertIn("LOCALAPPDATA", res_main.stderr + res_main.stdout)

    def test_gap03_balayage_windows_collision_and_whitespace(self) -> None:
        src_ps1 = REPO_ROOT / "pipeline" / "contraint" / "calcul" / "balayage_windows.ps1"
        text = src_ps1.read_text(encoding="utf-8")
        self.assertIn("IsNullOrWhiteSpace($env:UNIVERS_CONTRAINT_RESULTATS)", text)
        self.assertIn("-PathType Container", text)

        if sys.platform == "win32":
            ps_exe = shutil.which("powershell.exe") or shutil.which("pwsh")
            self.assertIsNotNone(ps_exe, "powershell.exe requis sous Windows")
            with tempfile.TemporaryDirectory(prefix="t5_gap03_") as tmp:
                repo = Path(tmp) / "repo"
                calcul = repo / "pipeline" / "contraint" / "calcul"
                calcul.mkdir(parents=True)
                ps1_copy = calcul / "balayage_windows.ps1"
                ps1_copy.write_text(text, encoding="utf-8")
                # Collision : un fichier régulier nommé 'resultats'
                (repo / "pipeline" / "contraint" / "resultats").write_text("not a dir", encoding="utf-8")

                env = _clean_env(extra={"UNIVERS_CONTRAINT_RESULTATS": "   "})
                res = subprocess.run(
                    [
                        ps_exe,
                        "-NoProfile",
                        "-ExecutionPolicy",
                        "Bypass",
                        "-File",
                        str(ps1_copy),
                        "-Premiere",
                        "2",
                        "-Derniere",
                        "1",
                    ],
                    env=env,
                    capture_output=True,
                    text=True,
                    timeout=15,
                )
                self.assertEqual(res.returncode, 0, res.stderr + res.stdout)
                log_file = repo / "donnees" / "contraint" / "balayage_windows.log"
                self.assertTrue(log_file.is_file(), "Le repli vers donnees/contraint a échoué")

        # Vérifie que les lecteurs Python UNIVERS_* ignorent les valeurs uniquement blanches
        probe = (
            "import sys; "
            f"sys.path.insert(0, {str(REPO_ROOT / 'pipeline' / 'natif')!r}); "
            "import avancement_csv; "
            "assert 'donnees' in avancement_csv._PC_DIR and avancement_csv._PC_DIR.strip() == avancement_csv._PC_DIR; "
            f"sys.path.insert(0, {str(REPO_ROOT / 'pipeline' / 'ondes')!r}); "
            "import avancement as ondes_av; "
            "assert 'donnees' in ondes_av.D and ondes_av.D.strip() == ondes_av.D; "
            "print('WHITESPACE_OK')"
        )
        env_ws = _clean_env(extra={"UNIVERS_PC_DIR": "   \t ", "UNIVERS_ONDES_DATA": "   "})
        res_py = subprocess.run(
            [sys.executable, "-B", "-c", probe],
            env=env_ws,
            capture_output=True,
            text=True,
            timeout=10,
        )
        self.assertEqual(res_py.returncode, 0, res_py.stderr)
        self.assertIn("WHITESPACE_OK", res_py.stdout)

    def test_gap04_ondes_fresh_empty_data_dir(self) -> None:
        ondes_dir = REPO_ROOT / "pipeline" / "ondes"
        envoi_py = ondes_dir / "envoi_tuiles.py"
        envoi_sh = ondes_dir / "envoi_continu.sh"
        file_sh = ondes_dir / "file_tuiles.sh"

        self.assertIn("mkdir -p", file_sh.read_text(encoding="utf-8"))
        self.assertIn("mkdir -p", envoi_sh.read_text(encoding="utf-8"))

        with tempfile.TemporaryDirectory(prefix="t5_gap04_") as tmp:
            fresh = Path(tmp) / "fresh_ondes"
            fresh.mkdir()
            env = _clean_env(extra={"UNIVERS_ONDES_DATA": str(fresh)})
            res = subprocess.run(
                [sys.executable, "-B", str(envoi_py), "fake"],
                env=env,
                capture_output=True,
                text=True,
                timeout=10,
            )
            self.assertEqual(res.returncode, 0, res.stderr + res.stdout)
            self.assertIn("fake : aucun paquet local", res.stdout)
            self.assertFalse((fresh / "tuiles_paquets" / ".envoi.lock").exists())

            bash = _git_bash()
            if bash:
                for sh in (envoi_sh, file_sh):
                    syntax = subprocess.run([bash, "-n", str(sh)], capture_output=True, text=True, timeout=10)
                    self.assertEqual(syntax.returncode, 0, f"bash -n {sh.name}: {syntax.stderr}")

                cmd = (
                    "mkdir -p logs && "
                    "s=$(du -sm tuiles_paquets brut 2>/dev/null | awk '{t+=$1} END{print t+0}') && "
                    "if [ \"$s\" -gt 25000 ] && [ -d tuiles_paquets ]; then echo NONEMPTY; else echo \"EMPTY:$s\"; fi"
                )
                probe_sh = subprocess.run(
                    [bash, "-c", cmd],
                    cwd=str(fresh),
                    capture_output=True,
                    text=True,
                    timeout=10,
                )
                self.assertEqual(probe_sh.returncode, 0, probe_sh.stderr + probe_sh.stdout)
                self.assertIn("EMPTY:0", probe_sh.stdout)
                self.assertTrue((fresh / "logs").is_dir())

    def test_gap05_report_and_inventory_parity(self) -> None:
        html_path = REPO_ROOT / "rapport-univers.html"
        inv_path = REPO_ROOT / "docs" / "INVENTAIRE_CONSOLIDATION.md"
        html = html_path.read_text(encoding="utf-8")
        inv = inv_path.read_text(encoding="utf-8")

        # 35 lignes dans #table-35 totalisant 21 067 entrées et 33 137 802 711 octets
        tbody_m = re.search(r'<table id="table-35">.*?<tbody>(.*?)</tbody>', html, re.S)
        self.assertIsNotNone(tbody_m)
        row_matches = re.findall(
            r'<td class="num" data-label="Fichiers" data-value="(\d+)">.*?'
            r'<td class="num" data-label="Volume" data-value="(\d+)">',
            tbody_m.group(1),
            re.S,
        )
        self.assertEqual(len(row_matches), 35)
        self.assertEqual(sum(int(f) for f, _ in row_matches), 21067)
        self.assertEqual(sum(int(b) for _, b in row_matches), 33137802711)

        # Le SHA affiché sur appli-pc doit être un ancêtre réel de HEAD (hors clone superficiel CI)
        sha_m = re.search(r"appli-pc \((\w+)\)", html)
        self.assertIsNotNone(sha_m)
        cited_sha = sha_m.group(1)
        is_shallow = subprocess.check_output(
            ["git", "-C", str(REPO_ROOT), "rev-parse", "--is-shallow-repository"],
            text=True,
        ).strip() == "true"
        if not is_shallow:
            anc = subprocess.run(
                ["git", "-C", str(REPO_ROOT), "merge-base", "--is-ancestor", cited_sha, "HEAD"],
                capture_output=True,
                text=True,
            )
            self.assertEqual(anc.returncode, 0, f"SHA {cited_sha} n'est pas ancêtre de HEAD")

            # Comptes de commits cohérents avec HEAD lorsque l'arbre est propre
            st = subprocess.run(["git", "-C", str(REPO_ROOT), "status", "--porcelain"], capture_output=True, text=True)
            head_cnt = subprocess.check_output(["git", "-C", str(REPO_ROOT), "rev-list", "--count", "HEAD"], text=True).strip()
            all_cnt = subprocess.check_output(["git", "-C", str(REPO_ROOT), "rev-list", "--count", "--all"], text=True).strip()
            if not st.stdout.strip():
                self.assertIn(f"<code>{head_cnt}</code> commits sur la branche active", html)
                self.assertIn(f"<code>{all_cnt}</code> commits toutes branches confondues", html)
                self.assertIn(f"({head_cnt} commits)", inv)

    def test_gap06_bare_filename_makedirs(self) -> None:
        with tempfile.TemporaryDirectory(prefix="t5_gap06_") as tmp:
            tmp_path = Path(tmp)
            res = subprocess.run(
                [sys.executable, "-B", str(REPO_ROOT / "app" / "build.py"), "bare_out.html"],
                cwd=str(tmp_path),
                env=_clean_env(),
                capture_output=True,
                text=True,
                timeout=30,
            )
            self.assertEqual(res.returncode, 0, res.stderr + res.stdout)
            out_file = tmp_path / "bare_out.html"
            self.assertTrue(out_file.is_file())
            content = out_file.read_text(encoding="utf-8")
            self.assertGreater(len(content), 1_000_000)
            self.assertNotIn("/*__DATA__*/", content)
            self.assertNotIn("/*__JS__*/", content)

            # fiches_systeme_solaire.Fiches().write avec nom de fichier nu
            probe_ss = (
                "import sys; "
                f"sys.path.insert(0, {str(REPO_ROOT / 'pipeline' / 'natif')!r}); "
                "import fiches_systeme_solaire as ss; "
                "f = ss.Fiches(); "
                "f.write('bare_ss.tsv', [], ['test'])"
            )
            res_ss = subprocess.run(
                [sys.executable, "-B", "-c", probe_ss],
                cwd=str(tmp_path),
                env=_clean_env(),
                capture_output=True,
                text=True,
                timeout=10,
            )
            self.assertEqual(res_ss.returncode, 0, res_ss.stderr)
            self.assertTrue((tmp_path / "bare_ss.tsv").is_file())

        for rel in ("fiches_petits_corps.py", "fiches_sondes.py", "fiches_systeme_solaire.py"):
            src = (REPO_ROOT / "pipeline" / "natif" / rel).read_text(encoding="utf-8")
            self.assertIn("os.path.dirname(os.path.abspath(", src, rel)

    def test_gap07_app_test_no_legacy_container_paths(self) -> None:
        test_dir = REPO_ROOT / "app" / "test"
        for py in sorted(test_dir.rglob("*.py")):
            txt = py.read_text(encoding="utf-8")
            self.assertNotIn("/home/claude", txt, str(py))
            self.assertNotIn("/mnt/user-data", txt, str(py))
            self.assertNotIn("'/tmp/", txt, str(py))
            self.assertNotIn('"/tmp/', txt, str(py))
            compile(txt, str(py), "exec")

        lost_txt = (test_dir / "lost.py").read_text(encoding="utf-8")
        self.assertIn("shots.py", lost_txt)
        self.assertIn("U_URL", lost_txt)
        self.assertIn("tempfile.gettempdir()", lost_txt)

    def test_gap08_rapport_tri_mobile_sync(self) -> None:
        html_path = REPO_ROOT / "rapport-univers.html"
        if sys.platform != "win32":
            self.skipTest("Playwright Chromium vérifié sous Windows dans la suite locale")

        from playwright.sync_api import sync_playwright

        with sync_playwright() as p:
            browser = p.chromium.launch()
            page = browser.new_page(viewport={"width": 1440, "height": 900})
            page.route("**/*", lambda route: route.abort() if route.request.url.startswith(("http://", "https://")) else route.continue_())
            errors: list[str] = []
            page.on("pageerror", lambda e: errors.append(str(e)))
            page.goto(html_path.resolve().as_uri())
            page.click("#tab-structure")

            col3_btn = "#table-35 thead th:nth-child(3) button"
            page.click(col3_btn)
            self.assertEqual(page.get_attribute("#table-35 thead th:nth-child(3)", "aria-sort"), "ascending")
            self.assertEqual(page.input_value("#tri-mobile"), "2:asc")

            page.click(col3_btn)
            self.assertEqual(page.get_attribute("#table-35 thead th:nth-child(3)", "aria-sort"), "descending")
            self.assertEqual(page.input_value("#tri-mobile"), "2:desc")

            # Colonne 5 sans option dédiée : ne doit pas rester sur une ancienne valeur trompeuse
            page.click("#table-35 thead th:nth-child(5) button")
            self.assertEqual(page.evaluate("document.getElementById('tri-mobile').selectedIndex"), -1)
            self.assertEqual(errors, [])
            browser.close()


if __name__ == "__main__":
    unittest.main(verbosity=2)
