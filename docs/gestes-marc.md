# Gestes de Marc

Uniquement des clics dans un navigateur. Aucune commande à taper sur le PC (`CLAUDE.md`).  
Pour la mise en ligne complète en 5 minutes (console Firebase, alerte budget 10 $, secrets GitHub, clic *Run workflow* et icône téléphone PWA), voir le guide détaillé : **[`docs/GUIDE_DEPLOIEMENT_FIREBASE.md`](GUIDE_DEPLOIEMENT_FIREBASE.md)**.

## Résumé des clics Firebase Privé (formule Blaze, alerte 10 $/mois)

1. **Créer le projet** sur `console.firebase.google.com` (sans Google Analytics) et passer en formule **Blaze**.
2. **Poser l'alerte de budget 10 $/mois** sur `console.cloud.google.com/billing` → *Budgets et alertes* (seuils 50 %, 90 %, 100 %).
3. **Activer** dans Firebase :
   - *Authentication* → fournisseur **Google** ;
   - *Storage* → mode production, région `us-central1` ;
   - *Hosting* → *Commencer* ;
   - *Paramètres du projet* → *Vos applications* → ajouter une app **Web (`</>`)** pour lire `apiKey`, `appId` et `messagingSenderId`.
4. **Renseigner GitHub** (*Settings → Secrets and variables → Actions*) :
   - Secrets : `FIREBASE_SERVICE_ACCOUNT` (contenu du fichier JSON généré dans *Comptes de service*, puis supprimer le JSON du PC) et `AUTHORIZED_EMAIL` (votre adresse Google).
   - Variables : `FIREBASE_PROJECT_ID`, `FIREBASE_API_KEY`, `FIREBASE_APP_ID` (et optionnellement `FIREBASE_MESSAGING_SENDER_ID`, `FIREBASE_STORAGE_BUCKET`).
5. **Déployer en 1 clic** : onglet **Actions** → **Déployer Univers (Firebase Privé)** → **Run workflow** (workflow manuel `.github/workflows/deployer.yml`, zéro coût avant ce clic).

Si un déploiement répond « permission denied » : sur `console.cloud.google.com` → *IAM*, ajouter au compte `firebase-adminsdk-…` les rôles *Administrateur Firebase Hosting*, *Administrateur de règles Firebase* et *Administrateur Storage* `[À vérifier : les droits par défaut suffisent peut-être]`.
