# Analyse Détaillée des 35 Dossiers du Projet « Univers » (Pré-Consolidation M1)

**Date de référence (inventaire disque live) :** `2026-11-30T16:11:10Z`  
**Source canonique :** `baseline_35_manifest.json` (`schema_version: "1.0"`, vérification parité disque `os.walk` + `os.lstat` sur les 35 dossiers de `c:\dev`)  
**Périmètre :** Strictement en lecture seule sur `c:\dev` (`35` dossiers listés) et `C:\tmp\` (`6` worktrees liés + `C:\tmp\univers-main` + `C:\tmp\natif/`).

---

## 1. Synthèse globale du projet Univers

### 1.1 Nature du projet
**Univers** (`MoKarade/univers.git`, dépôt privé piloté par Marc avec Claude Code) est une **simulation 3D scientifique et interactive de l'univers observable**, du Système solaire et des sondes spatiales jusqu'à l'horizon cosmologique (Gaia DR3, galaxies proches, Voie lactée, Andromède, Nuages de Magellan, structures Laniakea, vides cosmiques, fond diffus cosmologique), fondée sur une règle cardinale : **zéro donnée inventée** — toute grandeur affichée est explicitement étiquetée *mesurée*, *calculée* ou *inconnue*.

### 1.2 Historique et trajectoire technique (11 au 28 novembre 2026)
Le projet a connu trois phases nettes, dont les 35 dossiers de `c:\dev` constituent la trace archéologique complète :

1. **Genèse Web Three.js (`2026-11-11` – `2026-11-13`) :**
   - Import initial (`cfefefc`, 11 nov. 2026) d'une application navigateur autonome (`three.js r128` puis `0.149.0`) compilée par `python3 app/build.py` en un fichier unique `dist/index.html` (~16 Mo) et déployée sur Firebase Hosting/Storage privé (`infra/`).
   - Pipelines Python (`pipeline/sources/`, `pipeline/gravite/`, `pipeline/etoiles/`, `pipeline/quantique/`) alimentant `app/gen/*.js` à partir de catalogues astronomiques réels (JPL Horizons, Gaia, OpenNGC, Cosmicflows-4, MIST v1.2).
   - Témoins de cette époque : `univers-sources` (`89a7cc3`, 12 nov.), `univers` (`main` @ `8ae3cc8d`, 12 nov., PR #34 introduisant `appli-pc`), et les instantanés non-git `univers-fige` et `univers-gravite`.

2. **Bascule vers l'application PC native C++20 / Vulkan / ImGui (`2026-11-12` – `2026-11-28`) :**
   - Face aux limites du navigateur (simple précision GPU, millions d'étoiles, 60 ips sur RTX 5080), création de la branche `appli-pc` et de l'application native `natif/` (`UniversPC.exe` / `univers.exe`, 37 shaders GLSL→SPIR-V, `volk`, `imgui v1.91.9b`, `stb`, compilation portable via `C:\dev\outils-natif` `llvm-mingw` clang 23 / CMake 4.4.5 / Ninja / glslang).
   - Explosion de worktrees parallèles autour des deux clones principaux `c:\dev\univers` (8 worktrees dans `c:\dev` + 1 dans `C:\tmp\`) et `c:\dev\univers-natif` (17 worktrees dans `c:\dev` + 5 dans `C:\tmp\`), plus le clone `univers-etoiles` : sélection Gaia/M77/nébuleuses, fiches objets TSV (`univers-fiche`), cycle de vie stellaire (`univers-cycle`), lentilles gravitationnelles (`univers-etoiles`), structures cosmiques (`univers-structures`), lecture de film fluide (`univers-temps`), bac à sable cosmologique (`univers-bac-a-sable`), audits visuels (`univers-audit`, `univers-audit-doc`), accessibilité WCAG/Okabe-Ito (`univers-interface`), partage GPU RTX 5080 (`univers-perf`).
   - Installation runtime centralisée dans `C:\dev\Univers-PC` (**25,90 Go** / **24,12 GiB**, `280` fichiers dont `256` liens physiques NTFS vers `C:\tmp\natif\*`), accompagnée de dossiers de données externes (`univers-ondes-donnees`, `univers-mist-dl`, `univers-revue-captures`).

3. **Pipelines astrophysiques & cosmologiques haute résolution (`2026-11-13` – `2026-11-26`) :**
   - Simulation N-corps + gaz SPH (`pipeline/fusion/` avec CuPy/AGAMA, `gaz_cpu.py`, `gaz_galaxie.py`) de la rencontre du Groupe local (Voie lactée, Andromède, Triangle, LMC/SMC), validée par des « arbitres » externes (`univers-arbitres` : `REBOUND` IAS15+1PN, `GADGET-4`, `GIZMO` sous WSL2/MPI).
   - Conditions initiales cosmologiques contraintes à $z=99$ (`univers-contraint` / `depart-contraint`) produisant le tenseur de marée `maree_ciel_reel.csv`, calibration 3D des Nuages de Magellan (`univers-nuages`), passage au format film v3 à cadences multi-classes P/C/M/L (`univers-gaz-film3`, `univers-revue`, `univers-precision` PR #161).

### 1.3 Chiffres globaux vérifiés sur disque (`baseline_35_manifest.json`)
- **Total des 35 dossiers :** `21 067` fichiers, `33 137 802 711` octets (`30,86 GiB` / `33,14 GB`).
  - **Arbres de travail (`working_tree`, incl. 25 pointeurs `.git`) :** `19 795` fichiers, `32 600 610 035` octets.
  - **Fichiers hors-git (`non_git`, excl. `.git/` et pointeurs `.git`) :** `19 770` fichiers, `32 600 608 547` octets.
  - **Répertoires `.git/` (4 clones autonomes) :** `1 272` fichiers, `537 192 676` octets (`512,31 MiB`).
  - **Fichiers `> 50 MiB` (`52 428 800` B) :** `74` fichiers (`66` dans `Univers-PC`, `3` dans `univers-contraint`, `3` dans `univers-natif`, `1` pack `.git` dans `univers`, `1` archive dans `univers-mist-dl`).
  - **Liens physiques NTFS (`st_nlink > 1`) :** `257` fichiers (`256` dans `Univers-PC` totalisant `24 937 173 060` octets, et `1` dans `univers-espace` : `natif/etoiles_cycle.tsv`, `584` B, `st_nlink=4`).
  - **Doublons exacts SHA-256 inter-35 (`non_git`, `<= 50 MiB`) :** `1 189` groupes, `16 895` copies redondantes, **`4 867 475 970` octets (`4,53 GiB` / `4 641,99 MiB`)** récupérables par consolidation.
  - *(Note de parité disque vs `manifest_part1.json` + `manifest_part2.json` de `15:57Z` : `31` écarts bénins constatés lors du scan live à `16:11Z` : `15` nouveaux `.pyc` dans `__pycache__` de `univers`, `univers-interface`, `univers-natif`, `14` rafraîchissements de `mtime` sur `.git/**/index`, et `2` rafraîchissements de `mtime` sur `app/gen/data16.js` à empreinte SHA-256 strictement identique `b59d7c3e16c7`.)*

### 1.4 Évolution des règles et architecture cible
Les règles se sont structurées en trois strates (`c:\dev\CLAUDE.md` global, `CLAUDE.md` v1→v2 et `HANDOVER.md` v1→v2 dans les dépôts, et contrats techniques `docs/contrat-etoiles-visibles.md` + `natif/README.md` règle `--validation`).  
**Direction stratégique :** Unifier les 4 clones et les 25 worktrees dans un dépôt unique propre `c:\dev\univers` sur la base `origin/appli-pc` (`129446e`) enrichie des 6 branches/PR compatibles (`main`, `interface-accessible`, `carte-partagee`, `forme-nuages`, `depart-contraint`, `gaz-physique-film-3`, `film-3-precision`), conserver `etoiles-vie` et `galaxie-entiere` comme branches nommées, rapatrier les données lourdes hors-git dans `c:\dev\univers\donnees\` (gitignoré, avec déplacement atomique sur `C:\` de `Univers-PC` vers `donnees/pc/` pour préserver les 256 liens physiques NTFS), paramétrer les chemins codés en dur, et supprimer les 34 autres dossiers.

---

## 2. Catalogue complet des vérifications, tests, scripts et règles existantes

L'audit des 35 dossiers recense **8 couches de vérification** distinctes et **5 familles de règles/contrats** (aucun `package.json`, `pyproject.toml` ou `pytest.ini` : tout repose sur des scripts autonomes `node`, `python3`, `cmake`/`ctest`/`essai_*.exe` et `bash`).

### 2.1 Les 8 couches de vérification inventoriées
| Couche | Outil / Commande | Couverture & Dénombrement exact | Portée et rôle |
|---|---|---|---|
| **L1 — Build Web & Règle R7** | `python3 app/build.py && ! grep -rn FATE_P app/src` | `app/build.py` présent dans les **29** dossiers git (absent des 6 dossiers non-git) | Assemble `app/src/*.js` + `app/gen/*.js` dans `dist/index.html` et interdit la régression `FATE_P`. |
| **L2 — Tests unitaires JS** | `for f in app/test/*.test.js; do node "$f" \|\| exit 1; done` | **26** fichiers `*.test.js` (`bary`, `bbcol`, `cone`, `destin`, `dust`, `dyn`, `engulf`, `ephem`, `evenements`, `fusion_etoiles`, `fusion_rejeu`, `future`, `horizons`, `lens`, `long`, `lunes`, `more`, `nbody`, `noyau`, `oort`, `orbitales`, `orbits`, `petits`, `physics`, `proton`, `zcol`) + `_load.js` (`univers-interface`/`univers-perf`) + `orbits_measure.js` | Vérification physique et éphémérides côté JavaScript sans navigateur. |
| **L3 — Tests visuels Playwright** | `python3 app/test/shots.py desk '<spec>'` & `app/test/*.py` | **21** scripts `.py` (`avenir`, `cone_screen`, `dust_screen`, `fiches_galaxies`, `fin_zoom`, `groupe_local_bouge`, `horizons`, `lens_screen`, `lost`, `lot_s`, `lot_s_ngc`, `ref`, `ref2`, `shots`, `suivi_temps`, `terre_inconnue`, `ui_chevauchement`, `zoom_fluide`, `zoom_objet`, `zoom_point`, `zoom_releve`) | Captures WebGL logicielles et assertions DOM via `window.__U`. |
| **L4 — Workflows GitHub Actions** | `.github/workflows/*.yml` | **7** workflows (`controles.yml` en **4** versions, `fusion-calcul.yml`, `fusion-depart.yml`, `fusion-essai.yml`, `fusion-galaxie-seule.yml`, `populations-mist.yml`, `quantique.yml`) | `controles.yml` (dernière version `6 052` B) exécute 3 jobs : Web (`build.py` + 26 `.test.js` + R7), Linux natif (`-DCMAKE_COMPILE_WARNING_AS_ERROR=ON`, `glslang -V`, 6 essais sans données + 2 essais DE421 + `test_build_gw.py`), et cross-compilation Windows MinGW-w64. |
| **L5 — Essais C++20 `natif/src/`** | `cmake` + `ninja` + `clang++` (`C:\dev\outils-natif`) | **21** cibles `natif/src/essai_*.cpp` (`bac_a_sable`, `ciel`, `completude`, `continuite`, `cosmologie`, `cycle`, `eclipse`, `ephem`, `epicycles`, `fiches`, `gaia`, `interface`, `lentille` [uniquement `univers-etoiles`], `orbite`, `orientation`, `pose`, `selection`, `sondes`, `structures`, `temps_rapide`, `vulkan`) | Vérifications hors écran, Vulkan, UI, éphémérides, complétude et continuité visuelle. |
| **L6 — Essais physique `natif/physique/essais/`** | `cmake -S natif/physique ...` | **9** fichiers `.cpp` (`chaos_systeme_solaire`, `essai_champ_bfe`, `essai_film`, `essai_film_v3`, `essai_fusion`, `essai_galaxie`, `essai_lune`, `essai_robustesse`, `essai_systeme_solaire`) | Conservation d'énergie, film v2/v3, orbites galactiques, chaos du Système solaire. |
| **L7 — Scripts de contrôle natif** | `bash natif/controle.sh` / `mesure_cadence.sh` | `natif/controle.sh` (**6** variantes, dernière `4 062` B avec `CASSURES_MAX=29`, 19 essais `.exe`), `mesure_cadence.sh` (`1 205` B), `resume_cadence.py`, `balayage.py` | Suite complète locale PC contre `C:\dev\Univers-PC` et banc 60 ips. |
| **L8 — Tests Python pipeline & arbitres** | `python3 <test_*.py>` / WSL2 | **16** scripts `pipeline/**/test_*.py` (`champ/test_champ.py`, `contraint/test_cosmo_lineaire.py`, `fusion/test_{equilibre_depart,essai_forme,forme_nuages,gravite_gpu}.py`, `natif/test_{bras_mesures,etoiles,gaia,gaia_tuiles,gaia_unitaire,lumiere_hors_gaia,petit_nuage_profondeur,vie_etoiles}.py`, `sources/test_build_{cf4,gw}.py`), + `pipeline/arbitres/` (`44` fichiers : `rebound_systeme_solaire.py`, `GADGET-4`, `GIZMO`) + `pipeline/contraint/calcul/` (`31` fichiers) | Validation des catalogues, tuiles HiPS, modèles de galaxies, cosmologie linéaire et arbitres N-corps/hydrodynamiques. |

### 2.2 Règles et contrats en vigueur
- **`c:\dev\CLAUDE.md`** (`1 320` B, 19 lignes, 19 nov. 2026) : Marc pilote, Claude code ; tests d'abord puis PR ; jamais de fusion manuelle si contrôle rouge ; minutes GitHub comptées ; « script d'abord » ; zéro fenêtre au premier plan ; processus > 30 min détachés avec réveil ≤ 45 min ; français en 3 lignes avec `[Certain]/[Probable]/[À vérifier]`.
- **`CLAUDE.md` dépôt (`29` dossiers, `2` versions) :**
  - *v1 (`3 418` B, 27 dossiers)* : en-tête `three.js r128`, boucle Orchestrateur + 4 critiques (`critique-reel`, `critique-rendu`, `critique-usage`, `critique-preuves`), interdiction des `//` en milieu de ligne, `app/gen/` généré uniquement, règle de vérité (*mesuré / calculé / inconnu*), Firebase Blaze 10 $/mois.
  - *v2 (`4 021` B, 2 dossiers : `univers-interface`, `univers-perf`)* : mise à jour `three.js 0.149.0`, ajout de la règle **Appli PC (`natif/`, branche `appli-pc`)** (CI Linux + compilation croisée Windows d'abord, sessions PC uniquement avec accord de Marc), et exception `pipeline/data2_sans_cles_mortes.py`.
- **`HANDOVER.md` (`31` dossiers, `2` versions) :** *v1* (`22 136` B, 29 dossiers incl. `univers-fige` et `univers-gravite`) et *v2* (`22 218` B, 2 dossiers : `univers-interface`, `univers-perf`, reflétant les 26 tests JS au 26/11/2026).
- **`docs/contrat-etoiles-visibles.md` (`24` dossiers, `5 339` B) :** contrat binaire et sémantique des traceurs sans masse (`etoiles_visibles_<galaxie>.npz`, repère `phys::galaxie`, ordre des lignes préservé à `t=0`..`t_fin`, plafond `8,5 M` traceurs : 4 M VL, 3 M M31, 0,5 M M33/LMC/SMC).
- **`natif/README.md` (`28` dossiers, `7` versions ; dernière `13 518` B) :** suite à une faute mémoire GPU (`nvlddmkm` ID 13, 8 h de blocage le 26/11/2026), règle impérative **`--validation`** (`VK_LAYER_KHRONOS_validation`, code sortie 3 si erreur), **`--validation-gpu`** pour tout shader modifié, `UNIVERS_VALIDATION=1`, exécution seule sur la carte graphique, et `readBack` **avant** `release`.

---

## 3. Analyse détaillée des 35 dossiers (5 axes)

Les métriques exactes ci-dessous proviennent directement de `baseline_35_manifest.json` (`total` = tous fichiers, `ng` = hors `.git/` et pointeur `.git`, `gt50` = fichiers `> 50 MiB`, `hl` = liens physiques NTFS `st_nlink > 1`).

### 3.1 `Univers-PC`
- **Métriques :** `non_git` | `280` fichiers (`25 900 283 024` B = `24,12 GiB`) | `66` fichiers `> 50 MiB` | `256` hardlinks (`24 937 173 060` B).
- **Projet :** Dossier d'installation runtime et dépôt maître des données binaires de l'application PC native (`UniversPC.exe` et `univers.exe`, C++20/Vulkan).
- **Travail effectué :** Peuplé par `natif/installer.ps1` et les pipelines (`12–29 nov.`). Contient les exécutables compilés le `2026-11-20T22:40:56Z` (`4 174 848` B chacun), `gaia.bin` (`2,25 GiB`), `gaia_b.bin` (`2,15 GiB`), `galaxies.bin`, `clones_groupe_local.bin`, 23 cartes tout-ciel `ciel_*.bin`, 18 noyaux SPICE `.bsp`, `fusion-toutes/`, `fiches/` (8 TSV dont `petits_corps.tsv`), `fusion/`, `fusion-3m/`, `textures/`, `tuiles/` (33 `.idx`), `spv/` (38 shaders SPIR-V), et `avancement/` (10 `.txt`, dernier `groupe_local.txt` le `29 nov.`).
- **Règles mises en place :** Aucun `CLAUDE.md` local, mais cible canonique (`C:\dev\Univers-PC`) de `installer.ps1`, `controle.sh`, `mesure_cadence.sh`, `fiches_*.py` et `avancement.py`. `256/280` fichiers partagent leur stockage NTFS avec `C:\tmp\natif\*`.
- **Structure :** Racine plate (`104` fichiers) + 8 sous-dossiers (`avancement/`, `fiches/`, `fusion/`, `fusion-3m/`, `fusion-toutes/`, `spv/`, `textures/`, `tuiles/`) + pointeurs `film_dossier.txt` et `tuiles_dossier.txt`.
- **Direction :** Déplacer **atomiquement sur le même volume `C:\`** vers `c:\dev\univers\donnees\pc\` (gitignoré) afin de préserver les `256` hardlinks sans consommer `23,22 GiB` supplémentaires, et paramétrer les scripts via `UNIVERS_PC_DIR`.

### 3.2 `univers`
- **Métriques :** `git_clone` | `main` @ `8ae3cc8d` (82 commits, propre) | `725` fichiers total (`295 628 791` B) | `ng`: `288` (`58 632 189` B) | `.git`: `437` (`236 996 602` B) | `1` fichier `> 50 MiB` (pack `.git` `228 Mo`).
- **Projet :** Dépôt Git racine historique (`MoKarade/univers.git`), capturé à la transition entre la simulation Web Three.js et l'arrivée de `appli-pc` (PR #34, 12 nov.).
- **Travail effectué :** Contient `dist/index.html`, l'application Web (`app/src/`, `app/gen/`, `app/test/`), les premiers pipelines (`pipeline/`) et le prototype initial `natif/`. Sert de dépôt parent à 8 worktrees dans `c:\dev` et 1 dans `C:\tmp\` (`wt-validation`). Retard de 3 commits sur `origin/main` (`b551bf1`) et > 450 commits sur `origin/appli-pc` (`129446e`).
- **Règles mises en place :** `CLAUDE.md` v1 (`3 418` B), `HANDOVER.md` v1 (`22 136` B), `README.md` (`153` B), `docs/plan-reel.md`, `docs/mission-lot1.md`, `docs/gestes-marc.md`, `.github/workflows/controles.yml` (v1 Web).
- **Structure :** `.git/`, `.github/`, `app/`, `dist/`, `docs/`, `infra/`, `natif/`, `pipeline/`, racine (`CLAUDE.md`, `HANDOVER.md`, `README.md`).
- **Direction :** **Cible unique de consolidation** (`c:\dev\univers`). Doit aspirer les objets Git de `univers-natif`, intégrer `origin/appli-pc` + les branches actives, puis héberger les données relocalisées dans `donnees/` (gitignoré).

### 3.3 `univers-arbitres`
- **Métriques :** `git_worktree` (`univers-natif`) | `arbitrage-barre` @ `33d93858` (410 commits, propre) | `601` fichiers total (`163 113 607` B) | `ng`: `600` (`163 113 546` B) | `0` `> 50 MiB` | `0` hl.
- **Projet :** Banc de validation physique par des codes « arbitres » externes (`REBOUND` IAS15+1PN, `GADGET-4` et `GIZMO` sous WSL2/MPI) pour le Système solaire et la barre galactique de M31/Voie lactée.
- **Travail effectué :** `0` commit d'avance sur `origin/appli-pc` (déjà fusionné). Contient `pipeline/arbitres/` (`rebound_systeme_solaire.py`, `wsl/{gadget4_g2,gizmo_isodisk}.sh`, `barre/*.sh`, `lancer_detache.ps1`) validant Mercure à ~150 km sur 177 ans face à JPL Horizons.
- **Règles mises en place :** `CLAUDE.md` v1, `HANDOVER.md` v1, `pipeline/arbitres/INSTALLATION.md` (règles WSL2, venv MSIX, interdiction de toucher au GPU). Référencé en dur par 10+ scripts (`/mnt/c/dev/univers-arbitres/...`) et `c:\dev\.claude\settings.local.json`.
- **Structure :** `.git` (pointeur), `.github/`, `app/`, `captures/`, `docs/`, `infra/`, `natif/`, `pipeline/` (`arbitres/`).
- **Direction :** Déjà fusionné dans `129446e`. Supprimer le worktree après avoir refactorisé les chemins `/mnt/c/dev/univers-arbitres` en chemins relatifs dans `c:\dev\univers`.

### 3.4 `univers-audit`
- **Métriques :** `git_worktree` (`univers-natif`) | `naines-rouges` @ `9dde03df` (544 commits, propre) | `864` fichiers total (`177 472 123` B) | `ng`: `863` (`177 472 065` B) | `0` `> 50 MiB` | `0` hl.
- **Projet :** Audit visuel/numérique complet de l'appli PC (`docs/plan-corrections.md`) et correction des rayons des naines rouges (Pecaut & Mamajek).
- **Travail effectué :** `0` commit d'avance sur `origin/appli-pc` (PR #119 et #149 fusionnées). Contient 25 bogues visuels documentés, 48+ captures d'audit (`docs/captures-audit-2011/`), `rayon_etoile.h`. Partage 860 empreintes identiques avec `univers-audit-doc`.
- **Règles mises en place :** `CLAUDE.md` v1, `HANDOVER.md` v1, protocole `--fenetre-test 20 --capture`, `natif/controle.sh` (`CASSURES_MAX=29`), `controles.yml` (avec `essai_film_v3`).
- **Structure :** `.git`, `.github/`, `app/`, `captures/`, `docs/` (`139` fichiers), `infra/`, `natif/`, `pipeline/`, `essai.ppm` suivi.
- **Direction :** Intégralement fusionné dans `129446e`. Worktree à supprimer proprement.

### 3.5 `univers-audit-doc`
- **Métriques :** `git_worktree` (`univers-natif`) | `audit-bugs-visibles` @ `7d41cfb0` (542 commits, propre) | `864` fichiers total (`177 469 480` B) | `ng`: `863` (`177 469 418` B) | `0` `> 50 MiB` | `0` hl.
- **Projet :** Worktree dédié au recensement documentaire des bogues visibles sans modification de code.
- **Travail effectué :** `0` commit d'avance sur `origin/appli-pc` (PR #119 fusionnée). `0` fichier non-git unique : `860/864` fichiers identiques à `univers-audit` (seuls `.git`, `essai_interface.cpp` et `rayon_etoile.h` diffèrent).
- **Règles mises en place :** Identiques à `univers-audit` (`CLAUDE.md` v1, `HANDOVER.md` v1, `controle.sh`, `controles.yml`).
- **Structure :** Identique à `univers-audit`.
- **Direction :** Redondant et fusionné. Suppression directe du worktree.

### 3.6 `univers-bac-a-sable`
- **Métriques :** `git_worktree` (`univers`) | `bac-a-sable-2` @ `5623e873` (412 commits, dirty=1 `?? essai.ppm`) | `569` fichiers total (`162 961 051` B) | `ng`: `568` (`162 960 993` B) | `0` `> 50 MiB` | `0` hl.
- **Projet :** Mode « Bac à sable » interactif de l'appli PC : panneau à 3 onglets, frise logarithmique de l'histoire cosmique, paramètres cosmologiques réglables et rejeu en direct de la rencontre du Groupe local.
- **Travail effectué :** `0` commit d'avance sur `origin/appli-pc` (déjà fusionné). `0` fichier unique hormis le fichier temporaire non suivi `essai.ppm`.
- **Règles mises en place :** `CLAUDE.md` v1, `HANDOVER.md` v1, `natif/controle.sh`, `controles.yml`.
- **Structure :** `.git`, `.github/`, `app/`, `captures/`, `docs/`, `infra/`, `natif/`, `pipeline/`, `essai.ppm`.
- **Direction :** Déjà fusionné. Écarter le rendu temporaire `essai.ppm` et supprimer le worktree.

### 3.7 `univers-contraint`
- **Métriques :** `git_worktree` (`univers-natif`) | `depart-contraint` @ `388763e1` (453 commits, propre) | `670` fichiers total (`772 731 315` B) | `ng`: `669` (`772 731 253` B) | `3` `> 50 MiB` | `0` hl.
- **Projet :** Conditions initiales cosmologiques contraintes à $z=99$ (type HESTIA/CLUES) dans l'environnement réel Cosmicflows-4 / 2MRS / Virgo, produisant les tables de marée `tables_raccord/ciel_reel/maree_ciel_reel.csv`.
- **Travail effectué :** **NON FUSIONNÉ : `+36` commits d'avance sur `origin/appli-pc`** (63 fichiers ajoutés, `+3 812/-0` lignes). Contient aussi `581,93 MiB` (`30` fichiers) de résultats gitignorés dans `pipeline/contraint/resultats/` (dont `3` fichiers `> 50 MiB` : `cartesian_grid_velocity_zCMB.npy`, `rc_1.npz`, `rcj_1.npz`).
- **Règles mises en place :** `CLAUDE.md` v1, `docs/depart-contraint.md`, `pipeline/contraint/.gitignore`, `test_cosmo_lineaire.py` (7 tests contre Planck 2018). Référencé en dur par `univers-gaz-film3/docs/chaine-resolution.md`.
- **Structure :** `.git`, `.github/`, `app/`, `captures/`, `docs/` (`56`), `infra/`, `natif/`, `pipeline/` (`contraint/` incl. `calcul/` et `resultats/`).
- **Direction :** **À fusionner** dans la branche active (`0` conflit git contre `129446e`), déplacer `pipeline/contraint/resultats/` vers `donnees/contraint/` (gitignoré) et mettre à jour `docs/chaine-resolution.md`.

### 3.8 `univers-cycle`
- **Métriques :** `git_worktree` (`univers-natif`) | `cycle-etoiles` @ `9d1cc013` (495 commits, propre) | `701` fichiers total (`172 274 086` B) | `ng`: `700` (`172 274 028` B) | `0` `> 50 MiB` | `0` hl.
- **Projet :** Simulation et rendu du cycle de vie stellaire (nuage, séquence principale, géante rouge, nébuleuse planétaire, naine blanche, supernova, étoile à neutrons, trou noir) avec conservation de masse.
- **Travail effectué :** `0` commit d'avance sur `origin/appli-pc` (déjà fusionné). Contient `cycle_appli.h`, `cycle_etoile.h`, `cycle_matiere.h`, `essai_cycle.cpp`, `docs/cycle-vie-etoiles.md`.
- **Règles mises en place :** `CLAUDE.md` v1, `HANDOVER.md` v1, `docs/cycle-vie-etoiles.md`, `natif/controle.sh`, `controles.yml`.
- **Structure :** `.git`, `.github/`, `app/`, `captures/`, `docs/`, `infra/`, `natif/`, `pipeline/`.
- **Direction :** Déjà fusionné dans `129446e`. Worktree à supprimer.

### 3.9 `univers-espace`
- **Métriques :** `git_worktree` (`univers-natif`) | `espace-peuple` @ `466f0b1d` (519 commits, propre) | `713` fichiers total (`172 971 925` B) | `ng`: `712` (`172 971 866` B) | `0` `> 50 MiB` | `1` hl (`natif/etoiles_cycle.tsv`, `584` B, `st_nlink=4`).
- **Projet :** Peuplement de l'espace profond (sélection Gaia/nébuleuses/M77, pause longue sur galaxies) et instrumentation de cadence à 60 ips (`src/chrono.h`, `mesure_cadence.sh`).
- **Travail effectué :** `0` commit d'avance sur `origin/appli-pc` (déjà fusionné).
- **Règles mises en place :** `CLAUDE.md` v1, `docs/cadence.md` (protocole 1600×900 caché, GPU au repos), `natif/controle.sh`, `controles.yml`.
- **Structure :** `.git`, `.github/`, `app/`, `captures/`, `docs/`, `infra/`, `natif/`, `pipeline/`.
- **Direction :** Déjà fusionné dans `129446e`. Supprimer le worktree (le lien physique sur `etoiles_cycle.tsv` n'affecte pas les autres copies sur disque).

### 3.10 `univers-etoiles`
- **Métriques :** `git_clone` autonome | `etoiles-vie` @ `c877e36c` (294 commits, propre) | `552` fichiers total (`158 403 629` B) | `ng`: `477` (`158 072 163` B) | `.git`: `75` (`331 466` B) | `0` `> 50 MiB` | `0` hl.
- **Projet :** Prototype natif précoce combinant vieillissement des étoiles Gaia (MIST v1.2 + naines blanches de Montréal : `vie_etoiles.h`, `vie_ecrire.comp`) et déviation gravitationnelle de la lumière / trous noirs de Schwarzschild (`deviation.h`, `lentille.h`, `lentille.frag`, `essai_lentille.cpp`).
- **Travail effectué :** **NON FUSIONNÉ : `+2` commits d'avance sur le tronc (`f1125b6`, `c877e36c`)**, `23` fichiers touchés (`+2 248/-14` lignes), dont `15` fichiers absents de `129446e` (le rendu de lentille gravitationnelle n'ayant jamais été porté, tandis que la vie des étoiles a été réécrite autrement via `cycle-etoiles`).
- **Règles mises en place :** `CLAUDE.md` v1, `HANDOVER.md` v1, `docs/passation-vie-lentille.md` (cite `C:\dev\univers-etoiles`), `pipeline/natif/test_vie_etoiles.py`.
- **Structure :** `.git/` autonome, `.github/`, `app/`, `captures/`, `docs/`, `infra/`, `natif/`, `pipeline/`.
- **Direction :** `git merge-tree` révèle `16` sections de conflit contre `129446e`. **Préserver comme branche nommée `etoiles-vie`** dans `c:\dev\univers` (sans fusion directe dans `appli-pc`), puis supprimer ce clone redondant.

### 3.11 `univers-expo`
- **Métriques :** `git_worktree` (`univers-natif`) | `exposition-stable` @ `60e67c9b` (527 commits, propre) | `723` fichiers total (`173 963 495` B) | `ng`: `722` (`173 963 438` B) | `0` `> 50 MiB` | `0` hl.
- **Projet :** Stabilisation de l'exposition lumineuse et optimisation 60 ips (`exposition-stable`, PR #142/#143).
- **Travail effectué :** `0` commit d'avance sur `origin/appli-pc` (les 6 commits par rapport à `origin/exposition-stable` sont déjà dans `129446e`).
- **Règles mises en place :** `CLAUDE.md` v1, `HANDOVER.md` v1, `docs/cadence.md`, `natif/controle.sh`, `controles.yml`.
- **Structure :** `.git`, `.github/`, `app/`, `captures/`, `docs/`, `infra/`, `natif/`, `pipeline/`.
- **Direction :** Déjà fusionné dans `129446e`. Worktree à supprimer.

### 3.12 `univers-fiche`
- **Métriques :** `git_worktree` (`univers-natif`) | `fiche-complete` @ `ccbab08f` (470 commits, propre) | `684` fichiers total (`170 692 879` B) | `ng`: `683` (`170 692 821` B) | `0` `> 50 MiB` | `0` hl.
- **Projet :** Fiches complètes d'objets depuis `Univers-PC/fiches/*.tsv` et nébuleuses planétaires/nuages moléculaires 3D (`docs/nebuleuses.md`, PR #130).
- **Travail effectué :** `0` commit d'avance sur `origin/appli-pc` (déjà fusionné).
- **Règles mises en place :** `CLAUDE.md` v1, `HANDOVER.md` v1, `docs/nebuleuses.md`, `natif/controle.sh`, `controles.yml`.
- **Structure :** `.git`, `.github/`, `app/`, `captures/`, `docs/`, `infra/`, `natif/`, `pipeline/`.
- **Direction :** Déjà fusionné dans `129446e`. Worktree à supprimer.

### 3.13 `univers-fige`
- **Métriques :** `non_git` | `109` fichiers total (`22 798 678` B) | `0` fichier unique | `0` `> 50 MiB` | `0` hl.
- **Projet :** Instantané sans `.git` de l'ère Web Three.js (12–13 nov. 2026), antérieur à l'appli native.
- **Travail effectué :** `0` fichier unique : 100 % de ses `109` fichiers ont une empreinte SHA-256 identique dans `univers-gravite` ou dans les dépôts git.
- **Règles mises en place :** `HANDOVER.md` v1, `docs/plan-reel.md`, `docs/plan-gravite.md`, `docs/audit-precision.md` (sans `CLAUDE.md` ni `.github/`).
- **Structure :** `pipeline/` (`90`), `docs/` (`12`), `infra/` (`5`), racine (`2`), `dist/` (vide).
- **Direction :** Instantané 100 % redondant sans historique Git. Suppression sûre après vérification de parité.

### 3.14 `univers-gaia-eclat`
- **Métriques :** `git_worktree` (`univers`) | `gaia-eclat` @ `2b51cbe9` (394 commits, propre) | `552` fichiers total (`161 865 367` B) | `ng`: `551` (`161 865 310` B) | `0` `> 50 MiB` | `0` hl.
- **Projet :** Correction de la surbrillance Gaia face aux étoiles modèles (PR #106/#108 : suppression du double comptage de lumière et calibrage des taches).
- **Travail effectué :** `0` commit d'avance sur `origin/appli-pc` (déjà fusionné).
- **Règles mises en place :** `CLAUDE.md` v1, `HANDOVER.md` v1, `natif/controle.sh`, `controles.yml`.
- **Structure :** `.git`, `.github/`, `app/`, `captures/`, `docs/`, `infra/`, `natif/`, `pipeline/`.
- **Direction :** Déjà fusionné dans `129446e`. Worktree à supprimer.

### 3.15 `univers-galaxie`
- **Métriques :** `git_worktree` (`univers-natif`) | `galaxie-entiere` @ `9c7e401b` (296 commits, dirty=5 de pur `stat`/mode) | `465` fichiers total (`157 974 512` B) | `ng`: `464` (`157 974 452` B) | `0` `> 50 MiB` | `0` hl.
- **Projet :** Simulation complète de la Voie lactée et du Groupe local (rembobinage vers le passé `depart_passe.py`, masse liée par image `masse_liee.py`, énergie noire galactique).
- **Travail effectué :** **NON FUSIONNÉ : `+4` commits par rapport au tronc (`e20b55ae`)**, dont 2 déjà repris par cherry-pick dans `129446e` (`fc6b96a`, `d16748d`), tandis que `depart_passe.py` et `masse_liee.py` (`e4d9f75`, `9c7e401`) restent absents de `129446e`. Les 5 fichiers signalés `M` par `git status` ont un `git diff -w` vide.
- **Règles mises en place :** `CLAUDE.md` v1, `HANDOVER.md` v1, `controles.yml` (Web).
- **Structure :** `.git`, `.github/`, `app/`, `captures/`, `docs/`, `infra/`, `natif/`, `pipeline/`.
- **Direction :** `11` sections de conflit contre `129446e`. **Préserver comme branche nommée `galaxie-entiere`** dans `c:\dev\univers` sans fusion forcée, puis supprimer le worktree.

### 3.16 `univers-gaz`
- **Métriques :** `git_worktree` (`univers`) | `physique-gaz` @ `9b5f05be` (538 commits, propre) | `830` fichiers total (`174 442 131` B) | `ng`: `829` (`174 442 081` B) | `0` `> 50 MiB` | `0` hl.
- **Projet :** Physique du gaz SPH dans la rencontre du Groupe local (refroidissement radiatif exact, rétroaction supernovae différée, bilan d'énergie Monaghan, essai Sedov-Taylor, jumeau CPU `gaz_cpu.py`).
- **Travail effectué :** Bien qu'en apparence à +3 commits du `origin/appli-pc` périmé de `univers`, vérifié strictement équivalent (`git diff ff4cab4 9b5f05be` = 0 octet) au squash-merge PR #149 (`ff4cab4`) déjà présent dans `origin/appli-pc` (`129446e`).
- **Règles mises en place :** `CLAUDE.md` v1, `HANDOVER.md` v1, `natif/controle.sh`, `controles.yml` (dernière génération).
- **Structure :** `.git`, `.github/`, `app/`, `captures/`, `docs/`, `infra/`, `natif/`, `pipeline/`.
- **Direction :** Déjà fusionné via PR #149. Worktree à supprimer sans perte.

### 3.17 `univers-gaz-film3`
- **Métriques :** `git_worktree` (`univers`) | `gaz-physique-film-3` @ `5cc4576e` (428 commits, propre) | `555` fichiers total (`161 051 505` B) | `ng`: `554` (`161 051 449` B) | `0` `> 50 MiB` | `0` hl.
- **Projet :** Pipeline de simulation film v3 multi-résolutions (9,8 M / 19,6 M / 49 M particules, classes P/C/M/L, traceurs Gaia/naines, marée externe `--maree`, physique du gaz `GazThermique` câblée pour GPU/Colab).
- **Travail effectué :** **NON FUSIONNÉ : `+55` commits d'avance** sur la base `5e649b7f` (32 fichiers modifiés, `+3 325/-79` lignes), incluant `docs/chaine-resolution.md`, `docs/format-film-v3.md`, `docs/physique-du-gaz.md` et `pipeline/fusion/*`.
- **Règles mises en place :** `CLAUDE.md` v1, `HANDOVER.md` v1, `docs/chaine-resolution.md` (référence en dur `C:/dev/univers-contraint/...`), `docs/format-film-v3.md`, `natif/controle.sh`, `controles.yml`.
- **Structure :** `.git`, `.github/`, `app/`, `captures/`, `docs/`, `infra/`, `natif/`, `pipeline/`.
- **Direction :** **À fusionner** dans la branche active (`0` conflit contre `129446e` ; seulement `3` hunks de conflit mineurs dans `pipeline/fusion/gaz_galaxie.py` lors de la combinaison avec `dae4d3c` de `univers-precision`). Mettre à jour `chaine-resolution.md`.

### 3.18 `univers-gravite`
- **Métriques :** `non_git` | `111` fichiers total (`22 857 661` B) | `4` fichiers distincts en CRLF | `0` `> 50 MiB` | `0` hl.
- **Projet :** Instantané sans `.git` de l'ère Web Three.js (12–13 nov. 2026) axé sur le passage à la gravité mutuelle N-corps (`docs/plan-gravite.md`) et les éphémérides lunaires (`pipeline/gravite/`).
- **Travail effectué :** Ses `4` fichiers non partagés avec `univers-fige` (`pipeline/gravite/build_long.js`, `fetch_horizons.py`, `long.js` et `pipeline/raw/flame_hip.csv`) ont été vérifiés **100 % identiques octet pour octet après normalisation `\r\n`→`\n`** aux blobs déjà présents dans `univers` (`8ae3cc8d`) et `origin/appli-pc` (`129446e`).
- **Règles mises en place :** `HANDOVER.md` v1, `docs/plan-gravite.md`, `docs/plan-reel.md`, `docs/audit-precision.md`.
- **Structure :** `pipeline/` (`92`), `docs/` (`12`), `infra/` (`5`), racine (`2`), `dist/` (vide).
- **Direction :** Redondant à 100 % (simple variation CRLF). Suppression sûre après contrôle de parité.

### 3.19 `univers-hors-galaxies`
- **Métriques :** `git_worktree` (`univers`) | `etoiles-hors-galaxies` @ `a4b626c9` (392 commits, propre) | `555` fichiers total (`162 103 366` B) | `ng`: `554` (`162 103 306` B) | `0` `> 50 MiB` | `0` hl.
- **Projet :** Loi d'éclat et étiquetage correct des galaxies lointaines résolues en étoiles.
- **Travail effectué :** `0` commit d'avance sur `origin/appli-pc` (déjà fusionné, 18 nov.).
- **Règles mises en place :** `CLAUDE.md` v1, `HANDOVER.md` v1, `docs/contrat-etoiles-visibles.md`, `natif/controle.sh`, `controles.yml`.
- **Structure :** `.git`, `.github/`, `app/`, `captures/`, `docs/`, `infra/`, `natif/`, `pipeline/`.
- **Direction :** Déjà fusionné dans `129446e`. Worktree à supprimer.

### 3.20 `univers-interface`
- **Métriques :** `git_worktree` (`univers-natif`) | `interface-accessible` @ `f0046f0b` (574 commits, propre) | `880` fichiers total (`177 023 605` B) | `ng`: `879` (`177 023 543` B) | `0` `> 50 MiB` | `0` hl.
- **Projet :** Accessibilité WCAG et palette Okabe-Ito daltonienne de l'interface ImGui de `UniversPC` (28 nov. 2026).
- **Travail effectué :** **NON FUSIONNÉ : `+2` commits d'avance sur `origin/appli-pc`** (`988e2ca`, `f0046f0` : taille de texte, contraste élevé, réduction de mouvement, mots de statut), touchant `8` fichiers (`+197/-26` lignes dans `natif/src/`). Contient aussi la dernière version de `CLAUDE.md` et `HANDOVER.md` (v2). *(Note : 8 nouveaux `.pyc` apparus à `16:08Z` lors de la validation de base).*
- **Règles mises en place :** **`CLAUDE.md` v2 (`4 021` B)**, **`HANDOVER.md` v2 (`22 218` B)**, `natif/README.md` (`13 518` B avec règle `--validation`), `natif/controle.sh` (`CASSURES_MAX=29`), `controles.yml` (`6 052` B à 3 jobs).
- **Structure :** `.git`, `.github/` (`7`), `app/`, `captures/` (`72`), `docs/` (`139`), `infra/` (`5`), `natif/` (`273`), `pipeline/` (`264`), racine (`7`).
- **Direction :** **À fusionner en priorité (fast-forward propre)** sur `129446e`, et promouvoir ses `CLAUDE.md` v2 / `HANDOVER.md` v2 comme socle de gouvernance unifié.

### 3.21 `univers-m77`
- **Métriques :** `git_worktree` (`univers-natif`) | `selection-gaia-nebuleuses` @ `9c79d43f` (515 commits, propre) | `710` fichiers total (`172 366 047` B) | `ng`: `709` (`172 365 991` B) | `0` `> 50 MiB` | `0` hl.
- **Projet :** Sélection à la souris des étoiles Gaia, nébuleuses et galaxies, et correction de la distance/expansion de M77.
- **Travail effectué :** `0` commit d'avance sur `origin/appli-pc` (déjà fusionné, 20 nov.).
- **Règles mises en place :** `CLAUDE.md` v1, `HANDOVER.md` v1, `docs/contrat-etoiles-visibles.md`, `natif/controle.sh`, `controles.yml`.
- **Structure :** `.git`, `.github/`, `app/`, `captures/`, `docs/`, `infra/`, `natif/`, `pipeline/`.
- **Direction :** Déjà fusionné dans `129446e`. Worktree à supprimer.

### 3.22 `univers-mist-dl`
- **Métriques :** `non_git` | `2` fichiers (`104 273 184` B) | `1` fichier `> 50 MiB` (`mist.txz` `100 050 704` B) | `0` hl.
- **Projet :** Zone de téléchargement des tables d'évolution stellaire MIST v1.2 (`mist_life.js`, `vieillissement_populations.py`).
- **Travail effectué :** Contient `mist.txz` (`95,42 MiB`, 11 nov. 2026) et `MIST_v1.2_feh_p0.00_afe_p0.0_vvcrit0.0_EEPS/00100M.track.eep` (`4 222 480` B, empreinte `a96260050174` strictement identique au fichier suivi `pipeline/raw/mist_v1.2_feh0_00100M.track.eep`).
- **Règles mises en place :** Aucune.
- **Structure :** Racine (`mist.txz`) + 1 sous-dossier extrait (`00100M.track.eep`).
- **Direction :** Déplacer `mist.txz` vers `c:\dev\univers\donnees\raw\mist.txz` (gitignoré) et dédupliquer `00100M.track.eep` (déjà versionné dans `pipeline/raw/`).

### 3.23 `univers-natif`
- **Métriques :** `git_clone` autonome | `appli-pc` @ `d56a8842` (411 commits, dirty=2) | `1 030` fichiers total (`858 347 515` B) | `ng`: `599` (`589 482 333` B) | `.git`: `431` (`268 865 182` B) | `3` `> 50 MiB` | `0` hl.
- **Projet :** Dépôt Git principal de l'appli PC native (`appli-pc`), détenteur de la référence distante la plus à jour (`origin/appli-pc` @ `129446e`, PR #156) et parent de **17 worktrees** dans `c:\dev` (+ 5 dans `C:\tmp\`).
- **Travail effectué :** Contient, outre l'historique `129446e` / `f0046f0` / `fd79a73` absent de `c:\dev\univers`, **3 éléments non suivis ou gitignorés précieux** : `pipeline/fusion/sortie/` (`24` fichiers, `425 722 535` B dont `depart.npz` `136,66 Mo`, `etat.npz` `198,24 Mo`, `kf_000..020.bin`, `fusion.json`), `captures/interface-minimaliste.png` (`??`), et un rendu temporaire `essai.ppm` (`??`). *(Note : 6 `.pyc` apparus à `16:08Z`.)*
- **Règles mises en place :** `CLAUDE.md` v1, `HANDOVER.md` v1, `docs/contrat-etoiles-visibles.md`, `natif/README.md`, `natif/controle.sh`, `controles.yml`.
- **Structure :** `.git/` (`268,9 Mo`), `pipeline/` (`451,1 Mo` à cause de `fusion/sortie/`), `captures/` (`115,4 Mo`), `app/`, `docs/`, `natif/`, `infra/`, `.github/`.
- **Direction :** Rapatrier **avant toute suppression** : (1) tous ses objets/refs Git vers `c:\dev\univers` (`git fetch`), (2) `pipeline/fusion/sortie/` et `captures/interface-minimaliste.png` vers `c:\dev\univers`, (3) démonter proprement ses 22 worktrees (`c:\dev` + `C:\tmp\`), puis supprimer ce second clone.

### 3.24 `univers-nuages`
- **Métriques :** `git_worktree` (`univers`) | `forme-nuages` @ `fac69975` (539 commits, propre) | `836` fichiers total (`174 619 683` B) | `ng`: `835` (`174 619 630` B) | `0` `> 50 MiB` | `0` hl.
- **Projet :** Calibration 3D de la forme et de la profondeur des Nuages de Magellan (LMC/SMC) dans les films face aux Céphéides et RR Lyrae OGLE-IV.
- **Travail effectué :** **NON FUSIONNÉ : `+4` commits d'avance** (`2747a2f`..`fac6997`, 24 nov. 2026) ajoutant `10` fichiers (`+1 001/-0` lignes) : `docs/nuages-magellan.md`, 4 captures PNG, `pipeline/constantes/nuages_magellan.json`, `forme_nuages.py`, `test_forme_nuages.py`, `petit_nuage_profondeur.py`, `test_petit_nuage_profondeur.py`.
- **Règles mises en place :** `CLAUDE.md` v1, `HANDOVER.md` v1, `docs/contrat-etoiles-visibles.md`, tests unitaires dédiés.
- **Structure :** `.git`, `.github/`, `app/`, `captures/`, `docs/`, `infra/`, `natif/`, `pipeline/`.
- **Direction :** **À fusionner** dans la branche active (`0` fichier en commun avec `129446e`, fusion sans conflit).

### 3.25 `univers-ondes`
- **Métriques :** `git_worktree` (`univers-natif`) | `longueurs-onde` @ `9c041412` (198 commits, propre) | `408` fichiers total (`153 566 469` B) | `ng`: `407` (`153 566 411` B) | `0` `> 50 MiB` | `0` hl.
- **Projet :** Cartes du ciel multi-longueurs d'onde et tuiles fines HiPS (eROSITA, ROSAT, Planck, AKARI, Fermi, GALEX, AllWISE, HI4PI, Haslam, Hα).
- **Travail effectué :** `0` commit d'avance sur `origin/appli-pc` (déjà fusionné, 13 nov.).
- **Règles mises en place :** `CLAUDE.md` v1, `HANDOVER.md` v1, `controles.yml`. Attention : les scripts de `univers-ondes-donnees` (`file_tuiles.sh`, `lot_irsa.py`) appellent en dur `C:\dev\univers-ondes\pipeline\natif\{tuiles_bandes,ciel_bandes}.py`.
- **Structure :** `.git`, `.github/`, `app/`, `captures/`, `docs/`, `infra/`, `natif/`, `pipeline/`.
- **Direction :** Déjà fusionné dans `129446e`. Mettre à jour les chemins dans `pipeline/ondes/` (migré depuis `univers-ondes-donnees`) vers le répertoire courant du dépôt unifié, puis supprimer le worktree.

### 3.26 `univers-ondes-donnees`
- **Métriques :** `non_git` | `991` fichiers (`876 810 964` B = `836,19 MiB`) | `0` `> 50 MiB` | `0` hl.
- **Projet :** Atelier opérationnel de téléchargement, tuilage HiPS, journalisation et envoi vers Google Drive des cartes multi-longueurs d'onde.
- **Travail effectué :** Contient `7` scripts d'orchestration (`archive_drive.py`, `avancement.py`, `envoi_continu.sh`, `envoi_tuiles.py`, `file_tuiles.sh`, `lot_irsa.py`, `nettoyer_idx.py`), `145` journaux dans `logs/`, `832` tuiles brutes AllWISE W2 dans `cache_hips/wise46/` (`874,81 MB`), et `7` points de reprise `etat.npz` dans `tuiles_paquets/`.
- **Règles mises en place :** Garde-fous intégrés aux scripts : minimum `150 Go` libres sur `C:`, contrôle SQLite de la file DriveFS avant envoi par lots de `20 Go`, verrou `.envoi.lock`, mise à jour atomique `.tmp`→`.txt` vers `C:\dev\Univers-PC\avancement\`. Chemins codés en dur (`univers-ondes-donnees`, `univers-ondes`, `Univers-PC`, `G:\My Drive\...`).
- **Structure :** `7` scripts racine + 6 sous-dossiers (`brut/`, `cache_catalogues/`, `cache_hips/`, `cache_hips_esa/`, `logs/`, `tuiles_paquets/`).
- **Direction :** Déplacer les `7` scripts dans `c:\dev\univers\pipeline\ondes\` (suivis par Git, chemins paramétrés par `UNIVERS_ONDES_DATA` et chemin relatif du dépôt), et déplacer `cache_hips/`, `logs/`, `tuiles_paquets/` vers `c:\dev\univers\donnees\ondes\` (gitignoré).

### 3.27 `univers-perf`
- **Métriques :** `git_worktree` (`univers-natif`) | `carte-partagee` @ `fd79a731` (573 commits, dirty=1 `D essai.ppm`) | `872` fichiers total (`176 195 545` B) | `ng`: `871` (`176 195 488` B) | `0` `> 50 MiB` | `0` hl.
- **Projet :** Mode « carte partagée » (`carte-partagee`) permettant à `UniversPC` de cohabiter avec un autre calcul GPU sur la RTX 5080 (commit le plus récent du parc : `2026-11-28 13:59:28 -0500`).
- **Travail effectué :** **NON FUSIONNÉ : `+1` commit d'avance sur `origin/appli-pc`** (`fd79a73`, modifiant 5 fichiers `+190/-16` lignes : ajout de `natif/src/carte_partagee.h` et mise à jour de `commun.h`, `fenetre.cpp`, `gaia.h`, `gaia_orbites.h`). Suppression locale `D essai.ppm` dans la copie de travail.
- **Règles mises en place :** **`CLAUDE.md` v2 (`4 021` B)**, **`HANDOVER.md` v2 (`22 218` B)**, `natif/README.md` (`13 518` B), `natif/controle.sh` (`CASSURES_MAX=29`), `controles.yml` (`6 052` B).
- **Structure :** `.git`, `.github/`, `app/`, `captures/`, `docs/`, `infra/`, `natif/`, `pipeline/`.
- **Direction :** **À fusionner** sur `129446e` (`0` conflit avec `129446e` et `0` chevauchement avec `interface-accessible`) ; ignorer `D essai.ppm` lors du démontage du worktree.

### 3.28 `univers-precision`
- **Métriques :** `git_worktree` (`univers`) | `DETACHED` @ `dae4d3ca` (PR #161, 432 commits, propre) | `560` fichiers total (`161 155 290` B) | `ng`: `559` (`161 155 234` B) | `0` `> 50 MiB` | `0` hl.
- **Projet :** Précision numérique du film v3 (`film-3-precision`, PR #161 du 26 nov. 2026) : pas gravitationnel adaptatif lors des passages serrés (`rencontre.py`, `essai_rencontre.py`), coupure du bulbe de Hernquist (`modeles_v2.py`, `ignorer_film.py`), comptabilité exacte du travail de pression et de marée (`gaz_galaxie.py`), reprise légère de film.
- **Travail effectué :** **NON FUSIONNÉ : `+59` commits depuis `5e649b7f` (`+7` depuis `9ee9846f` commun avec `gaz-physique-film-3`)**, touchant `30` fichiers (`+2 667/-83` lignes). Comme `HEAD` est détaché, le commit `dae4d3ca` n'existe aujourd'hui que dans `c:\dev\univers\.git` !
- **Règles mises en place :** `CLAUDE.md` v1, `HANDOVER.md` v1, `docs/contrat-etoiles-visibles.md`, `docs/audit-precision.md`, `docs/chaine-resolution.md`, `docs/format-film-v3.md`.
- **Structure :** `.git`, `.github/`, `app/`, `captures/`, `docs/`, `infra/`, `natif/`, `pipeline/`.
- **Direction :** **CRITIQUE — Créer la branche nommée `film-3-precision` sur `dae4d3ca` avant tout nettoyage**, puis la **fusionner** dans la branche active (seule `pipeline/fusion/gaz_galaxie.py` présente `3` petits hunks de conflit avec `5cc4576e`).

### 3.29 `univers-revue`
- **Métriques :** `git_worktree` (`univers-natif`) | `DETACHED` @ `ec1c67a4` (530 commits, propre) | `811` fichiers total (`174 275 084` B) | `ng`: `810` (`174 275 026` B) | `0` `> 50 MiB` | `0` hl.
- **Projet :** Revue de cadence finale et lecteur C++ du film format v3 (`film_v3.h` et essai croisé contre `film_v3.py`).
- **Travail effectué :** `0` commit d'avance sur `origin/appli-pc` (déjà fusionné, 22 nov. 2026).
- **Règles mises en place :** `CLAUDE.md` v1, `HANDOVER.md` v1, `docs/contrat-etoiles-visibles.md`, `natif/controle.sh`, `controles.yml`.
- **Structure :** `.git`, `.github/`, `app/`, `captures/`, `docs/`, `infra/`, `natif/`, `pipeline/`.
- **Direction :** Déjà fusionné dans `129446e`. Worktree à supprimer.

### 3.30 `univers-revue-captures`
- **Métriques :** `non_git` | `7` fichiers (`12 087 008` B = `11,53 MiB`) | `7` uniques | `0` `> 50 MiB` | `0` hl.
- **Projet :** Dépôt ponctuel de 7 captures d'écran PNG vérifiant le rendu du film v1 (`f1`) aujourd'hui, à +5 Ma et à +20 Ma (avec/sans centrage et luminosité).
- **Travail effectué :** `7` images uniques datées du 18 nov. 2026 (`f1_auj.png`, `f1_auj_centre.png`, `f1_5Ma.png`, `f1_20Ma.png`, `f1_20Ma_centre.png`, `f1_20Ma_sanslum.png`, `f1_20Ma_centre_sanslum.png`), absentes des 34 autres dossiers.
- **Règles mises en place :** Aucune.
- **Structure :** Dossier plat (7 PNG).
- **Direction :** Déplacer les 7 PNG vers `c:\dev\univers\captures\revue-film1\` afin de conserver ces preuves visuelles uniques, puis supprimer le dossier source.

### 3.31 `univers-sources`
- **Métriques :** `git_clone` autonome | `main` @ `89a7cc31` (29 commits, propre) | `508` fichiers total (`83 486 844` B) | `ng`: `179` (`52 487 418` B) | `.git`: `329` (`30 999 426` B) | `0` `> 50 MiB` | `0` hl.
- **Projet :** Premier clone Web Three.js (12 nov. 2026, PR #28 « Lot S — recherche des objets NGC/IC OpenNGC »), antérieur à `natif/` et `captures/`.
- **Travail effectué :** `29` premiers commits de `main` + `dist/index.html` construit (`16,34 Mo`), intégralement contenus dans l'historique de `c:\dev\univers`.
- **Règles mises en place :** `CLAUDE.md` v1, `HANDOVER.md` v1, `.github/workflows/` (4 premiers workflows).
- **Structure :** `.git/`, `.github/`, `app/`, `dist/`, `docs/`, `infra/`, `pipeline/` (sans `natif/` ni `captures/`).
- **Direction :** Clone obsolète entièrement recouvert par `c:\dev\univers` (`main`). Suppression sûre après vérification de l'historique.

### 3.32 `univers-spirales`
- **Métriques :** `git_worktree` (`univers`) | `spirales` @ `ed16ffe3` (394 commits, propre) | `553` fichiers total (`161 874 767` B) | `ng`: `552` (`161 874 712` B) | `0` `> 50 MiB` | `0` hl.
- **Projet :** Placement des étoiles jeunes d'Andromède, du Triangle et des Nuages sur les bras spiraux mesurés (WISE 12 µm, GALEX FUV) et vérification de l'équilibre initial du film sur 100 Ma (PR #113).
- **Travail effectué :** `0` commit d'avance sur `origin/appli-pc` (déjà fusionné, 18 nov.).
- **Règles mises en place :** `CLAUDE.md` v1, `HANDOVER.md` v1, `docs/contrat-etoiles-visibles.md`, `natif/controle.sh`, `controles.yml`.
- **Structure :** `.git`, `.github/`, `app/`, `captures/`, `docs/`, `infra/`, `natif/`, `pipeline/`.
- **Direction :** Déjà fusionné dans `129446e`. Worktree à supprimer.

### 3.33 `univers-structures`
- **Métriques :** `git_worktree` (`univers-natif`) | `structures-cosmiques` @ `d4264685` (418 commits, dirty=15 CRLF) | `581` fichiers total (`162 366 298` B) | `ng`: `580` (`162 366 235` B) | `0` `> 50 MiB` | `0` hl.
- **Projet :** Structures cosmiques à grande échelle (frontière et flot de Laniakea, vides cosmiques, modèle du nuage d'Oort) dans l'appli native.
- **Travail effectué :** `0` commit d'avance sur `origin/appli-pc` (déjà fusionné, 19 nov.). Les `15` fichiers marqués `M` par `git status` ont un `git diff -w` strictement vide (dérive CRLF/LF pure).
- **Règles mises en place :** `CLAUDE.md` v1, `HANDOVER.md` v1, `docs/contrat-etoiles-visibles.md`, `natif/controle.sh`, `controles.yml`.
- **Structure :** `.git`, `.github/`, `app/`, `captures/`, `docs/`, `infra/`, `natif/`, `pipeline/`.
- **Direction :** Déjà fusionné dans `129446e` ; écarter la dérive CRLF sans incidence et supprimer le worktree.

### 3.34 `univers-temps`
- **Métriques :** `git_worktree` (`univers-natif`) | `temps-fluide` @ `9cf8a873` (lien `.git` cassé → `prunable`) | `567` fichiers total (`162 252 821` B) | `ng`: `566` (`162 252 723` B) | `0` `> 50 MiB` | `0` hl.
- **Projet :** Lecture fluide et asynchrone du temps et des films (calcul d'orbites en fil d'arrière-plan, double tampon de commandes Vulkan sans blocage GPU).
- **Travail effectué :** `0` commit d'avance sur `origin/appli-pc` (fusionné par PR #109, qui est le `HEAD` `d56a884` de `univers-natif`). Son fichier `.git` (`98` B) pointe vers un chemin de conteneur Linux disparu (`/sessions/rcw-01pohpj1dgr3uokjcweea8l3/mnt/dev/univers-natif/.git/worktrees/univers-temps`), causant l'échec de `git` localement.
- **Règles mises en place :** `CLAUDE.md` v1, `HANDOVER.md` v1, `docs/contrat-etoiles-visibles.md`.
- **Structure :** `.git` (pointeur cassé), `.github/`, `app/`, `captures/`, `docs/`, `infra/`, `natif/`, `pipeline/`.
- **Direction :** Déjà fusionné (PR #109). Nettoyer via `git -C c:\dev\univers-natif worktree prune` puis supprimer le dossier.

### 3.35 `univers-vue`
- **Métriques :** `git_worktree` (`univers-natif`) | `corrections-vue` @ `453eda2c` (438 commits, propre) | `628` fichiers total (`166 042 962` B) | `ng`: `627` (`166 042 906` B) | `0` `> 50 MiB` | `0` hl.
- **Projet :** Corrections de vue, projection et sélection : masquage du doublon Gaia de l'étoile suivie, étoiles hôtes d'exoplanètes (NASA Exoplanet Archive), superstructures et bord de l'univers observable.
- **Travail effectué :** `0` commit d'avance sur `origin/appli-pc` (déjà fusionné, 20 nov.).
- **Règles mises en place :** `CLAUDE.md` v1, `HANDOVER.md` v1, `docs/contrat-etoiles-visibles.md`, `natif/controle.sh`, `controles.yml`.
- **Structure :** `.git`, `.github/`, `app/`, `captures/`, `docs/`, `infra/`, `natif/`, `pipeline/`.
- **Direction :** Déjà fusionné dans `129446e`. Worktree à supprimer.
