# Guide de déploiement Firebase Privé (en 5 minutes)

Ce guide permet à Marc de mettre en ligne l'application Web / Téléphone **Univers** sur un espace **strictement privé** (accessible uniquement avec son propre compte Google), en formule **Blaze** avec alerte de budget à **10 $/mois** (`CLAUDE.md`).

> **Aucune commande à taper sur le PC** : tout se fait par clics dans le navigateur (console Firebase, Google Cloud et GitHub Actions).  
> **Zéro coût engagé** tant que vous ne cliquez pas sur *Run workflow* dans GitHub Actions.

---

## Étape 1 — Créer le projet Firebase et l'alerte de budget 10 $/mois (2 min)

1. Ouvrez **[console.firebase.google.com](https://console.firebase.google.com)** et cliquez sur **Créer un projet** :
   - Nom du projet : par exemple `univers-prive` (notez l'**identifiant du projet**, ex. `univers-prive-12345`).
   - Désactivez **Google Analytics** (inutile) puis validez.
2. **Passer en formule Blaze** (nécessaire pour Cloud Storage) :
   - Cliquez sur la roue dentée (en haut à gauche) → **Utilisation et facturation** → **Détails et paramètres** → **Modifier la formule** → choisissez **Blaze (paiement à l'usage)** et associez votre carte.
   - *Rappel* : le quota gratuit quotidien couvre largement un usage personnel (quelques mégaoctets/jour), mais Blaze n'a pas de coupure automatique.
3. **Poser l'alerte de budget à 10 $/mois** :
   - Ouvrez **[console.cloud.google.com/billing](https://console.cloud.google.com/billing)** → **Budgets et alertes** → **Créer un budget**.
   - Sélectionnez uniquement votre projet Firebase.
   - Montant cible : **10 $** par mois, seuils d'alerte par e-mail à **50 %**, **90 %** et **100 %**.

---

## Étape 2 — Activer la connexion Google, Hosting et Storage privé (1 min)

1. **Authentication (accès privé par compte Google)** :
   - Menu gauche → **Créer** → **Authentication** → **Commencer**.
   - Onglet **Mode de connexion** → cliquez sur **Google** → **Activer** → choisissez votre adresse e-mail d'assistance → **Enregistrer**.
2. **Storage (données privées)** :
   - Menu gauche → **Créer** → **Storage** → **Commencer**.
   - Choisissez **Démarrer en mode production** et l'emplacement **`us-central1`** (zone incluse dans le quota gratuit).
3. **Hosting** :
   - Menu gauche → **Créer** → **Hosting** → **Commencer** (passez les étapes de ligne de commande : GitHub Actions le fait pour vous).
4. **Enregistrer une application Web (pour obtenir `apiKey` et `appId`)** :
   - Roue dentée → **Paramètres du projet** → onglet **Général** → section **Vos applications** → cliquez sur l'icône **`</>` (Web)**.
   - Surnom : `Univers Web` (ne cochez pas *Firebase Hosting*, cliquez sur **Enregistrer l'application**).
   - Notez les 3 valeurs affichées dans `firebaseConfig` :
     - `apiKey`
     - `appId`
     - `messagingSenderId` (et `storageBucket`, ex. `univers-prive-12345.firebasestorage.app`).

---

## Étape 3 — Copier les secrets dans GitHub (1 min)

1. Dans Firebase : roue dentée → **Paramètres du projet** → onglet **Comptes de service** → cliquez sur **Générer une nouvelle clé privée**.
   - Un fichier `.json` est téléchargé sur votre ordinateur. **Ne le mettez jamais dans le dépôt** et supprimez-le de votre dossier Téléchargements juste après l'étape suivante.
2. Dans votre dépôt GitHub (`univers`) : onglet **Settings** → **Secrets and variables** → **Actions** :

   **Onglet « Secrets » (Repository secrets) :**
   | Nom du secret | Valeur à coller |
   |---|---|
   | `FIREBASE_SERVICE_ACCOUNT` | Tout le texte du fichier `.json` téléchargé à l'étape 1 |
   | `AUTHORIZED_EMAIL` | Votre adresse e-mail Google personnelle (la seule autorisée) |

   **Onglet « Variables » (Repository variables) :**
   | Nom de la variable | Valeur à coller |
   |---|---|
   | `FIREBASE_PROJECT_ID` | L'identifiant de votre projet Firebase (ex. `univers-prive-12345`) |
   | `FIREBASE_API_KEY` | La valeur `apiKey` de `firebaseConfig` |
   | `FIREBASE_APP_ID` | La valeur `appId` de `firebaseConfig` |
   | `FIREBASE_MESSAGING_SENDER_ID` | La valeur `messagingSenderId` de `firebaseConfig` *(optionnel)* |
   | `FIREBASE_STORAGE_BUCKET` | La valeur `storageBucket` *(optionnel, défaut `<PROJECT_ID>.firebasestorage.app`)* |

3. Supprimez le fichier `.json` téléchargé de votre ordinateur.

---

## Étape 4 — Lancer le déploiement en 1 clic (1 min)

1. Dans votre dépôt GitHub, cliquez sur l'onglet **Actions**.
2. Dans la colonne de gauche, cliquez sur **Déployer Univers (Firebase Privé)**.
3. Cliquez sur le bouton **Run workflow** (branche `appli-pc`), puis confirmez **Run workflow**.
   - *Astuce* : vous pouvez cocher **Simulation (`dry_run`)** la première fois pour vérifier la construction, les 27 tests JS et les règles sans rien envoyer sur Firebase.
4. En ~1 minute, votre simulateur privé est en ligne à l'adresse :
   `https://<FIREBASE_PROJECT_ID>.web.app`

> **Si le déploiement renvoie `permission denied`** : dans **[console.cloud.google.com/iam-admin/iam](https://console.cloud.google.com/iam-admin/iam)**, modifiez le compte `firebase-adminsdk-…` et ajoutez les rôles *Administrateur Firebase Hosting*, *Administrateur de règles Firebase* et *Administrateur Storage*.

---

## Étape 5 — Installer l'icône « Univers » sur votre téléphone (PWA)

L'application embarque un manifeste PWA (`manifest.json`, thème sombre, mode plein écran `standalone`).

- **Sur iPhone / iPad (Safari)** :
  1. Ouvrez `https://<FIREBASE_PROJECT_ID>.web.app` dans Safari et connectez-vous avec votre compte Google.
  2. Touchez le bouton **Partager** (carré avec flèche vers le haut) → **Sur l'écran d'accueil** → **Ajouter**.
- **Sur Android (Chrome)** :
  1. Ouvrez `https://<FIREBASE_PROJECT_ID>.web.app` dans Chrome et connectez-vous avec votre compte Google.
  2. Touchez le menu **`⋮`** (en haut à droite) → **Installer l'application** (ou *Ajouter à l'écran d'accueil*).

---

## Sécurité et vérification locale

- **Triple verrou privé** :
  1. En-tête HTTP `X-Robots-Tag: noindex, nofollow` (invisible aux moteurs de recherche).
  2. Portail de connexion Google (`web/index.html`) qui vérifie le compte autorisé via son empreinte SHA-256 (votre adresse e-mail n'apparaît jamais en clair dans le code client).
  3. Règles serveur Firebase Storage v2 (`infra/storage.rules`) : lecture refusée à tout compte autre que `AUTHORIZED_EMAIL` (`email_verified == true`), écriture toujours interdite (`allow write: if false`).
- **Prévisualisation locale hors ligne** : `python app/build.py --firebase` prépare `web/` (`app.html`, `index.html`, `manifest.json`), contrôlé par `python -B infra/test_firebase_config.py`.
