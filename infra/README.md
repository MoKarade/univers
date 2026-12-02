# Infrastructure Firebase Privée — Univers

Stack d'hébergement privé sur **Firebase Hosting + Firebase Storage + Firebase Auth (Google)**, réservée au seul compte autorisé (`AUTHORIZED_EMAIL`) sous formule **Blaze** avec alerte de budget **10 $/mois** (`CLAUDE.md`).

> **Zéro secret dans le dépôt** : aucune clé privée, aucun jeton et aucune adresse e-mail personnelle ne figurent ici. Tout est injecté uniquement lors d'un déploiement manuel via GitHub Actions (`.github/workflows/deployer.yml`, déclencheur `workflow_dispatch` exclusif).

## Fichiers

| Fichier | Rôle |
|---|---|
| `infra/firebase.json` | Configuration Firebase Hosting (`public: "web"`, en-têtes `noindex`, `Referrer-Policy`, `nosniff`, `Cache-Control`) et Storage (`infra/storage.rules`). |
| `infra/storage.rules.tpl` | Modèle de règles Firebase Storage v2 : lecture réservée à `__AUTHORIZED_EMAIL__` (`email_verified == true`), écriture toujours interdite (`allow write: if false`). |
| `infra/cors.json` | Modèle CORS pour Firebase Storage (`__FIREBASE_PROJECT_ID__`, support `Range` pour les tuiles en flux). |
| `infra/web_auth_gate.html` | Portail de connexion Google (Firebase Auth SDK v10 modulaire), responsive mobile/desktop, vérification du compte + pont jeton Storage, chargement de `app.html`. |
| `infra/manifest.json` | Manifeste PWA (`display: standalone`, thème sombre) permettant d'installer l'icône Univers sur téléphone (iOS / Android). |
| `infra/test_firebase_config.py` | Suite de tests automatisés sans déploiement ni GPU (`python -B infra/test_firebase_config.py`). |

## Préparation locale (sans déploiement)

```bash
python app/build.py --firebase
```

Génère le dossier `web/` prêt à déployer :
- `web/app.html` : le simulateur compilé (`dist/index.html`) ;
- `web/index.html` : le portail privé (`infra/web_auth_gate.html`) ;
- `web/manifest.json` : le manifeste PWA (`infra/manifest.json`).

Guide pas à pas complet pour la mise en ligne en 5 minutes : [`docs/GUIDE_DEPLOIEMENT_FIREBASE.md`](../docs/GUIDE_DEPLOIEMENT_FIREBASE.md).
