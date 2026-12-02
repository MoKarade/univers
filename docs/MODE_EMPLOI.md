# Mode d'emploi — Univers (PC, Téléphone & Calculs de fond)

Ce guide rassemble, en français simple, tout ce que vous pouvez faire aujourd'hui avec **Univers** : explorer le ciel sur le PC, ouvrir la version Web / téléphone, jouer tranquillement grâce à la pause automatique, et suivre les calculs de fond.

---

## 1. Lancer l'application PC (`UniversPC.exe`)

- **Ouvrir l'application** : double-cliquez sur le raccourci **`Univers PC`** sur votre Bureau (ou lancez directement `c:\dev\univers\donnees\pc\UniversPC.exe`).
- **Se déplacer dans l'espace** :
  - **Molette** : zoomer / dézoomer en continu de l'échelle des atomes jusqu'aux grandes structures cosmiques.
  - **Clic gauche maintenu** : tourner autour de l'astre choisi.
  - **Clic sur un objet** : ouvrir sa fiche détaillée (mesures, incertitudes et sources publiées).

### Quelques visites à essayer tout de suite

| Ce que vous voulez voir | Comment y aller dans l'application |
| :--- | :--- |
| **Les 26 trous noirs dormants Gaia DR4** | Ouvrez la **Recherche** et tapez `Gaia BH1` à `Gaia BH26` (ex. `Gaia BH3`, `Gaia BH15`, `Gaia BH21`). |
| **Les trous noirs géants (ombre de Kerr)** | Cherchez **`M87*`** ou **`Sagittarius A*`** et zoomez jusqu'à l'ombre asymétrique (calcul relativiste de Kerr). |
| **La ceinture de Kuiper et les petits corps** | Cherchez **`Pluton`** ou **`Arrokoth`**, puis dans **Affichage** activez/coupez **Ceintures repères** pour rendre la ceinture principale et la ceinture de Kuiper bien lisibles. |
| **Le passé cosmologique (−13,2 milliards d'années)** | Dans l'onglet **Univers**, cliquez sur **Passé contraint (−13,2 → −1 Ga)** (repères rapides `−13,2 Ga`, `−6 Ga`, `−3 Ga`, `−1 Ga`) pour remonter aux proto-halos de la Voie lactée et d'Andromède *(modèle HESTIA/CLUES : un passé possible, pas une mesure)*. |
| **La cosmologie 2025–2026 (DESI DR2, SH0ES, ACT)** | Dans l'onglet **Cosmologie**, basculez d'un clic entre **Planck 2018**, **DESI DR2 (~3σ)**, **SH0ES (73,04)** et **ACT DR6 + Planck + DESI**, et observez comment changent l'âge, les courbes et la date de sortie d'horizon des galaxies. |

---

## 2. Ouvrir la version Web et sur téléphone

Vous avez deux façons d'utiliser la version Web / téléphone :

1. **Hors ligne sur votre PC (immédiat, sans internet)** :
   - Double-cliquez sur `c:\dev\univers\dist\index.html` pour l'ouvrir dans votre navigateur.
2. **En ligne sur votre espace privé Firebase (PC et téléphone)** :
   - Ouvrez votre adresse privée **`https://univers.hubperso.com`** (ou l'adresse de secours `https://univers-sim-perso.web.app`, projet Spark gratuit `univers-sim-perso`) et connectez-vous avec **votre compte Google** (personne d'autre n'y a accès ; première connexion : activer le fournisseur *Google* en 1 clic dans la console Firebase Authentication et ajouter `univers.hubperso.com` dans *Domaines autorisés*).
   - **Interface épurée et Mode cinéma** : la vue 3D occupe **> 90 % de l'écran** (pilules fines en verre dépoli), la touche **`H`** (ou le bouton coin haut-droit) masque toute l'interface pour profiter du ciel en plein écran, et le menu **Aller à…** propose 10 destinations phares en 1 clic.
   - **L'ajouter comme application sur votre téléphone** :
     - **Android (Chrome)** : menu `⋮` en haut à droite → **Ajouter à l'écran d'accueil** (ou *Installer l'application*).
     - **iPhone (Safari)** : bouton **Partager** (carré avec flèche vers le haut) → **Sur l'écran d'accueil**.
   - L'interface mobile adapte automatiquement les boutons (`≥ 44 px`), évite les chevauchements et utilise des couleurs de statut lisibles pour tous (**palette Okabe-Ito**).
   - *Pour installer ou mettre à jour l'espace Firebase privé en 1 clic* : suivez [`docs/GUIDE_DEPLOIEMENT_FIREBASE.md`](GUIDE_DEPLOIEMENT_FIREBASE.md).

---

## 3. Jouer tranquillement : la pause automatique GPU

Le calcul de fond de la fusion galactique (film 20 M) utilise votre carte graphique **RTX 5080** quand le PC est au repos. **Vous n'avez rien à couper manuellement pour jouer :**

- **Dès que vous lancez un jeu** (plein écran DirectX/Vulkan, jeu connu, logiciel 3D/vidéo lourd, `UniversPC.exe`, ou carte graphique > 83 °C), le **gardien** pose automatiquement une pause (`auto:...` dans `C:\tmp\natif\pause_carte.txt`). Le calcul libère aussitôt la mémoire graphique.
- **Quand vous quittez votre jeu**, le gardien attend **2 minutes de calme continu**, puis relance automatiquement le calcul exactement là où il s'était arrêté.
- **Forcer une pause manuelle en 1 clic** : double-cliquez sur le raccourci Bureau **`Pause-Reprise Univers`** (ou lancez `pwsh -NoProfile -File c:\dev\univers\pipeline\fusion\reprendre_vingt_fin.ps1 -Pause`).
  - **Règle d'or** : le gardien ne retire **jamais** une pause manuelle posée par vous. Pour relancer après une pause manuelle, recliquez sur **`Pause-Reprise Univers`** (ou passez `-Reprendre`).
- **Sécurité anti-coupure** : avant chaque nouvelle sauvegarde, une copie tournante `reprise.prev.npz` est conservée de façon atomique — même une coupure de courant ne peut pas faire perdre la progression.

---

## 4. Suivre et basculer le film 20 M (Voie lactée – Andromède)

Le film haute résolution à 20 millions de particules avance automatiquement de `+6,08 Ga` jusqu'à **`+10,00 Ga`** dans `C:\tmp\natif\vingt-fin`.

- **Voir où il en est** (sans perturber le calcul) :
  ```powershell
  python c:\dev\univers\pipeline\sante_univers.py
  ```
  ou ouvrez le fichier `c:\dev\univers\donnees\pc\avancement\groupe_local.txt`.
- **Une fois `+10,00 Ga` atteint**, basculez l'application PC sur le nouveau film en 1 commande (elle vérifie l'intégrité du film et sauvegarde l'ancien lien dans `film_dossier.txt.bak`) :
  ```powershell
  pwsh -NoProfile -File c:\dev\univers\pipeline\fusion\reprendre_vingt_fin.ps1 -Basculer
  ```

---

## 5. Calculs optionnels : Google Colab (20M / 50M) et Gaia DR4

- **Faire tourner un calcul 20M ou 50M sur Google Colab** (zéro coût hors exécution, reprise automatique sur Google Drive) :
  - Ouvrez le notebook clé en main [`pipeline/fusion/univers_colab_20m_50m.ipynb`](../pipeline/fusion/univers_colab_20m_50m.ipynb) dans Google Colab, choisissez `FACTEUR_F = 2` (20M) ou `5` (50M) et cliquez sur **Tout exécuter**.
- **Télécharger / mettre à jour les données Gaia DR4** (les 26 trous noirs confirmés `Gaia BH1–BH26` sont déjà intégrés sur PC et Web ; le catalogue stellaire complet DR4 reste optionnel) :
  - Vérifiez l'espace libre (`C:` et `G:`) via `sante_univers.py`, puis lancez le script Gaia DR4 dédié si vous souhaitez enrichir le ciel complet.

---

## 6. Vérifier la santé globale en 1 commande

À tout moment, ouvrez un terminal et lancez :

```powershell
python c:\dev\univers\pipeline\sante_univers.py
```

En **moins de 3 secondes** (100 % lecture seule, sans toucher au calcul actif ni à la carte graphique), l'outil contrôle les **6 étages** :
1. **Dépôt Git** (branche `appli-pc`, synchro GitHub, 69 branches locales conservées).
2. **Application PC** (`UniversPC.exe`, shaders compilés, liens physiques NTFS, catalogues 2026 et 26 trous noirs DR4).
3. **Film 20 M** (intégrité ZIP de `reprise.npz`, dernière date atteinte, avancement, processus et gardien).
4. **Gaia DR4 & Stockage** (espace libre `C:` et `G:`, présence des données DR4).
5. **Web / Mobile & Firebase** (`dist/index.html`, fichiers Firebase privés, zéro secret en dur).
6. **Sécurité GPU & Pause** (état libre / pause auto / pause manuelle, température et VRAM de la RTX 5080).

*Options utiles* : `--json` (sortie structurée) et `--strict` (renvoie un code d'erreur dès le moindre `[ATTENTION]`).
