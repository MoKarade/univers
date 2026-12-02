# Guide de déploiement Firebase Privé & Domaine `univers.hubperso.com`

Ce guide récapitule l'hébergement privé de l'application Web / Téléphone **Univers** (accessible uniquement avec votre compte Google autorisé) sur **Firebase Hosting** et le domaine personnalisé **`https://univers.hubperso.com`**.

> **État actif (formule Spark — 0 $/mois)** : le projet Firebase **`univers-sim-perso`** est déjà créé, configuré et connecté au domaine personnalisé **`https://univers.hubperso.com`** (ainsi qu'à l'adresse de secours **`https://univers-sim-perso.web.app`**).

---

## Activation en 2 clics pour Marc (Google Sign-In + Domaine autorisé)

Pour déverrouiller la connexion Google mono-compte depuis PC et téléphone :

1. **Activer la connexion Google** :
   - Ouvrez **[console.firebase.google.com/project/univers-sim-perso/authentication/providers](https://console.firebase.google.com/project/univers-sim-perso/authentication/providers)**.
   - Cliquez sur **Commencer** (si demandé) → **Google** → **Activer** → choisissez votre adresse e-mail d'assistance → **Enregistrer**.
2. **Autoriser le domaine `univers.hubperso.com` dans Firebase Authentication** :
   - Ouvrez **[console.firebase.google.com/project/univers-sim-perso/authentication/settings](https://console.firebase.google.com/project/univers-sim-perso/authentication/settings)** → onglet **Domaines autorisés**.
   - Cliquez sur **Ajouter un domaine**, saisissez **`univers.hubperso.com`**, puis validez.
   - *(Les domaines `univers-sim-perso.web.app` et `univers-sim-perso.firebaseapp.com` y sont déjà présents par défaut.)*

---

## Domaine personnalisé `univers.hubperso.com` (Cloudflare + Firebase Hosting)

Le domaine personnalisé est enregistré sur Firebase Hosting (`projects/univers-sim-perso/sites/univers-sim-perso/customDomains/univers.hubperso.com`) et relié à la zone Cloudflare `hubperso.com` en mode **DNS uniquement** (`proxied: false`, nuage gris) afin que Firebase émette et renouvelle automatiquement le certificat TLS :

| Type | Nom DNS | Cible / Valeur | Proxy Cloudflare |
|---|---|---|---|
| `CNAME` | `univers.hubperso.com` | `univers-sim-perso.web.app` | Désactivé (`DNS only`) |
| `TXT` | `_acme-challenge.univers.hubperso.com` | Jeton ACME fourni par Firebase Hosting | — |

L'origine `https://univers.hubperso.com` est également autorisée dans [`infra/cors.json`](../infra/cors.json) aux côtés de `https://__FIREBASE_PROJECT_ID__.web.app` et `https://__FIREBASE_PROJECT_ID__.firebaseapp.com`.

---

## Installer l'icône « Univers » sur votre téléphone (PWA)

L'application embarque un manifeste PWA (`manifest.json`, thème sombre, mode plein écran `standalone`).

- **Sur iPhone / iPad (Safari)** :
  1. Ouvrez **`https://univers.hubperso.com`** dans Safari et connectez-vous avec votre compte Google.
  2. Touchez le bouton **Partager** (carré avec flèche vers le haut) → **Sur l'écran d'accueil** → **Ajouter**.
- **Sur Android (Chrome)** :
  1. Ouvrez **`https://univers.hubperso.com`** dans Chrome et connectez-vous avec votre compte Google.
  2. Touchez le menu **`⋮`** (en haut à droite) → **Installer l'application** (ou *Ajouter à l'écran d'accueil*).

---

## Optionnel — Activer Cloud Storage (Blaze, alerte 10 $/mois) et GitHub Actions

Si vous souhaitez aussi héberger de gros catalogues dans Firebase Storage et déclencher les déploiements en 1 clic depuis GitHub Actions :

### 1. Passer en formule Blaze + alerte de budget 10 $/mois
1. Dans **[console.firebase.google.com/project/univers-sim-perso/usage/details](https://console.firebase.google.com/project/univers-sim-perso/usage/details)**, passez en formule **Blaze (paiement à l'usage)**.
2. Ouvrez **[console.cloud.google.com/billing](https://console.cloud.google.com/billing)** → **Budgets et alertes** → **Créer un budget** sur `univers-sim-perso` avec montant cible **10 $/mois** (alertes à **50 %**, **90 %**, **100 %**).
3. Menu gauche Firebase → **Créer** → **Storage** → **Démarrer en mode production** (`us-central1`).

### 2. Renseigner les secrets et variables GitHub Actions
1. Dans Firebase : roue dentée → **Paramètres du projet** → onglet **Comptes de service** → **Générer une nouvelle clé privée** (puis supprimez le fichier `.json` local juste après l'avoir collé dans GitHub).
2. Dans votre dépôt GitHub (`univers`) → **Settings** → **Secrets and variables** → **Actions** :

   **Onglet « Secrets » (Repository secrets) :**
   | Nom du secret | Valeur à coller |
   |---|---|
   | `FIREBASE_SERVICE_ACCOUNT` | Tout le texte du fichier `.json` du compte de service |
   | `AUTHORIZED_EMAIL` | Votre adresse e-mail Google personnelle (la seule autorisée) |

   **Onglet « Variables » (Repository variables) :**
   | Nom de la variable | Valeur à coller |
   |---|---|
   | `FIREBASE_PROJECT_ID` | `univers-sim-perso` (ou votre identifiant de projet Firebase) |
   | `FIREBASE_API_KEY` | La valeur `apiKey` de `firebaseConfig` |
   | `FIREBASE_APP_ID` | La valeur `appId` de `firebaseConfig` |
   | `FIREBASE_MESSAGING_SENDER_ID` | La valeur `messagingSenderId` *(optionnel)* |
   | `FIREBASE_STORAGE_BUCKET` | La valeur `storageBucket` *(optionnel, défaut `<PROJECT_ID>.firebasestorage.app`)* |

### 3. Déployer en 1 clic
1. Onglet **Actions** → **Déployer Univers (Firebase Privé)** → **Run workflow** (branche `appli-pc`).
   - *Astuce* : vous pouvez cocher **Simulation (`dry_run`)** pour vérifier la construction, les tests JS et les règles sans rien envoyer sur Firebase.
2. En ~1 minute, les adresses **`https://univers.hubperso.com`** et **`https://univers-sim-perso.web.app`** sont mises à jour.

> **Si le déploiement renvoie `permission denied`** : dans **[console.cloud.google.com/iam-admin/iam](https://console.cloud.google.com/iam-admin/iam)**, modifiez le compte `firebase-adminsdk-…` et ajoutez les rôles *Administrateur Firebase Hosting*, *Administrateur de règles Firebase* et *Administrateur Storage*.

---

## Sécurité et vérification locale

- **Triple verrou privé** :
  1. En-tête HTTP `X-Robots-Tag: noindex, nofollow` (invisible aux moteurs de recherche).
  2. Portail de connexion Google minimaliste (`web/index.html`, issu de [`infra/web_auth_gate.html`](../infra/web_auth_gate.html)) qui vérifie `emailVerified` et l'empreinte SHA-256 `authorizedEmailSha256` (votre adresse e-mail n'apparaît jamais en clair dans le code client).
  3. Règles serveur Firebase Storage v2 (`infra/storage.rules`) : lecture refusée à tout compte autre que `AUTHORIZED_EMAIL` (`email_verified == true`), écriture toujours interdite (`allow write: if false`).
- **Prévisualisation locale hors ligne** : `python app/build.py --firebase` prépare `web/` (`app.html`, `index.html`, `manifest.json`), contrôlé par `python -B infra/test_firebase_config.py`.
