# Mode d'emploi — Univers (PC, Accès live Web/Téléphone & Calculs de fond)

Ce guide rassemble, en français simple, tout ce que vous pouvez faire aujourd'hui avec **Univers** : explorer le ciel sur le PC, piloter la **vraie application PC en direct** depuis votre téléphone ou un navigateur sur `https://univers.hubperso.com`, jouer tranquillement grâce à la pause automatique GPU, et suivre les calculs de fond.

---

## 1. Utiliser l'application scientifique PC (`UniversPC.exe`)

- **Ouvrir l'application** : double-cliquez sur le raccourci **`Univers PC`** sur votre Bureau (ou lancez directement `c:\dev\univers\donnees\pc\UniversPC.exe`).
- **Interface affinée et discrète** :
  - **≥ 90 % de l'écran libre pour l'univers 3D** au repos : barre haute fine en pilules compactes, barre de temps flottante centrée en bas, panneau latéral fin (`300 px`) avec sections secondaires repliables.
  - **Fiche objet compacte** : affiche l'essentiel (nom, nature, distance, badge coloré daltonisme-safe **Okabe-Ito** *Mesuré / Calculé / Modèle*) avec bouton dépliable **Détails**.
  - **Mode cinéma (`H`)** : appuyez sur la touche **`H`** (ou le bouton dédié en haut) pour masquer toute l'interface et profiter de l'univers 3D en plein écran pur ; appuyez à nouveau sur **`H`** ou **`Échap`** pour la faire réapparaître.
  - **10 destinations phares en 1 clic** dans le menu **Aller à** : *Soleil, Terre, Ceinture de Kuiper, Pluton, Sagittarius A\*, M87\*, Gaia BH3, Andromède, Passé contraint `−13,2 Ga`, Laniakea*.
- **Se déplacer dans l'espace** :
  - **Molette** : zoomer / dézoomer en continu de l'échelle des atomes jusqu'aux grandes structures cosmiques.
  - **Clic gauche maintenu** : tourner autour de l'astre choisi.
  - **Clic sur un objet** : ouvrir sa fiche sourcée (mesures, incertitudes et publications).

### Quelques visites scientifiques à essayer tout de suite

| Ce que vous voulez voir | Comment y aller dans l'application |
| :--- | :--- |
| **Les 26 trous noirs dormants Gaia DR4** | Ouvrez la **Recherche** et tapez `Gaia BH1` à `Gaia BH26` (ex. `Gaia BH3`, `Gaia BH15`, `Gaia BH21`). |
| **Les trous noirs géants (ombre de Kerr)** | Cherchez **`M87*`** ou **`Sagittarius A*`** (ou cliquez dans *Aller à*) et zoomez jusqu'à l'ombre asymétrique relativiste et le disque Doppler. |
| **La ceinture de Kuiper et les petits corps** | Allez sur **`Pluton`**, **`Arrokoth`** ou **`Ceinture de Kuiper`**, puis basculez **Ceintures repères** (repère amplifié ↔ lumière réelle pure). |
| **Le passé cosmologique (−13,2 milliards d'années)** | Cliquez sur **Passé contraint (`−13,2 → −1 Ga`)** (repères rapides `−13,2 Ga`, `−6 Ga`, `−3 Ga`, `−1 Ga`) pour remonter aux proto-halos de la Voie lactée et d'Andromède *(modèle HESTIA/CLUES : un passé possible, pas une mesure)*. |
| **La cosmologie 2025–2026 (DESI DR2, SH0ES, ACT)** | Dans l'onglet **Cosmologie**, basculez d'un clic entre **Planck 2018**, **DESI DR2 (~3σ)**, **SH0ES (73,04)** et **ACT DR6 + Planck + DESI**, et observez comment évoluent l'âge, les courbes et la date de sortie d'horizon. |

---

## 2. Piloter la vraie appli PC depuis le Web et le téléphone (`https://univers.hubperso.com`)

**`https://univers.hubperso.com`** diffuse désormais en direct la **vraie application scientifique PC (`UniversPC.exe` exécutée sur votre RTX 5080)** via **Cloudflare Tunnel + Cloudflare Access (« Moi uniquement », 0 $/mois, zéro clic Firebase)** — exactement les mêmes catalogues, les mêmes calculs Vulkan/Kerr et la même physique que sur votre PC, sans aucune version allégée :

- **Connexion privée instantanée** : ouvrez **`https://univers.hubperso.com`** sur votre PC, tablette ou téléphone ; Cloudflare Access vous reconnaît en tant que seul compte autorisé.
- **Démarrage à la demande — 0 % GPU au repos** :
  - Quand personne n'a la page ouverte, `UniversPC.exe` est arrêté et le film 20 M continue de calculer tranquillement sur la RTX 5080.
  - Dès que vous ouvrez l'onglet, le pont local (`pipeline/web_bridge/serveur_univers.py`) pose proprement une pause `auto:web-live`, libère la RTX 5080 en quelques secondes, démarre `UniversPC.exe --flux-web` en fenêtre cachée (rien ne s'ouvre sur votre Bureau) et diffuse le flux temps réel.
  - Dès que vous fermez l'onglet, après **30 secondes** d'inactivité, `UniversPC.exe` s'arrête proprement, la pause `auto:web-live` est levée et le film 20 M reprend automatiquement.
- **Contrôles sur ordinateur et téléphone** :
  - **Ordinateur** : souris (clics, glisser, molette, `Ctrl+molette`), clavier complet (recherche, touche **`H`** Mode cinéma), redimensionnement automatique.
  - **Téléphone (tactile fluide)** : **1 doigt glisser** = orbiter, **tap** = cliquer/sélectionner, **2 doigts pincer** = zoom continu, et **pilule tactile discrète en coin** (repliable) donnant accès en 1 tap à : *Recherche clavier mobile*, *Aller à (10 destinations phares)*, *Ceintures repères*, *Passé contraint*, *Pause temps*, *Cinéma* et *Qualité (Auto / Haute / Éco)*.
- **Installer comme icône d'application (PWA)** :
  - **Android (Chrome)** : ouvrez `https://univers.hubperso.com` → menu `⋮` → **Installer l'application** (ou *Ajouter à l'écran d'accueil*).
  - **iPhone / iPad (Safari)** : ouvrez `https://univers.hubperso.com` → bouton **Partager** → **Sur l'écran d'accueil**.
- **Gérer le pont Web / tunnel local si besoin** :
  ```powershell
  pwsh -NoProfile -File c:\dev\univers\pipeline\web_bridge\lancer_tunnel_univers.ps1 -Statut
  ```
  *(Modes disponibles : `-Demarrer`, `-Arreter`, `-Statut`, `-InstallerTache` ; la tâche utilisateur `Univers-Web-Bridge` démarre silencieusement à l'ouverture de session.)*
- *Archive hors ligne locale* : la page autonome historique `c:\dev\univers\dist\index.html` reste ouvrable localement sans internet si besoin.

---

## 3. Jouer tranquillement : la pause automatique GPU

Le calcul de fond de la fusion galactique (film 20 M) utilise votre **RTX 5080** quand le PC est libre. **Vous n'avez rien à couper manuellement :**

- **Dès que vous lancez un jeu** (plein écran DirectX/Vulkan, jeu connu, logiciel 3D/vidéo lourd, `UniversPC.exe`, ou carte graphique > 83 °C) **ou que vous ouvrez `https://univers.hubperso.com`**, une pause automatique est posée (`auto:...` ou `auto:web-live` dans `C:\tmp\natif\pause_carte.txt`). Le calcul libère aussitôt la mémoire graphique.
- **Coordination gardien ↔ pont web** : le gardien (`gardien_univers.ps1`) ne retire jamais une pause `auto:web-live` tant que votre session web est active (sécurité anti-blocage uniquement si `serveur_univers.py` s'arrête brutalement pendant > 2 min).
- **Reprise automatique** : quand vous quittez un jeu, le gardien attend **2 minutes de calme continu** puis relance le film 20 M ; quand vous fermez l'onglet web, le pont web relance le film après **30 secondes**.
- **Forcer une pause manuelle en 1 clic** : double-cliquez sur le raccourci Bureau **`Pause-Reprise Univers`** (ou lancez `pwsh -NoProfile -File c:\dev\univers\pipeline\fusion\reprendre_vingt_fin.ps1 -Pause`).
  - **Règle d'or** : ni le gardien ni le pont web ne retirent **jamais** une pause manuelle posée par vous. Recliquez sur **`Pause-Reprise Univers`** (ou passez `-Reprendre`) pour relancer.
- **Sécurité anti-coupure** : avant chaque sauvegarde, une copie tournante atomique `reprise.prev.npz` est conservée — même une coupure de courant ne peut pas faire perdre l'avancement.

---

## 4. Suivre et basculer le film 20 M (Voie lactée – Andromède)

Le film haute résolution à 20 millions de particules avance automatiquement jusqu'à **`+10,00 Ga`** dans `C:\tmp\natif\vingt-fin`.

- **Voir où il en est** (sans perturber le calcul) :
  ```powershell
  python c:\dev\univers\pipeline\sante_univers.py
  ```
  ou ouvrez `c:\dev\univers\donnees\pc\avancement\groupe_local.txt`.
- **Une fois `+10,00 Ga` atteint**, basculez l'application PC sur le nouveau film en 1 commande (elle vérifie l'intégrité du film et sauvegarde l'ancien lien dans `film_dossier.txt.bak`) :
  ```powershell
  pwsh -NoProfile -File c:\dev\univers\pipeline\fusion\reprendre_vingt_fin.ps1 -Basculer
  ```

---

## 5. Calculs optionnels : Google Colab (20M / 50M) et Gaia DR4

- **Faire tourner un calcul 20M ou 50M sur Google Colab** (zéro coût hors exécution, reprise automatique sur Google Drive) :
  - Ouvrez [`pipeline/fusion/univers_colab_20m_50m.ipynb`](../pipeline/fusion/univers_colab_20m_50m.ipynb) dans Google Colab, choisissez `FACTEUR_F = 2` (20M) ou `5` (50M) et cliquez sur **Tout exécuter**.
- **Télécharger / mettre à jour les données Gaia DR4** (les 26 trous noirs confirmés `Gaia BH1–BH26` sont déjà intégrés ; le catalogue stellaire complet DR4 reste optionnel) :
  - Vérifiez l'espace libre (`C:` et `G:`) via `sante_univers.py`, puis lancez `pipeline/natif/gaia_dr4_cdn.py`.

---

## 6. Vérifier la santé globale en 1 commande

À tout moment, ouvrez un terminal et lancez :

```powershell
python c:\dev\univers\pipeline\sante_univers.py
```

En **moins de 3 secondes** (100 % lecture seule, sans toucher au calcul actif ni à la RTX 5080), l'outil contrôle les **6 étages** :
1. **Dépôt Git** (branche `appli-pc`, synchro GitHub, 69 branches locales conservées).
2. **Application PC** (`UniversPC.exe`, shaders compilés, 257 liens physiques NTFS, catalogues 2026 et 26 trous noirs DR4).
3. **Film 20 M** (intégrité ZIP de `reprise.npz`, dernière date atteinte, avancement, processus et gardien).
4. **Gaia DR4 & Stockage** (espace libre `C:` et `G:`, présence des données DR4).
5. **Web / Mobile & Accès à distance** (`pipeline/web_bridge/`, état en direct de `http://127.0.0.1:8765/health`, tunnel `cloudflared`, zéro secret/token dans Git).
6. **Sécurité GPU & Pause** (état libre / pause auto / `auto:web-live` / pause manuelle, température et VRAM de la RTX 5080).

*Options utiles* : `--json` (sortie structurée) et `--strict` (renvoie un code d'erreur dès le moindre `[ATTENTION]`).
