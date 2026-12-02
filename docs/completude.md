# Complétude de l'appli PC, échelle par échelle

Code : `natif/src/completude.h`. Contrôle : `natif/src/essai_completude.cpp` (sur les vraies données de l'appli).  
Relevé actualisé le **2 décembre 2026** (relevé initial : 12 novembre 2026 ; grandes structures : 19 novembre 2026 ; consolidation Phase 2–3 : 2 décembre 2026). À chaque échelle, trois chiffres : la part des objets connus présents, la précision des positions, et ce qui est mesuré ou calculé. Règle de Marc (`CLAUDE.md`) : une estimation publiée n'est jamais présentée comme une mesure ; elle est écrite « estimation publiée, non mesurée ».

Labels : `[Certain]` compté directement dans les fichiers présents dans `donnees/pc/` le 02/12/2026 ; `[Probable]` publié avec source nommée ; `[À vérifier]` non encore mesuré sur le binaire compilé Phase 3.

## Méthode

- **Présent** : compté directement dans les fichiers réels de `c:\dev\univers\donnees\pc\` (en-têtes binaires `UNIV*` et fichiers `.tsv`/`.txt` vérifiés le 02/12/2026) et par `completude::compter()` au chargement. Une lune dont le fichier SPK de la NASA manque n'est pas comptée.
- **Connu** : un total publié et daté (tableau ci-dessous). Quand seul un ordre de grandeur existe (étoiles de la Voie lactée, galaxies de l'univers observable, comètes du nuage d'Oort), la part est donnée en fourchette et marquée « estimation ».
- **Précision** : écarts mesurés par nos contrôles contre JPL Horizons (`docs/plan-natif.md`), erreurs de sélection des catalogues, et arrondi de nos fichiers (entiers de 16 bits, calculé exactement).
- **Doublons** près du Soleil : deux points de catalogues différents à moins de 0,02 année-lumière sont comptés comme une seule étoile probable `[Probable : seuil choisi ici, une étoile double serrée peut y tomber]`.
- **Vitesse radiale absente** : pour le catalogue principal (`etoiles.bin`), le compte exact est lu dans `etoiles_sans_vr.txt` (**9 034** sur 58 967 étoiles sans vitesse radiale HYG ni SIMBAD `[Certain]`). Pour Gaia, le drapeau binaire par étoile dans `gaia.bin` distingue les sources avec ou sans vitesse radiale mesurée.

## Totaux de référence

| Quoi | Valeur | Source |
|---|---|---|
| Lunes connues | 460 + la Lune = **461** (Terre 1, Mars 2, Jupiter 115, Saturne 293, Uranus 29, Neptune 16, Pluton 5) | JPL, [Planetary Satellite Discovery Circumstances](https://ssd.jpl.nasa.gov/sats/discovery.html), lu le 12/11/2026 `[Certain]` |
| Astéroïdes connus | **1 580 368** | JPL SBDB, requête `sb-kind=a` du 12/11/2026, 18 h 25 UTC `[Certain]` |
| Comètes connues | **4 088** | JPL SBDB, requête `sb-kind=c` du 12/11/2026 `[Certain]` |
| Sondes qui quittent le système solaire | **5** (Pioneer 10 et 11, Voyager 1 et 2, New Horizons) | NASA `[Certain]` |
| Objets à moins de 10 pc | **540** (étoiles, naines brunes, exoplanètes) | Reylé et al. 2021, [A&A 650, A201](https://arxiv.org/abs/2104.14972) `[Probable]` |
| Sources Gaia DR3 | **1 811 709 771** | [ESA, Gaia DR3](https://www.cosmos.esa.int/web/gaia/dr3) `[Certain]` |
| Sources Gaia DR4 (téléchargées le 02/12/2026) | **2 813** VOParquet `GaiaSource` (`586 Go SI`, streaming actif) ; **84 325 724** sources RV (`GaiaSourceWithRv`, `28,68 Go`) ; **9 595** entrées exoplanètes (`925` confirmées, `8 667` candidates, `3` spurious écartées) ; **5 901 111** orbites 2 corps (`NssTwoBodyOrbit`) ; **4 016 822** combinaisons de lentilles ; **26** trous noirs confirmés (`Gaia BH1–BH26`) | ESA CDN77 `https://cdn.gea.esac.esa.int/Gaia/gdr4/`, vérifié MD5 le 02/12/2026 `[Certain]` |
| Sources Gaia DR3 additionnées par case | **1 707 918 961** (hors `gaia.bin`), ramenées à **1 614 057 108** hors `gaia_b.bin` (sources sans distance fiable, ciel d'aujourd'hui) | `gaia_agreger.py` (12/11/2026) et `gaia_tuiles.py` (13/11/2026) `[Certain]` |
| Étoiles de la Voie lactée | **100 à 400 milliards** *(estimation publiée, non mesurée)* | NASA Goddard, Blueshift `[Probable]` |
| Galaxies à moins de 1 Mpc (Groupe local) | **113** confirmées | [Local Volume Database](https://github.com/apace7/local_volume_database) v1.1.2 (Pace, 04/11/2026), module de distance `[Certain]` |
| Galaxies de l'univers observable | **200 milliards à 2 000 milliards** *(estimation publiée, non mesurée)* | Lauer et al. 2021 ; Conselice et al. 2016 `[Probable]` |
| Ondes gravitationnelles publiées (LVK) | **391** événements (GWTC-1 à GWTC-5.0) | LVK / GWOSC (`ondes_gravitationnelles.tsv`) `[Certain]` |

## Résultat sur les données réelles de `donnees/pc/` (02/12/2026) `[Certain]`

| Échelle | Présent dans `donnees/pc/` (02/12/2026) | Précision | Mesuré ou calculé |
|---|---|---|---|
| **Système solaire** | **99,8 %** des objets connus : **9** planètes et Pluton, **438** lunes (`1` Lune dans DE440 + **437** lunes dans `lunes.tsv` : Mars `2/2`, Jupiter `116/115` dont `1` hors liste UAI, Saturne `290/293`, Uranus `15/29`, Neptune `9/16`, Pluton `5/5`, soit `437/461` = **94,8 %** des lunes connues), **1 582 067** petits corps dans `asteroides.bin` (**1 580 289** astéroïdes sur `1 580 368`, dont **8 350** TNOs astéroïdaux à `a ≥ 30 UA` — `6 554` ceinture de Kuiper `30–55 UA`, `1 796` disque épars `≥ 55 UA` — et **9 105** petits corps totaux à `a ≥ 30 UA` dont `6 631` dans `30–55 UA` ; **1 098** Centaures ; **16 296** Troyens ; **1 778** comètes périodiques sur `4 088`), **5** sondes sur `5` (`sondes.bin`) | Planètes `< 1 mm`, Terre `3,5 m`, Lune `282 m`, 14 lunes majeures `< 1 mm`, Triton `255 km`, sondes `≤ 0,7 km`, comètes `< 150 000 km` (Halley `16 000 km`), astéroïdes `< 300 000 km` (10 corps dont Cérès et Vesta) | Éphémérides NASA/NAIF (`de440.bsp`, `jup365`, `sat441`, `ura116xl`, `nep097`–`105`, `plu060`…) ; astéroïdes et comètes calculés ici (Kepler GPU) |
| **Étoiles voisines (< 10 pc)** | Avec `gaia.bin` + `etoiles.bin` : **86 %** (`467/540` : 150 Gaia + 317 catalogue principal) ; **1 126** étoiles proches/brillantes Gaia DR4 (`1 077` `NearestStarsDynamics` + `49` `BrightSourceAstrometry`, époque J2017.5) ; **9 034** étoiles sur `58 967` du catalogue principal sans vitesse radiale (`etoiles_sans_vr.txt`) ; **2 998** exoplanètes (`exoplanetes_app.tsv`) + **925** confirmées / **8 667** candidates Gaia DR4 (`gaia_dr4_exoplanetes.tsv`, `3` spurious écartées) ; **317** nébuleuses (`nebuleuses_noms.tsv`) ; **27** étoiles frôleuses fiables Bailer-Jones 2022 (`etoiles_froleuses.h`) | Gaia : distance `< 10 %` (1 σ) ; catalogue principal : pas angulaire `19,8″ × 9,9″`, pas radial `0,019 %` (`~198 UA` à 10 pc) | Positions mesurées ; vitesse radiale mesurée pour **102** des 150 étoiles Gaia `< 10 pc` (`77` en DR3 → `102` après enrichissement DR4) ; vitesses absentes marquées explicitement |
| **Voie lactée** | **192 109 786** étoiles Gaia vues une à une (`gaia.bin` : **98 278 350** à `π/σ_π > 10` **enrichi par Gaia DR4** ; `gaia_b.bin` : **93 831 436** à `5 < π/σ_π ≤ 10`), + **1 614 057 108** sources additionnées dans `gaia_agrege.bin` (`UNIVGAG2`, `196 608` pixels ciel HEALPix niveau 7) → **99,6 %** des sources DR3 (`0,45 % à 1,8 %` des 100–400 milliards d'étoiles estimées). Catalogues DR4 complémentaires intégrés (`donnees/pc/`) : **51 266 935** étoiles de `gaia.bin` actualisées depuis `GaiaSourceWithRv` (`53 476 950` RV et `45 341 202` orbites 3D `< 10 km/s` contre `25 878 859` / `23 524 736` avant DR4), **26** trous noirs (`Gaia BH1–BH26`), **1 500** compagnons compacts exportés, **2 000** binaires remarquables (`5 901 111` orbites NSS), **3 000** lentilles fortes candidates (`4 016 822` combinaisons) + **27** cartes tout-ciel (`ciel_*.bin`) | `gaia.bin` : distance `< 10 %` ; `gaia_b.bin` : distance `10–20 %` ; `gaia_agrege.bin` : direction seule ; **`53 476 950`** vitesses radiales DR4 dans `gaia.bin` (`25 878 859` en DR3) | Étoiles, vitesses RV/PM DR4 et cartes mesurées ; modèle galactique `voie_lactee.bin` ajusté sur mesures ; cycle de vie MIST v1.2 + Montréal (`vie_cycle.bin`) calculé |
| **Groupe local (< 1 Mpc)** | **100 %** de la LVDB v1.1.2 : **113 sur 113** galaxies confirmées (`galaxies_noms.tsv`, `166` entrées nommées ; `135` dans `naines.tsv`), enrichi par Gaia DR4 : **46 026** membres M31 et **27 577** membres M33 (`p > 0,5`, sur `147 252`), **12 735 921** membres LMC et **2 224 767** membres SMC (`p > 0,5`, sur `24 019 393`) ; dynamique calculée (`fusion/`, `fusion-3m/`, `fusion-toutes/`, `clones_groupe_local.bin`) | Erreur de distance par galaxie non gardée dans `galaxies_noms.tsv` ; fusion avec Andromède probabiliste (~50 % sur 10 Ga, Sawala et al. 2025) | Positions et membres Gaia DR4 mesurés aujourd'hui ; trajectoires passées/futures calculées |
| **Univers lointain** | **18 343 142** galaxies et quasars dans `galaxies.bin` (`UNIVGAL1` : DESI DR1 complet, SDSS, 2MRS, 6dF, 2dF ; `0,0009 % à 0,009 %` de l'estimation publiée), + **56 334** galaxies avec distance directe Cosmicflows-4 (`galaxies_cf4.tsv`), **4 209** galaxies avec formes mesurées SGA-2020 (`galaxies_formes.bin`, `galaxies_formes_noms.tsv`), **391** événements d'ondes gravitationnelles (`ondes_gravitationnelles.tsv` : GWTC-1 `1`, GWTC-2.1 `54`, GWTC-3 `35`, GWTC-4.1 `140`, GWTC-5.0 `161`), **107** grandes structures nommées (`structures.bin` : 6/6 bassins Laniakea, 100/100 vides Manticore-Local 2026, 899 vides SDSS, 1 228 vides BOSS) et **12** superstructures (`superstructures.bin`) | Décalage arrondi à `9,5 km/s × (1 + z)`, direction `19,8″` (`galaxies.bin`) ; distances CF4 mesurées indépendantes du décalage (harmonisation $H_0$ en Phase 3) | Direction et décalage mesurés ; distance calculée (`cosmologie.h`) sauf CF4 (mesurée) ; ondes gravitationnelles mesurées (LVK) |

### Détail de la progression entre le 12 novembre et le 2 décembre 2026 `[Certain]`

| Domaine | Relevé du 12/11/2026 | Relevé réel du 02/12/2026 (`donnees/pc/`) | Gain |
|---|---|---|---|
| Lunes présentes (hors Lune) | 15 (`16/461` avec la Lune) | **437** dans `lunes.tsv` (`438` avec la Lune, `437/461` connues) | **× 27** |
| Comètes périodiques | 0 (`0/4 088`) | **1 778** (`43,5 %` ; magnitude `M1` et orbites `e ≥ 1` en Phase 3) | **+1 778** |
| Ceinture de Kuiper & TNOs | Chargés mais invisibles (`m ≈ 24,4`) | **8 350** TNOs astéroïdaux (`9 105` petits corps `a ≥ 30 UA`), rendus visibles en Phase 3 | **Visibles** |
| Étoiles Gaia vues une à une | 98 278 356 (`gaia.bin`) | **192 109 786** (`gaia.bin` + `gaia_b.bin`) | **× 1,95** |
| Trous noirs stellaires confirmés | 0 (4 ajoutés en Phase 2) | **26** Gaia DR4 confirmés (`gaia_dr4_bh.tsv`) + BlackCAT/VLBA | **× 6,5+** |
| Galaxies du Groupe local (LVDB) | 69 / 113 (`61 %`) | **113 / 113 (`100 %`)** | **+44 (100 %)** |
| Galaxies et quasars lointains | 5 566 702 | **18 343 142** (`+ 56 334` distances CF4, `+ 4 209` formes SGA-2020) | **× 3,3** |
| Ondes gravitationnelles | absentes | **391** événements (GWTC-1 à GWTC-5.0) | **+391** |
| Cartes tout-ciel multi-ondes | absentes | **27** cartes (`ciel_*.bin`, radio à gamma) + sources 4FGL / eRASS1 | **+27 cartes** |

## Ce qui manque encore, pour monter ces chiffres

### Système solaire
- **24 lunes connues** absentes de `lunes.tsv` (principalement `14` lunes d'Uranus, `7` de Neptune, `3` de Saturne non couvertes par les fichiers SPK légers du NAIF).
- **2 310 comètes** de la base JPL non elliptiques / disparues (`2 244` sur orbite ouverte, `39` disparues, `27` sans orbite à jour — support des orbites hyperboliques/interstellaires `1I`, `2I`, `3I` amorcé en Phase 3).
- Autres sondes spatiales actives/historiques (Cassini, Juno, Rosetta, Juice, Europa Clipper…) au-delà des 5 sondes d'évasion.
- Perturbations planétaires mutuelles sur les 1,58 million d'astéroïdes (actuellement Kepler pur GPU, écart jusqu'à `300 000 km`).
- Fichier SPK plus récent pour réduire l'écart mesuré de Triton (`255 km`).

### Étoiles voisines et Voie lactée
- **73 objets** du recensement à 10 pc de Reylé et al. (2021) (surtout naines brunes ultra-froides et exoplanètes libres/compagnes trop faibles pour Gaia).
- **Migration complète vers Gaia DR4** : Paliers 1 & 2 (`1,19 Go` + `35,34 Go` SI : 14 produits + `GaiaSourceWithRv` + `LmcSmcMembers` + `NssTwoBodyOrbit`) téléchargés et vérifiés par MD5 le 02/12/2026, `gaia.bin` enrichi à `53 476 950` RV et `102/150` RV à `< 10 pc`. Palier 3 (`Gaia/gdr4/GaiaSource/`, `2 813` VOParquet / `586 Go SI`) lancé en streaming résumable (`pipeline/natif/gaia_dr4_flux_complet.py`, garde-fou `150 Go` libres, suppression immédiate des bruts après extraction A/B/HEALPix 7).
- Erreur de distance par étoile dans `etoiles.bin` / `gaia.bin` et direction complète pour le catalogue principal (arrondi actuel à `19,8″`).
- Remplacement des trois hypothèses restantes du modèle `voie_lactee.bin` par des mesures directes.

### Groupe local et Univers lointain
- Erreur de distance par galaxie dans `galaxies_noms.tsv` ; formes 3D individuelles au-delà des 4 209 galaxies SGA-2020.
- Relevés spectroscopiques post-DESI DR1 (DESI DR2 public complet, Euclid DR1/Q1, LSST/Rubin) dès publication des catalogues complets.
- Vides cosmiques entre `330 Mpc/h` et `z = 0,2` et dans l'hémisphère Sud au-delà de `200 Mpc/h` ; forme non sphérique des 1 228 vides BOSS.
- Effet des vitesses propres sur les distances par décalage au-delà de Cosmicflows-4 (`z > 0,08`).

## Grandes structures et nuage d'Oort (19/11/2026, inchangés au 02/12/2026)

- **Système solaire** : ligne « Nuage d'Oort », nature `supposé` (modèle de `1 000 000` comètes ; `100 à 1 000 milliards` estimées). Il ne compte pas dans la part des objets connus.
- **Univers lointain** : Laniakea et ses 5 bassins voisins (`6/6`, ajusté sur des mesures Cosmicflows-4), flot (`calculé`), vides du voisinage Manticore-Local 2026 (`100/100`), SDSS (`899` montrés au-delà de `200 Mpc/h`), BOSS (`1 228/1 228`).

## Mettre à jour

Changer une valeur de référence : mettre à jour la constante correspondante dans `natif/src/completude.h`, avec sa source et sa date, puis ce fichier.  
Contrôle automatisé : `essai_completude donnees\pc` (les valeurs attendues sont relevées indépendamment par Python/numpy).
