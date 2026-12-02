#!/usr/bin/env python3
"""Tests automatisés de la stack Firebase Privée (sans réseau, sans GPU, sans déploiement).

Vérifie :
1. Validité JSON de `infra/firebase.json`, `infra/cors.json` et `infra/manifest.json`.
2. Cohérence `hosting.public == "web"`, `storage.rules == "infra/storage.rules"` et en-têtes de sécurité.
3. Fonctionnement de `python app/build.py` (rétrocompatible) et `python app/build.py --firebase`
   (`web/app.html`, `web/index.html`, `web/manifest.json`).
4. Substitution propre de `__AUTHORIZED_EMAIL__` dans `infra/storage.rules.tpl`, règles v2 et `allow write: if false`.
5. Substitution propre de `__FIREBASE_PROJECT_ID__` et en-tête `Range` dans `infra/cors.json`.
6. Zéro secret, clé privée ou adresse e-mail personnelle codé en dur dans `infra/` et `.github/workflows/deployer.yml`.
7. Validité YAML de `.github/workflows/deployer.yml` et déclencheur `workflow_dispatch` EXCLUSIF.

Usage : python -B infra/test_firebase_config.py
"""
from __future__ import annotations

import json
import os
import re
import subprocess
import sys
import tempfile
import unittest

INFRA_DIR = os.path.dirname(os.path.abspath(__file__))
REPO_DIR = os.path.normpath(os.path.join(INFRA_DIR, '..'))
BUILD_PY = os.path.join(REPO_DIR, 'app', 'build.py')
FIREBASE_JSON = os.path.join(INFRA_DIR, 'firebase.json')
STORAGE_TPL = os.path.join(INFRA_DIR, 'storage.rules.tpl')
CORS_JSON = os.path.join(INFRA_DIR, 'cors.json')
MANIFEST_JSON = os.path.join(INFRA_DIR, 'manifest.json')
AUTH_GATE_HTML = os.path.join(INFRA_DIR, 'web_auth_gate.html')
DEPLOYER_YML = os.path.join(REPO_DIR, '.github', 'workflows', 'deployer.yml')


def read_text(path: str) -> str:
    with open(path, encoding='utf-8') as f:
        return f.read()


class TestFirebaseConfig(unittest.TestCase):
    def test_firebase_json_et_entetes_securite(self):
        cfg = json.loads(read_text(FIREBASE_JSON))
        self.assertIn('hosting', cfg)
        self.assertIn('storage', cfg)
        self.assertEqual(cfg['hosting'].get('public'), 'web')
        self.assertEqual(cfg['storage'].get('rules'), 'infra/storage.rules')

        all_headers: dict[str, str] = {}
        for block in cfg['hosting'].get('headers', []):
            if block.get('source') == '**':
                for h in block.get('headers', []):
                    all_headers[h['key']] = h['value']

        self.assertIn('noindex', all_headers.get('X-Robots-Tag', '').lower())
        self.assertEqual(all_headers.get('X-Content-Type-Options'), 'nosniff')
        self.assertIn('Referrer-Policy', all_headers)
        self.assertIn('Cache-Control', all_headers)

    def test_cors_json_et_range(self):
        cors = json.loads(read_text(CORS_JSON))
        self.assertIsInstance(cors, list)
        self.assertGreaterEqual(len(cors), 1)
        rule = cors[0]
        origins = rule.get('origin', [])
        self.assertIn('https://univers.hubperso.com', origins)
        self.assertTrue(any('__FIREBASE_PROJECT_ID__' in o for o in origins))
        self.assertIn('GET', rule.get('method', []))
        self.assertIn('Range', rule.get('responseHeader', []))

        # Substitution projet -> JSON toujours valide
        rendu = json.loads(read_text(CORS_JSON).replace('__FIREBASE_PROJECT_ID__', 'univers-exemple'))
        self.assertIn('https://univers.hubperso.com', rendu[0]['origin'])
        self.assertIn('https://univers-exemple.web.app', rendu[0]['origin'])

    def test_manifest_pwa(self):
        m = json.loads(read_text(MANIFEST_JSON))
        self.assertEqual(m.get('display'), 'standalone')
        self.assertEqual(m.get('lang'), 'fr')
        self.assertTrue(m.get('name'))
        self.assertTrue(m.get('short_name'))
        self.assertTrue(m.get('background_color', '').startswith('#'))
        self.assertTrue(m.get('theme_color', '').startswith('#'))
        self.assertGreaterEqual(len(m.get('icons', [])), 1)

    def test_storage_rules_tpl_substitution_et_lecture_seule(self):
        tpl = read_text(STORAGE_TPL)
        self.assertIn("rules_version = '2';", tpl)
        self.assertIn('__AUTHORIZED_EMAIL__', tpl)
        self.assertIn('request.auth.token.email_verified == true', tpl)
        self.assertIn('allow write: if false;', tpl)

        rendu = tpl.replace('__AUTHORIZED_EMAIL__', 'exemple@example.invalid')
        self.assertNotIn('__AUTHORIZED_EMAIL__', rendu)
        self.assertIn("request.auth.token.email == 'exemple@example.invalid'", rendu)
        self.assertIn('allow write: if false;', rendu)

    def test_web_auth_gate_html(self):
        html = read_text(AUTH_GATE_HTML)
        self.assertIn('viewport-fit=cover', html)
        self.assertIn('noindex', html)
        self.assertIn('./manifest.json', html)
        self.assertIn('./firebase-config.js', html)
        self.assertIn('firebase-auth.js', html)
        self.assertIn('emailVerified', html)
        self.assertIn('authorizedEmailSha256', html)
        self.assertIn('signInWithPopup', html)
        self.assertIn('signInWithRedirect', html)
        self.assertIn('backdrop-filter', html)
        self.assertIn('id="btn-logout"', html)
        self.assertIn('aria-label="Déconnexion Google"', html)
        self.assertIn('prefers-reduced-motion', html)

    def test_build_py_retrocompatible_et_firebase_staging(self):
        with tempfile.TemporaryDirectory() as td:
            # 1. Mode classique rétrocompatible
            standalone = os.path.join(td, 'standalone.html')
            res1 = subprocess.run([sys.executable, BUILD_PY, standalone], capture_output=True, text=True, timeout=60)
            self.assertEqual(res1.returncode, 0, f'build.py classique échoué : {res1.stderr}')
            self.assertTrue(os.path.isfile(standalone))
            txt1 = read_text(standalone)
            self.assertNotIn('/*__DATA__*/', txt1)
            self.assertNotIn('/*__JS__*/', txt1)
            self.assertGreater(len(txt1), 100_000)

            # 2. Mode --firebase dans un dossier web temporaire
            web_tmp = os.path.join(td, 'web')
            dist_tmp = os.path.join(td, 'dist_idx.html')
            res2 = subprocess.run(
                [sys.executable, BUILD_PY, dist_tmp, '--firebase', '--web-dir', web_tmp],
                capture_output=True, text=True, timeout=60,
            )
            self.assertEqual(res2.returncode, 0, f'build.py --firebase échoué : {res2.stderr}')
            app_html = os.path.join(web_tmp, 'app.html')
            index_html = os.path.join(web_tmp, 'index.html')
            manifest = os.path.join(web_tmp, 'manifest.json')
            for p in (app_html, index_html, manifest):
                self.assertTrue(os.path.isfile(p), f'Fichier staging manquant : {p}')
            self.assertEqual(read_text(app_html), txt1)
            self.assertEqual(read_text(index_html), read_text(AUTH_GATE_HTML))
            self.assertEqual(json.loads(read_text(manifest)), json.loads(read_text(MANIFEST_JSON)))

    def test_zero_secret_ou_email_en_dur(self):
        cibles = [DEPLOYER_YML]
        for nom in sorted(os.listdir(INFRA_DIR)):
            chemin = os.path.join(INFRA_DIR, nom)
            if os.path.isfile(chemin) and nom != os.path.basename(__file__):
                cibles.append(chemin)

        re_api_key = re.compile(r'AIza[0-9A-Za-z_-]{35}')
        re_priv_key = re.compile(r'BEGIN [A-Z ]*PRIVATE KEY')
        re_email = re.compile(r'[A-Za-z0-9._%+-]+@(?:gmail|yahoo|hotmail|outlook|icloud|proton|live)\.[a-z]{2,}', re.IGNORECASE)

        for chemin in cibles:
            txt = read_text(chemin)
            self.assertIsNone(re_api_key.search(txt), f'Clé API Firebase trouvée dans {chemin}')
            self.assertIsNone(re_priv_key.search(txt), f'Clé privée trouvée dans {chemin}')
            self.assertIsNone(re_email.search(txt), f'Adresse e-mail personnelle trouvée dans {chemin}')

    def test_workflow_deployer_yml_valide_et_workflow_dispatch_seul(self):
        self.assertTrue(os.path.isfile(DEPLOYER_YML))
        txt = read_text(DEPLOYER_YML)

        # Parse YAML complet via PyYAML si présent (toujours installer ou vérifier les 2)
        try:
            import yaml  # type: ignore
        except ImportError:
            yaml = None

        if yaml is not None:
            doc = yaml.safe_load(txt)
            self.assertIsInstance(doc, dict)
            # En YAML 1.1, la clé `on` peut être lue comme booléen True
            on_cfg = doc.get('on', doc.get(True))
            self.assertIsInstance(on_cfg, dict, 'Bloc on: attendu')
            self.assertEqual(list(on_cfg.keys()), ['workflow_dispatch'], f'Déclencheurs non autorisés : {list(on_cfg.keys())}')
            self.assertIn('jobs', doc)
            self.assertIn('deployer', doc['jobs'])
        else:
            # Repli sans PyYAML : vérification stricte du bloc on:
            m = re.search(r'^on:\s*\n((?:[ \t]+.*\n)+)', txt, re.MULTILINE)
            self.assertIsNotNone(m, 'Bloc on: introuvable')
            bloc_on = m.group(1)
            self.assertIn('workflow_dispatch:', bloc_on)
            for interdit in ('push:', 'pull_request:', 'schedule:'):
                self.assertNotIn(interdit, bloc_on, f'Déclencheur interdit {interdit} dans deployer.yml')

        # Vérifie présence des étapes clés et nettoyage
        for attendu in (
            'FIREBASE_SERVICE_ACCOUNT',
            'AUTHORIZED_EMAIL',
            'FIREBASE_PROJECT_ID',
            'python3 app/build.py --firebase',
            'FATE_P',
            'infra/test_firebase_config.py',
            'infra/storage.rules',
            'web/firebase-config.js',
            'firebase-tools@13 deploy --only hosting,storage',
            'if: always()',
        ):
            self.assertIn(attendu, txt, f'{attendu} absent de deployer.yml')


if __name__ == '__main__':
    unittest.main(verbosity=2)
