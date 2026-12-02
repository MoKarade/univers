# Univers — passation

## En bref
Page web unique qui simule l'univers en 3D, du système solaire à l'horizon cosmique, avec le temps qui défile du Big Bang à +100 milliards d'années. Tout ce qui peut l'être vient de catalogues réels ; le reste est marqué « généré » ou « supposé » dans la page.

Jusqu'ici elle a été construite dans une conversation Claude et publiée comme artefact : https://claude.ai/artifact/RxLfq4UzbCuCxpg6dBkAGV
Cette forme est au plafond : une page de 16 Mo au plus, des fichiers attachés de 20 Mo au plus déposés un par un, 135 Mo chargés d'un bloc, aucune mesure possible sur un vrai écran.

## Décisions de Marc (11 novembre 2026)
- Hébergement : Google Firebase. Hosting pour la page, Cloud Storage pour les données.
- Accès : privé. Connexion Google, un seul compte autorisé (secret `AUTHORIZED_EMAIL`).
- Coût : formule Blaze, alerte de budget à 10 $ par mois. Blaze n'a pas de plafond strict : rien de public tant que la consommation n'est pas mesurée.
- Volume : « le plus possible », par paliers (voir « Suite »).
- Ordre : d'abord le chargement par zone, ensuite les données.
- Construction : Claude Code sur ce dépôt. Aucune commande sur le PC de Marc.

## Arborescence
- `app/src/` : le code de la page. `app/gen/` : données générées, embarquées dans la page. `app/build.py` : assemble le tout en `dist/index.html` (gitignoré). `app/test/` : 26 tests JS et scripts Playwright.
- `natif/` : application PC C++20 / Vulkan / ImGui (`src/`, `physique/`, `shaders/`, `CMakeLists.txt`, `controle.sh`, `installer.ps1`, `mesure_cadence.sh`, `README.md`).
- `pipeline/` : scripts Python/GPU/WSL de données et de simulation (`sources/`, `natif/`, `fusion/`, `contraint/`, `arbitres/`, `ondes/`, `champ/`, `constantes/`, `etoiles/`, `gravite/`, `quantique/`, `tex/`, `raw/`).
- `infra/` : configuration Firebase Hosting + Storage.
- `docs/` : spécifications, contrat étoiles visibles, audits, `ANALYSE_35_DOSSIERS.md`, `INVENTAIRE_CONSOLIDATION.md`.
- `captures/` : captures visuelles (`revue-film1/`, `interface-minimaliste.png`, etc.).
- `donnees/` (gitignoré) : données lourdes consolidées sur disque :
  - `donnees/pc/` (`UNIVERS_PC_DIR` par défaut) : binaire et données de l'appli PC (ex-`C:\dev\Univers-PC`, dont 256 liens physiques NTFS vers `C:\tmp\natif\*`).
  - `donnees/ondes/` (`UNIVERS_ONDES_DATA` par défaut) : cache HiPS, paquets de tuiles, journaux (ex-`C:\dev\univers-ondes-donnees`).
  - `donnees/contraint/` (`UNIVERS_CONTRAINT_RESULTATS` par défaut) : sorties `.npy`/`.npz` consolidées de `pipeline/contraint/resultats/`.
  - `donnees/raw/` : archives brutes (dont `mist.txz`).
- `rapport-univers.html` : rapport visuel autonome (analyse des 35 dossiers, structure avant/après, règles et direction).
- Hors dépôt : le dossier `seed/` (135 Mo, 17 fichiers), et `C:\tmp\natif\*` (données brutes/caches liés par liens physiques).

## Construire et tester
- Web : `python app/build.py` écrit `dist/index.html`.
- Web JS : `for f in app/test/*.test.js; do node "$f" || exit 1; done` : 26 tests de calcul (la CI les lance par 4 en parallèle via `.github/workflows/controles.yml`).
- Web écran : `python app/test/shots.py desk '<spec JSON>'` : captures d'écran sans carte graphique (Playwright, rendu logiciel). Variables utiles : `U_URL`, `U_INIT`.
- Natif (`C:\dev\outils-natif`) : `bash natif/controle.sh` (construit dans `/c/tmp/natif/build-controle` contre `donnees/pc`, valide les shaders `glslang -V` et lance 19 contrôles), `cmake -S natif/physique ... -G Ninja`, et essais Vulkan GPU avec `--validation` / `--validation-gpu` (`VK_ADD_LAYER_PATH` vers `VkLayer_khronos_validation.json`, seul sur la carte).
- Pipeline Python : `pipeline/**/test_*.py` (dont `python -B pipeline/test_hardening_tier5.py` ; et appels directs des `test_*()` sur les modules pytest sans pytest).

## Consolidation des 35 dossiers
- Regroupement dans `c:\dev\univers` sur la base `appli-pc` (`129446e8`) avec intégration dans l'ordre exact de : `main` (`b551bf1`), `interface-accessible` (`f0046f0b`), `carte-partagee` (`fd79a731`), `forme-nuages` (`fac69975`), `depart-contraint` (`388763e1`), `gaz-physique-film-3` (`5cc4576e`) et `film-3-precision` (`dae4d3ca`, résolution des 3 hunks de `pipeline/fusion/gaz_galaxie.py`).
- Branches nommées conservées sans fusion dans `appli-pc` : `etoiles-vie` (`c877e36c`) et `galaxie-entiere` (`9c7e401b`).
- Traçabilité vérifiée sur les 21 067 entrées de l'inventaire initial : voir `docs/INVENTAIRE_CONSOLIDATION.md`.

## Qui fait quoi dans le code
- `20_physics.js` : positions des planètes et de la Lune, cosmologie (équations de Friedmann), mouvement des étoiles.
- `25_future.js` : évolution du Soleil, orbites d'Andromède et du Grand Nuage, rencontre des galaxies (étoiles simulées une à une).
- `30_gen.js` : formats d'affichage, calendrier, générateurs de ce qui n'est pas mesuré.
- `40_render.js` : le rendu three.js. Une couche par famille d'objets, image en grande dynamique, halo lumineux.
- `60_app.js` : l'état (`S`), l'image courante (`F`), la navigation, le temps, les événements, la frise, les fiches, et le chargement des fichiers en flux (`TL`, `loadTile`, `tilesTick`, manifeste `TILE_MANIFEST`).
- `index.html` : la structure, les styles, les panneaux.

## Données : sources et volumes actuels
| Famille | Volume | Source | Où |
|---|---|---|---|
| Étoiles | 6,15 millions | Gaia DR3 jusqu'à la magnitude 12,85 ; HYG pour les 58 967 plus brillantes | page + flux `s1` à `s6` |
| Galaxies et quasars | 5,57 millions | DESI DR1, SDSS DR16Q, 2MRS, 6dFGS, 2dFGRS | page + flux `g1` à `g3` |
| Galaxies proches | 788 + 101 | Karachentsev et al. 2013 ; McConnachie 2012 | page |
| Photos de galaxies | 943 | Legacy Survey DR10 (couleur), DSS2 (noir et blanc) | `p0` à `p2` |
| Astéroïdes | 123 530 | JPL Small-Body Database | flux `a1`, noms `a1n` |
| Lunes | 30 | JPL Horizons | page |
| Sondes | 5, avec 11 survols | JPL Horizons (trajectoires réelles) | page |
| Exoplanètes | 6 436 autour de 4 829 étoiles | NASA Exoplanet Archive | page |
| Trous noirs | 245 + 37 | van den Bosch 2016 ; BlackCAT | page |
| Pulsars, amas | 2 475 pulsars | ATNF ; Harris ; Cantat-Gaudin | page |
| Événements | environ 190 | publications citées dans chaque fiche | `60_app.js` (`EV_RAW`) |
| Surfaces, ciel | 9 astres, 1 panorama | Solar System Scope (CC BY 4.0) ; ESO/S. Brunier (CC BY 4.0) | page |
| Étoiles qui frôlent le Soleil | 27 rencontres fiables à moins de 3 millions d'années | Bailer-Jones 2022 (ApJL 935, L9), table de l'auteur ; astrométrie Gaia DR3 ; noms SIMBAD | `gen/data13.js` |

Les formats binaires des fichiers en flux sont définis par leur décodeur (`loadTile` dans `60_app.js`) et leur encodeur (`pipeline/build_tiles.py`). Il n'existe pas d'autre spécification.

## Réel, calculé, supposé
- Réel : positions et mouvements des étoiles, distances des galaxies, orbites, trajectoires des sondes, photos.
- Calculé ici : positions des planètes à toute date, éclipses, expansion, âge des époques, rapprochements d'étoiles, rencontre avec Andromède, et la réponse du nuage d'Oort aux étoiles de passage (orbites de Kepler et coups de vitesse, `oortInit` et `updateOort`).
- Supposé, et dit dans la page : l'aspect de la Voie lactée, l'épaisseur et la face cachée des galaxies reconstruites, l'orientation sur le ciel des orbites d'exoplanètes, l'ordre d'éjection des planètes dans l'avenir lointain.

## Vérifié
- Planètes contre JPL DE440, 70 dates de 1851 à 2149 : écart de 0,3 à 2,5 secondes d'arc. Lune : 7,4 secondes d'arc, 9 km.
- Sept éclipses contre les tables de la NASA : même type, même minute à une près.
- Survols recalculés depuis les trajectoires JPL : à une ou deux minutes des heures publiées.
- Orientation des galaxies mesurée sur les photos : conforme pour cinq galaxies connues sur six. NGC 4945 est fausse (77° au lieu de 43°).
- Reprise après perte du contexte graphique : testée par simulation.

## Pas vérifié
- La page sur un vrai appareil : fluidité, mémoire, toucher. Tous les essais ont été faits en rendu logiciel.
- Environ 150 dates d'événements viennent de la mémoire des publications citées, sans relecture une à une.
- La mémoire utilisée quand tous les fichiers sont chargés (estimée à 600 Mo).

## Étoiles frôleuses (ajout du 11 novembre 2026)

- Les 27 étoiles sont ajoutées au catalogue principal au démarrage (`XS` dans `40_render.js`), avec la trajectoire publiée : instant, distance et vitesse du passage. Le côté du passage vient du mouvement rectiligne actuel : moins sûr.
- Leurs copies dans le second catalogue et dans les tuiles Gaia sont éteintes (`isPasser`). Vérifié hors ligne sur les données réelles : 4 copies dans le second catalogue, 11 dans les tuiles, aucune fausse correspondance.
- Chaque passage dévie les comètes du nuage d'Oort (`oortInit`). Les passages à moins de 0,7 parsec ont un événement dans la chronologie.
- Pas fait : les 14 rencontres fiables au-delà de 3 millions d'années (le mouvement des étoiles n'y est plus rectiligne dans la page), et les 20 rencontres marquées douteuses ou binaires dans l'article.
- Reconstruire : `pipeline/fetch_enc.py` (recherche directe dans Gaia, limitée à 125 parsecs par le temps de calcul autorisé), `pipeline/build_enc.py` (table publiée, à partir de `pipeline/raw/bj22.csv`).

## Ajouts du 11 novembre 2026 (suite) : tous les passages d'étoiles, infiniment petit, forme des galaxies

- Passages d'étoiles : 42 simulés (41 sans réserve de Bailer-Jones 2022, plus l'étoile de Scholz d'après Dupuy et al. 2019), y compris 14 au-delà de 3 millions d'années. Ces étoiles restent en ligne droite à toute date (`K.lin`). Les 20 passages douteux sont des événements « Contesté », non simulés (`DATA.PASS_DUB`).
- Infiniment petit : `initMicro` dans `40_render.js`. En plongeant vers la Terre (foyer `earth`), le zoom descend jusqu'à `LMICRO` (−20,0 : 10⁻²⁰ m, R13). Le point visé glisse du centre de la Terre à sa surface entre 10^7,2 et 10^6,4 m. Sous 150 m, le décor astronomique est figé derrière un fond opaque ; les objets minuscules utilisent l'échelle vraie `F.sT` et `F.lrT`. Paliers, textes et sources : table `MLEV` dans `60_app.js`.
- Forme des galaxies pendant la rencontre avec Andromède : chaque étoile simulée a une copie témoin qui ne sent que sa propre galaxie (`D.rx`, `D.rv`). À l'affichage, l'écart étoile-témoin est ajouté à la place que l'étoile aurait dans le modèle au repos. Les bras ne s'enroulent plus en anneaux ; une étoile arrachée reprend sa position calculée.
- Erreur corrigée : un commentaire `//` placé en milieu de ligne coupait le code qui le suivait. Trois endroits touchés, dont le décodage des couleurs des tuiles d'étoiles Gaia, publié ainsi au tour précédent (ces étoiles s'affichaient en noir). Règle pour la suite : jamais de `//` ajouté dans une ligne qui continue ; utiliser `/* */`.
- Pas vérifié : chargement réel des tuiles après correction (lecture du code seulement) ; fluidité sur téléphone ; page en ligne.
- Pas fait : attraction des planètes sur les astéroïdes.

## Galaxies naines du Groupe local (ajout du 11 novembre 2026)

- 38 galaxies suivent une orbite calculée au démarrage (`lgStart`, `lgApply` dans `60_app.js`) d'après leur vitesse mesurée : `gen/data14.js`, construit par `pipeline/build_lgv.py` à partir de la Local Volume Database (Pace 2024, `pipeline/raw/dwarf_all.csv`). L'association se fait par position dans le ciel, pas par nom.
- Attraction prise en compte : Voie lactée (`mwMass`), Andromède (même profil, 1,5 fois plus massif), Grand Nuage de Magellan. Table de -2 à +12 milliards d'années, un point tous les 20 millions d'années.
- Chaque galaxie a un numéro (`aId`) ; son déplacement arrive au shader par `uSh`.
- Contrôle : Naine du Sagittaire, plus près à 12 kpc, plus loin à 48 kpc, dernier passage il y a 40 millions d'années (valeurs publiées : environ 15 et 60 à 70 kpc, passage récent). L'écart sur le point le plus lointain vient du modèle de masse sphérique.
- Pas fait : 50 galaxies sans déplacement mesuré dans le ciel et 9 trop incertaines restent en place (ou suivent Andromède) ; la galaxie du Triangle suit Andromède sans orbite propre ; aucune galaxie ne tourne sur elle-même, sauf la Voie lactée et Andromède.
- Trois fiches portaient les données d'une autre galaxie (Petite Ourse, Sextant, Andromeda VI) : nom et vitesse corrigés par `LGX_FIX`, masse et métallicité retirées faute de valeur vérifiée.

## Rotation des galaxies (ajout du 11 novembre 2026)

- Les quatre galaxies à disque du Groupe local tournent : Voie lactée et Andromède (déjà en place), Triangle et Grand Nuage de Magellan (`LG_SPIN` dans `30_gen.js`, rotation autour de l'axe de chaque galaxie dans le shader par `uAx`).
- Vitesses : Triangle, 100 km/s à 4 kpc puis 120 à 130 km/s (Corbelli et al. 2014) ; Grand Nuage, 91,7 ± 18,8 km/s (van der Marel et Kallivayalil 2014). Axes : Andrae et Jahnke 2011.
- Contrôle du sens : le Triangle et le Grand Nuage tournent dans le sens des aiguilles d'une montre vus de la Terre, Andromède dans l'autre sens (van der Marel et al. 2019 ; van der Marel et Sahlmann 2016). Le modèle donne ces trois sens. Attention : le vecteur publié par Andrae et Jahnke pour Andromède est de signe opposé à la mesure de Gaia ; il n'est pas utilisé.
- Le Triangle a maintenant sa propre orbite, d'après son déplacement mesuré (van der Marel et al. 2019) : passage à 117 kpc d'Andromède dans 1 milliard d'années, puis éloignement. Le freinage par la matière noire n'est pas calculé : l'éloignement est probablement exagéré.
- Pas fait : la rotation des 943 galaxies photographiées (affichées seulement à ±20 millions d'années) et celle des galaxies montrées comme des points. Dans le catalogue des galaxies proches, 603 sur 869 ont une vitesse de rotation mesurée ; leur sens de rotation n'est dans aucun catalogue et devrait être tiré de l'enroulement des bras sur les photos.
- Le dessin des bras du Triangle reste un schéma : il tourne d'un bloc, comme celui d'Andromède.

## Dettes connues
- Tout est chargé d'un bloc. C'est l'objet de la mission 1.
- `pipeline/` n'est pas rejouable d'un seul geste.
- Les étoiles Gaia sans nom ne sont pas reliées aux exoplanètes.
- Les étoiles d'avant-plan restent collées sur les galaxies reconstruites.
- Certaines photos de galaxies ont des défauts d'image.

## Suite
- Mission 1 : la page sur Firebase, chargée par zone, avec les données actuelles. Détail dans `docs/mission-lot1.md`.
- Mission 2 : 100 puis 500 millions d'étoiles, une vingtaine de millions de galaxies, tous les astéroïdes. Les gros traitements devront tourner dans le nuage, par lots.
- Mission 3 : toutes les étoiles Gaia ayant une distance estimée, 10 000 photos de galaxies en haute définition, surfaces plus fines.

## Orbites des étoiles calculées pas à pas (S2, 11 novembre 2026)
- `app/src/26_orbits.js` : les 58 967 étoiles du catalogue principal et le Soleil sont intégrés pas à pas (vitesse de Verlet, pas de 1 Ma, sous-pas fixes pour les orbites qui plongent vers le bulbe) dans le modèle de Voie lactée de `20_physics.js` (bulbe de Hernquist, disque de Miyamoto-Nagai, halo NFW ; sans barre ni bras ; paramètres inspirés de MWPotential2014, Bovy 2015, recalés sur 230 km/s). Le calcul tourne dans un Web Worker ; points de contrôle tous les 100 Ma.
- Au-delà de 3 Ma, chaque étoile prend sa position calculée si le dernier résultat est à moins de 6 Ma de l'instant affiché (prolongement x + v·d + a·d²/2 : écart vu du Soleil de 26 pc pour 99 % des étoiles à 5,9 Ma). Sinon, et en attendant le calcul : épicycles, comme avant ; la fiche dit « calcul en cours ». Bascule avec écart (retour au calcul sous 3 Ma) pour éviter le scintillement.
- Le Soleil dans la galaxie (`sunGalAt`, vue d'ensemble, rencontre avec Andromède) est calculé dans la page même, à toute date, sans attendre.
- Les étoiles Gaia en flux gardent les épicycles ; leur fiche dit « orbite approchée ». Matière noire retirée : épicycles partout (le temps affiché n'y est plus le temps réel).
- Mesuré : épicycles contre calcul pas à pas, écart médian 150 pc à 50 Ma, 2,3 kpc à 1 Ga (`app/test/orbits_measure.js`). Tour du Soleil : 229 Ma (rayon guide 8,67 kpc). Énergie conservée à 0,01 % pour 99,9 % des étoiles sur 1 Ga. Tests : `app/test/orbits.test.js`.
- Pas vérifié : comparaison avec un logiciel de référence (galpy) ; fluidité sur téléphone (rendu logiciel seulement) ; le saut visible (environ 250 pc à +200 Ma) quand le calcul remplace l'approximation après un saut dans le temps.

## Couleur des galaxies lointaines (S3, 11 novembre 2026)
- Avant : les galaxies des relevés passaient du blanc bleuté à l'orange selon z par une rampe choisie à la main ; les quasars avaient une couleur fixe.
- Après : `pipeline/build_zcol.py` décale un vrai spectre au repos de (1+z) et l'intègre sur l'œil CIE 1931 : galaxies, modèle Sb de l'atlas Kinney-Calzetti (Kinney et al. 1996) ; quasars, première composante principale du modèle SDSS spDR2-029 (positive partout : la forme moyenne). Table `DATA.ZCOL` (`app/gen/data16.js`), lue par le shader `surv` (`zcol`) pour les galaxies embarquées et en flux. Fiche : ligne « Couleur ».
- Supposé, et dit dans la fiche : toutes les galaxies ont le spectre d'une spirale Sb (leur type n'est pas dans nos catalogues). Au-delà de z = 2,07 (galaxies) et 4,35 (quasars), le spectre manque dans le visible : couleur du bord.
- Pas appliqué : l'assombrissement de Tolman, (1+z)⁻⁴, ne concerne que les objets résolus ; les galaxies des relevés sont des points de taille fixe, et les galaxies photographiées sont à z < 0,03 (moins de 12 %). Pas pris en compte : l'absorption par le gaz intergalactique devant les quasars lointains (forêt Lyman-α) au-delà de ce que contient le spectre moyen [À vérifier].
- Incertain : vers z = 2, la couleur (rose-lavande) vient de la partie ultraviolette du modèle Sb, mesurée par IUE avec une grande incertitude [À vérifier].
- Tests : `app/test/zcol.test.js` (Hα et Lyα à leur longueur d'onde, vert des quasars vers z = 3,3, rougissement des galaxies, recherche du shader).

## Lumière déviée par les trous noirs (S6, 11 novembre 2026)
- `app/src/27_lens.js` : pour un trou noir sans rotation (Schwarzschild), chaque rayon de vue est suivi à rebours jusqu'à l'infini (équation de l'orbite des photons, intégrée numériquement). Table de 512 angles, espacés en log(ψ − ψc) (dense près du bord de l'ombre à toute distance), recalculée quand la distance change ; bord de l'ombre exact (b = √27 M), passé au shader.
- `40_render.js` (`R.lensUpdate`, passe finale `lensed`) : actif à moins de 10⁷ GM/c² de Sagittarius A* (4,3 millions de masses solaires, valeur de la page) ou de M87* (6,5 milliards, EHT 2019) ; au-delà, la déviation fait moins d'un pixel. Source dans l'image : l'image elle-même ; source hors de l'image : vue tout autour (cube 128 ou 256 pixels) sous 3000 GM/c² seulement, refaite quand la caméra ou l'échelle bougent, deux fois par seconde au plus quand la date défile. Sous 3,1 GM/c² : image coupée (hors du domaine du calcul).
- Dit à l'écran (ligne de provenance) et dans les fiches : calculée, sans rotation (non mesurée sûrement), sans disque (l'anneau de l'image EHT est la lumière du disque, absent ici), noms non déviés.
- Tests : `app/test/lens.test.js` (trajet droit sans masse ; champ faible conforme au développement publié au second ordre ; champ fort conforme à Bozza 2002 ; ombre trouvée par les rayons ; M87* avec la masse dynamique de Gebhardt 2011 : 40,3 microsecondes d'arc, anneau EHT 42 ± 3 ; table lue à mieux que 0,1 % ; direction de la source, y compris l'image venant de l'autre côté).
- Pas vérifié : la convention d'orientation du cube (uFlip) au-delà de l'essai visuel ; fluidité sur téléphone ; WebGL1 : lentille absente (non dit).

## Poussière mesurée en 3D (S5, 11 novembre 2026)
- Source : carte 3D d'Edenhofer et al. 2024 (A&A 685, A82), moyenne, jusqu'à 1,25 kpc ; fichier de 3,25 Go non versé (Zenodo 10.5281/zenodo.10658339), réduit par `pipeline/build_dust.py` (numpy, astropy, astropy-healpix) en `app/gen/data20.js` : 160 × 160 × 52 cases de 15,6 pc (coupée à 406 pc du plan), densité dA_V/ds codée en log sur un octet (1,8 Mo). Conversion de l'article : A_V = 2,8 × unité ZGR23. Bulle intérieure (< 68,8 pc) : moyenne intégrée publiée, que les auteurs jugent douteuse (annexe C ; effet ≈ 0,02 mag).
- `28_dust.js` : niveaux de finesse (cases de 15,6 à 125 pc, moyennes exactes), atlas pour la carte graphique (format rouge en WebGL2 : three 0.149 refuse LUMINANCE), et intégrale d'un trajet sur 64 points au niveau dont la case vaut le pas. Caméra-étoile et Soleil-étoile partagent la même grille ancrée sur l'étoile (`dustPair`) : pas de saut quand la caméra rejoint le Soleil. Le même code produit le GLSL du shader des étoiles (`dustGlsl`).
- Page : l'éclat mesuré depuis la Terre contient déjà la poussière Soleil-étoile ; le shader la remplace par la poussière caméra-étoile (A_V pour les magnitudes V, A_G = 0,79 A_V pour Gaia), rougissement Cardelli et al. 1989 (A_R/A_V = 0,748, A_B/A_V = 1,324). Actif entre 3 et 60 000 années-lumière du Soleil. Fiche : « Poussière devant elle » en « N fois moins lumineuse ». Ligne de provenance : « Étoiles assombries par la poussière mesurée ».
- Vérifié (`app/test/dust.test.js`) : Taureau au plus dense à 148 pc (126–165, Zucker 2019, Galli 2019), Orion A à 422 pc (390–470, Großschedl 2018), pôles A_V ≈ 0,04 mag ; 1000 trajets au hasard contre une intégration au pas de 1 pc : médiane 0,014 mag, 99 % sous 0,5 mag (limite assumée de 64 points) ; allumage à 3 années-lumière : saut sous 0,13 mag pour 99 % des étoiles. À l'écran (`app/test/dust_screen.py`) : vu de 790 années-lumière, 9 étoiles sur 10 placées derrière un nuage sont plus faibles avec la poussière, sans erreur WebGL.
- Écart au 99ᵉ centile : 0,25 mag près du Soleil, jusqu'à environ 0,7 mag quand la caméra est à 1,5 kpc ou plus (revue indépendante, 3000 trajets par position).
- Coût : jusqu'à 2 × 66 lectures de texture par étoile (sautées pour les étoiles à plus de 3 magnitudes sous la coupure) ; en rendu logiciel, images/s de 11–20 à 9–10 avec la poussière (59 000 étoiles). Étoiles Gaia en flux : non mesuré (millions de points, à surveiller sur téléphone).
- Pas fait : les nuages eux-mêmes ne brillent pas (pas de lumière diffusée ni d'émission) ; fond (Voie lactée en points, panorama) non assombri ; au-delà de 1,25 kpc ou de 406 pc du plan : poussière inconnue ici.

## Vue « telle que la lumière nous arrive » (S7, 12 novembre 2026)
- Case dans le panneau Cosmologie (`c-lc`). Les galaxies et quasars des relevés (embarqués et en flux) sont placés à la distance qu'ils avaient quand ils ont émis la lumière reçue aujourd'hui : a(émission) × χ = χ / (1 + z), la distance angulaire. Calcul : `app/src/29_cone.js` (`surveyLutOf`, même table que la vue normale, multipliée par a). Fiche : « Distance quand sa lumière est partie » ; la vitesse d'éloignement reste celle d'aujourd'hui. Ligne de provenance qui le dit.
- Vérifié (`app/test/cone.test.js`) contre astropy (mêmes paramètres que la page) : écart < 0,5 % de z = 0,1 à 3 ; distance la plus grande à z = 1,59 (1794 Mpc), au-delà les galaxies reviennent plus près.
- Pas changé, et dit dans la ligne de provenance : noms d'amas lointains (écart jusqu'à 7 %, Couronne boréale), fond diffus et horizons restent à leur place d'aujourd'hui ; toile simulée non déplacée. Galaxies proches et Groupe local inchangés (écart au plus 0,6 %, non dit). La vue ne s'applique qu'à moins de 50 millions d'années d'aujourd'hui (au-delà, la ligne de provenance le dit et les galaxies reprennent leur place).

## Appli PC native — Phases 1 et 2 : fluidité 60 images/s et lentille gravitationnelle (30 nov. – 2 déc. 2026)

- **Cadence RTX 5080 (fenêtre cachée `1600×900`, carte libre)** `[Mesuré]` :
  - Phase 1 (référence `30/11`) : pires médianes `23,21 ms` (`0 aj.`, `10⁴ al`), `24,07 ms` (`+1 Ma`, `10⁴ al`), `17,01 ms` (`+4 Ga`, `10⁵ al`), et `23,68 ms` actif / `18,49 ms` arrêté à `100 Ma/s`.
  - Phase 2a + finalisation (`02/12`, `kFrames = 2`, `gaia_points.comp` actif hors mode léger, lissage continu de `fluxMin`, repli des sous-nuages lointains, lecture d'avance alternée `filmTurn`, `GalaxyShapes::prepare` en une passe, `drawLabels` sans allocation, cache `galIndices_`) : **toutes les 64 vues du balayage** (`worst_med = 13,65 ms`, `worst_p95 = 14,01 ms`), **temps rapide `100 Ma/s`** (actif `8,89 ms` médiane / `15,21 ms` p95 ; arrêté `5,53 ms` médiane / `5,70 ms` p95), et **lentille active** (Soleil `6,71 ms` médiane / `7,35 ms` p95 ; Sgr A* `5,96 ms` médiane / `6,56 ms` p95) sont `≤ 16,67 ms` en médiane et au 95ᵉ centile (tableau complet dans `docs/cadence.md`).
  - Qualité visuelle : captures comparatives avant/après vérifiées (aucune perte structurelle ; note `+4 Ga` : Phase 1 rendue sur Film v2 avec ancres vs Finale sur Film v3 sans ancres — voir `docs/cadence.md`) ; mécanisme de pause GPU (`C:/tmp/natif/pause_carte.txt`, `carte_partagee.h`, `mesure_cadence.sh`, `pipeline/fusion/carte.py`) vérifié opérationnel `[Mesuré]`.
- **Déviation gravitationnelle de la lumière et trous noirs (`natif/`)** `[Certain]` :
  - Portage depuis `etoiles-vie` (`c877e36`) de `natif/src/deviation.h`, `natif/src/lentille.h`, `natif/shaders/lentille.frag` et `natif/src/essai_lentille.cpp` dans `namespace univers`, intégré à `fenetre.cpp` (`LensPass`, `screenLens`, `PoseAuto`, remplissage parallèle `fillTable`).
  - `trous_noirs.h` unifié avec `trous_noirs_catalogue.h` : les 295 entrées (278 trous noirs supermassifs préférés) de `trous_noirs.tsv` sont conservées, et les 4 trous noirs stellaires mesurés (`Gaia BH1`, `Gaia BH2`, `Gaia BH3`, `Cygnus X-1`, `Kind::Hole`) sont cherchables avec fiche sourcée conforme à la règle de vérité (masse mesurée avec incertitude, $r_s$ calculé en relativité générale, `apparentMag = 99.0`, mention explicite de compagnon/disque non modélisés).
  - Preuves visuelles capturées pour Soleil (`2e-4 al`, `0,5°`), Sgr A* (`5,37e-5 al`, `60°` — l'écrêtage écran `[0,1]` de `lentille.frag:50-52`, repris à l'identique de `c877e36`, forme un ovale noir vertical `~77×92 px` autour de l'anneau circulaire de `~50 px`) et M87* (`0,0812 al`, `60°`).
- **Contrôles, installation et sécurité Vulkan** `[Mesuré]` :
  - 38 shaders SPIR-V validés (`glslang -V`, 0 erreur), `natif/controle.sh` (20 essais dont `essai_vulkan`, `essai_lentille`, `essai_film_v3` à `1e-9` et `essai_continuite` à `29 ≤ 29`) `PASSE`, Web (`app/build.py`, 26 `.test.js`, contrôle R7) `26/26`, pipeline (`test_hardening_tier5.py` `8/8` sur arbre propre post-commit, `test_build_gw.py`) `OK`.
  - Validations Vulkan séquentielles (`--validation` sur vue normale, lentille Sgr A*, mode léger, `100 Ma/s` et `essai_vulkan`, plus `--validation-gpu` sur vue normale et lentille Sgr A*) : `0` erreur (code `0`).
  - Réinstallation dans `c:\dev\univers\donnees\pc\` via `natif/installer.ps1` (`UniversPC.exe`, `univers.exe`, `38` shaders `.spv` actifs à jour + `2` anciens `galaxie_image.{frag,vert}.spv` conservés pour préserver les `256` liens physiques NTFS, contrôle `--validation` post-installation `0` erreur).

## Appli PC native & Science — Phase 3 : Kuiper, Science 2025–2026, Kerr & Gaia DR4 (2 déc. 2026)

- **Lot 1 — Visibilité Système solaire & précision horaire (`natif/` + `pipeline/natif/`)** `[Certain]` :
  - Mode **« Ceintures repères »** (*repère amplifié*, activé par défaut, basculable vers *lumière réelle pure* dans l'onglet Réglages ou `UNIVERS_CEINTURES=reelle`) dans `asteroides.vert` / `asteroides.h` / `interface_panneau.h` : rend visibles en **1 seul draw call GPU** la ceinture de Kuiper (`30–55 UA`), le disque épars (`≥ 55 UA`), les Centaures, les Troyens de Jupiter, la ceinture principale et les comètes sans neige autour de la Terre, avec solveur conique complet (`e < 1`, parabole Barker `1 ≤ e < 1,0001`, hyperbole `e ≥ 1,0001`).
  - Comètes & sondes (`asteroides_jpl.py`, `sondes.py`, `lunes_toutes.py`) : conservation de la magnitude `M1` des comètes, support des orbites ouvertes `e ≥ 1` (`1I/'Oumuamua`, `2I/Borisov`, `3I/ATLAS`) dans `UNIVAST1`, ajout du survol d'Arrokoth (`486958`, 01/01/2019) pour New Horizons, correction regex `Daphnis` et diagnostic des 24 lunes manquantes.
  - Pluton & 437 lunes (`points_planetes.h`, `spheres.h`) : `kMax` relevé `32 → 512`, photométrie de secours depuis `radiusKm` (*albédo supposé `0,15`*) et sphère éclairée par le Soleil en teinte neutre (*surface non cartographiée*) pour Pluton et les lunes sans texture.
  - Continuité `TDB-UTC` (`69,184 s`) corrigée dans `simulation.h` (`jdTdbOf`) et `fenetre.cpp` (`essai_continuite` : `29 → 28` cassures, `CASSURES_MAX=28`).
- **Lots 2 & 3 — Corrections scientifiques & Science 2025–2026** `[Certain]` :
  - 2 bugs Gaia préexistants corrigés (`voie_lactee.py` bras `3-kpc`, `test_gaia_unitaire.py` à `100 %` vert).
  - Cosmologie strictement plate (`Ω_k = 0`) par défaut (`cosmologie.h`, `constantes_univers.h`, `univers.json`), garde-fou CPL futur `a > 1`, préréglages **Planck 2018**, **DESI DR2 + CMB + SN** (`w0 = -0,80, wa = -0,72`, *~3σ*), **SH0ES** (`73,04`) et **ACT DR6 + Planck + DESI** (`68,43`) dans `interface_bas.h` et `interface_panneau.h` ; `np.trapz → np.trapezoid` dans `proton_pdf.py`.
  - Remplacement de Yahil (1977) par le dipôle **CMB Planck 2018** (`369,82 km/s`, `l=264,021°, b=48,253°`) dans `galaxies_complet.py` & `build_openngc.py` ; harmonisation $H_0$ CF4 (`74,6 → 67,4`) dans `galaxies_cf4.py`.
  - Fiches enrichies : note sourcée **Sawala et al. (2025, Nature Astronomy)** sur la probabilité de fusion Voie lactée–M31, vitesses radiales manquantes explicitement affichées, **19** trous noirs stellaires **BlackCAT / Gaia DR3** (`trous_noirs_catalogue.h`) + chargement automatique au démarrage de `donnees/pc/gaia_dr4_bh.tsv` (**23 nouveaux trous noirs confirmés Gaia DR4 `BH4–BH26`**), **42** rencontres d'étoiles frôleuses (`etoiles_froleuses.h`, Bailer-Jones 2022 + Scholz).
- **Lot 4 — Trous noirs de Kerr, disque Doppler EHT, profondeur & ciel complet (`deviation.h`, `lentille.h`, `lentille.frag`, `trous_noirs.h`, `essai_lentille.cpp`)** `[Certain]` :
  - Contour critique exact de Bardeen (1973), frame dragging, constante IAU 2015 B3 unifiée (`1476,6250 m`), anneau/disque relativiste Doppler-beamé EHT sous `100 r_s` (`M87*`, `Sgr A*`, `Cygnus X-1` ; Schwarzschild exact `a* = 0` si spin non contraint), test de profondeur optionnel, et panorama tout-ciel mesuré d'`etoiles.bin` (`lens.buildSkyFallback`) éliminant l'ovale noir en fort champ.
- **Lot 5 — Gaia DR4 (sortie 02/12/2026) & Audit scientifique écrit** `[Certain]` :
  - `pipeline/natif/gaia_dr4_cdn.py` + `test_gaia_dr4.py` (`8/8` OK) : multi-miroirs VOParquet/ECSV, SHA256/MD5, garde-fou `150 Go` libres, pause `pause_carte.txt`, avancement atomique.
  - Sonde réelle ESA CDN77 (`02/12/2026`, `HTTP 200`) : `GaiaSource` (`2 813` VOParquet, `586 Go SI`), `GaiaSourceWithRv` (`84,3 M` RV, `29 Go SI`), et téléchargement vérifié par MD5 (`38401062fc88d2c86e4fcab2903b56be`) des **26 trous noirs dormants confirmés `Gaia BH1–BH26`** (`donnees/raw/gaia_dr4_bh.json`, `donnees/pc/gaia_dr4_bh.tsv`, dont `Gaia BH21` à `199,3 pc` et `Gaia BH15` à `37,40 M☉`).
  - Rédaction de `docs/AUDIT_SCIENTIFIQUE_2026.md`, `docs/superpowers/plans/2026-12-02-phase3-science-kuiper.md` et actualisation de `docs/completude.md`.
- **Validations, cadence 60 ips, preuves visuelles & installation PC** `[Mesuré]` :
  - **Sans GPU** : `38/38` shaders `glslang -V` (`0` erreur), `app/build.py` + `26/26` `.test.js` + R7 (`0 FATE_P`), `test_gaia_unitaire.py` `100 %`, `test_science_phase3.py` `100 %`, `test_solaire_phase3.py` `5/5`, `test_gaia_dr4.py` `8/8`, `test_hardening_tier5.py` `8/8`, build Release `121/121` (`0` erreur).
  - **RTX 5080 (seul sur la carte, fenêtre cachée `1600×900`)** : `natif/controle.sh` **`20/20 PASSE`** (`28` cassures `≤ 28`, `essai_lentille` `14/14`) ; **10/10** validations Vulkan (`--validation` et `--validation-gpu` sur Terre, Kuiper, Pluton, Saturne/lunes, Sgr A* Kerr, M87* Kerr) à **`0` erreur (code `0`)** ; cadence **`64/64` vues `≤ 14,0 ms`** méd/p95, Kuiper `9,2 ms` (p95 `10,4 ms`), Sgr A* Kerr `6,3 ms` (p95 `8,6 ms`), M87* Kerr `6,0 ms` (p95 `7,7 ms`), A/B `100 Ma/s` sans régression (`12,54 ms` vs `12,78 ms` Phase 2, GPU `8,52 ms`).
  - **Captures visuelles vérifiées (`captures/phase3_*.png`)** : `phase3_kuiper_45ua.png`, `phase3_kuiper_120ua.png`, `phase3_kuiper_reelle_120ua.png`, `phase3_terre_zero_neige.png`, `phase3_pluton_lunes.png`, `phase3_saturne_lunes.png`, `phase3_sgra_kerr.png`, `phase3_m87_kerr.png`.
  - **Installation PC** : `pwsh natif/installer.ps1 -Build C:\tmp\natif\build-phase3` réussi ; les **256 liens physiques NTFS** de `donnees/pc/` sont intacts.

## Appli PC native, Arbitrage GIZMO, Colab & Film 20M — Phase 4 (2 déc. 2026)

- **Lot 4B — Raccord du passé cosmologique contraint (`−13,2 Ga → −1,0 Ga`) dans l'appli PC** `[Certain]` :
  - `natif/src/passe_contraint.h` + `natif/src/essai_passe_contraint.cpp` (`6/6 PASSE`, câblé dans `CMakeLists.txt`, `controle.sh`, `.github/workflows/controles.yml`) : lecture autonome de `histoire_paire_fin_v17.json` (`30` instantanés `−13,2456 → 0,0 Ga`, installé dans `donnees/pc/` par `installer.ps1`), interpolation continue et raccord `0,00e+00 kpc` à `−1,0 Ga` avec les centres de référence.
  - Intégration dans `simulation.h` (`minYears()` étendu à `−13,2456 Ga`, figement O(1) de `sunShift()` sous `−1 Ga`, position raccordée de M31), `interface_fiche.h` et `interface_panneau.h` (section **Passé contraint** affichée en tête de l'onglet *Univers* quand `years < -1 Ga`, accès rapide `−13,2 / −6 / −3 / −1 Ga`, courbes de séparation VL–M31 et croissance des halos `×522`, statut explicite **« Modèle contraint (HESTIA/CLUES, matière noire seule — un passé possible) »** et écart connu `v17` à `z = 0`).
- **Lot 4C — Arbitrage hydrodynamique `GazThermique` vs `GIZMO` (WSL2 CPU) & durcissement physique** `[Certain]` :
  - `pipeline/arbitres/wsl/gizmo_vs_gaz_thermique.sh` + `pipeline/arbitres/comparer_gizmo_gaz.py` + `docs/arbitrage-gaz-gizmo.md` : comparaison réelle sur CI identiques (`2 048 + 2 048` part., `50 Ma`) face à `GIZMO` (MFM + `COOLING` + `GALSF`, WSL2) — profil $\Sigma(R)$ en accord à `±3,3 %`, $v_\phi(R)$ `< 1 %` pour `R > 2 kpc`, $T_{\rm med} = 10\,784\text{ K}$ vs `9 986 K`, $M_\star = 2{,}25\,\%$ (sans SN) / `1,61 %` (avec SN) vs `3,17 %` GIZMO (sans EOS/SN), conservation adiabatique Monaghan `0,010 %` sur `20 Ma`.
  - `pipeline/fusion/stabilite_tir.py` : terme d'énergie noire $a_\Lambda = K_\Lambda(x - x_{\rm cm})$ ajouté depuis `univers.json` (option `--sans-lambda`).
  - `pipeline/contraint/` (`cosmo_lineaire.py`, `exporter_genetic.py`, `cf4_wiener.py`, `test_cosmo_lineaire.py` `10/10`) : rayonnement $\Omega_r$ dans la croissance linéaire ($+1,92\,\%$ à $z=99$), support CAMB avec avertissement explicite sur repli Eisenstein-Hu (`~5 %`), biais de Malmquist sélectionnable (`aucun`/`lognormal`/`homogene`).
- **Lot 4A-prep — Durcissement reprise Film 20M (`vingt-fin`) & Kit Colab 20M/50M** `[Certain]` :
  - Audit du crash pilote `nvlddmkm` du `28/11` et vérification de `C:\tmp\natif\vingt-fin\film\reprise.npz` (`2,30 Go`, `t = +6,074 Ga`, `28 100 041` particules, `0` non-fini).
  - `pipeline/fusion/carte.py` durci : seuil `1 500 Mo` par processus autre + plafond agrégé `5 500 Mo` + marge VRAM libre `1 500 Mo` + seuil `25 %` par processus (`pmon`) + détection jeux Windows + libération explicite des pools CuPy (`free_all_blocks()`) + `errors='replace'`.
  - `pipeline/fusion/reprendre_vingt_fin.ps1` (`-Verifier`, `-Lancer`, `-Basculer`, `-Pause`, `-Reprendre`), `pipeline/fusion/lancer_colab.sh`, `pipeline/fusion/univers_colab_20m_50m.ipynb`, `docs/chaine-resolution.md`, `docs/AUDIT_SCIENTIFIQUE_2026.md` et `pipeline/fusion/test_reprise_colab.py` (`7/7`).
- **Validations, cadence, captures & installation Phase 4** `[Mesuré]` :
  - **Sans GPU** : `8/8` suites Python (`test_gaia_unitaire`, `test_gaia_dr4` `8/8`, `test_science_phase3`, `test_solaire_phase3` `5/5`, `test_cosmo_lineaire` `10/10`, `test_phase4_physique` `14/14`, `test_reprise_colab` `7/7`, `test_hardening_tier5` `8/8`), `38/38` shaders `glslang -V`, Web `app/build.py` + `26/26` `.test.js` + R7, build Release `C:\tmp\natif\build-phase4` `123/123` (`0` erreur).
  - **RTX 5080 (fenêtre cachée `1600×900`)** : `natif/controle.sh` **`21/21 PASSE`** (`passe_contraint` OK, `continuite` `28 ≤ 28`) ; **5/5** validations Vulkan (`--validation` et `--validation-gpu` avec `VK_LAYER_GPUAV_MAX_INDICES_COUNT=65536` sur passé contraint `−6 Ga`/`−13,2 Ga`, Terre et Sgr A* Kerr) + post-install **`0` erreur (code `0`)** ; cadence passé contraint `−6 Ga` **`12,1 ms`** méd. / `14,2 ms` p95 (`83 im/s`), `−13,2 Ga` **`14,0 ms`** méd. / `15,8 ms` p95 (`72 im/s`).
  - **Captures (`captures/phase4_passe_contraint_*.png`)** : `phase4_passe_contraint_6ga.png` et `phase4_passe_contraint_13ga_fiche.png`.
  - **Installation PC** : `pwsh natif/installer.ps1 -Build C:\tmp\natif\build-phase4` réussi (`257` liens physiques NTFS : les `256` existants + `histoire_paire_fin_v17.json`).

## Web / Téléphone 2026 & Stack Firebase Privé — Phase 5 (2 déc. 2026, 100 % CPU / 0 GPU)

- **Lot 5A — Physique & Science 2026 côté Web (`app/src/20_physics.js`, `25_future.js`, `27_lens.js`, `app/test/phase5_science.test.js`)** `[Certain]` :
  - Cosmologie CPL $w(a) = w_0 + w_a(1 - a)$ alignée sur `natif/src/cosmologie.h` (raccord $C^1$ à $a = 1$, avertissement futur $a > 1$), platitude stricte $\Omega_k = 0$ pour `PLANCK` et les 4 préréglages `COSMO_PRESETS` (**Planck 2018**, **DESI DR2** $w_0=-0,80, w_a=-0,72$, **SH0ES** $H_0=73,04$, **ACT DR6 + Planck + DESI** $H_0=68,43$), et calcul dynamique `horizonExitGyr(C, distMpc)` (`+100,3 Ga` pour la Vierge sous Planck 2018, cohérent Krauss & Scherrer 2007 ~100 Ga).
  - Exposition de `SAWALA_2025` (~50 % de probabilité de fusion sur 10 Ga, `< 2 %` sous 5 Ga, rôle LMC/M33), `PASSE_CONTRAINT_V17` (12 points clés `−13,25 → 0 Ga`, modèle HESTIA/CLUES) et du contour critique exact de Kerr (Bardeen 1973 : `kerrShadowRadius`, `kerrShadowBounds`, `KERR_OBJECTS` M87*/Sgr A*/Cyg X-1).
- **Lot 5B — Ergonomie Mobile/Téléphone, Accessibilité & UI Web 2026 (`app/src/index.html`, `40_render.js`, `60_app.js`, `app/test/test_mobile_ui.py`)** `[Certain]` :
  - Ergonomie mobile (`390×844` et `412×915`) : `viewport-fit=cover`, `env(safe-area-inset-*)`, cibles tactiles `≥ 44 px`, défilement tactile fluide, `@media (prefers-reduced-motion: reduce)`, palette daltonisme-safe **Okabe-Ito** et contrastes WCAG AA (`16,7:1` sombre, `14,1:1` clair), barre du bas `7 %` au repos, **0 chevauchement**.
  - UI science 2026 : curseur $w_a$ CPL (`#s-wa`) + `COSMO_PRESETS` + avertissement $a > 1$, sortie d'horizon dynamique (remplace l'ancien `+60 Ga` codé en dur), note **Sawala 2025** & encadré **Passé contraint HESTIA/CLUES** (*modèle*), option **Ceintures repères** (*repère amplifié* pour ceinture principale & Kuiper), et les **26 trous noirs dormants confirmés Gaia DR4 (`Gaia BH1–BH26`)** en 3D, recherche et fiches (valeurs réelles de `donnees/pc/gaia_dr4_bh.tsv`).
- **Lot 5C — Stack Firebase Privé prêt à déployer (`app/build.py --firebase`, `infra/`, `.github/workflows/deployer.yml`, `docs/GUIDE_DEPLOIEMENT_FIREBASE.md`, `docs/gestes-marc.md`)** `[Certain]` :
  - `python app/build.py --firebase` génère `web/` (gitignoré : `app.html`, `index.html` portail Auth Google v10 + SHA-256 email, `manifest.json` PWA installable) ; `infra/firebase.json` (`public: "web"`, `X-Robots-Tag: noindex`), `infra/storage.rules.tpl` (`email_verified == true`, `allow write: if false`), `infra/cors.json` (`Range`).
  - Workflow `.github/workflows/deployer.yml` déclenché **exclusivement sur `workflow_dispatch`** (zéro coût sans action manuelle de Marc, zéro secret/email dans le dépôt, nettoyage `if: always()`).
- **Contrôles 100 % CPU (0 GPU) & suivi du film 20 M** `[Mesuré]` :
  - `python app/build.py` + `--firebase` OK (`dist/index.html` `16 289 ko`) ; **27/27** `app/test/*.test.js` PASSE ; R7 (`0 FATE_P`) & `0` commentaire `//` en milieu de ligne ; `infra/test_firebase_config.py` **8/8 OK** ; `app/test/test_mobile_ui.py` (Playwright SwiftShader CPU, Desktop `1280×720` + Mobile `390×844` / `412×915` sombre & clair) **PASSE** (`0` erreur, `0` chevauchement, captures `captures/phase5_*.png`) ; **8/8 suites Python** de non-régression OK.
  - **Suivi lecture seule film 20 M (`C:\tmp\natif\vingt-fin`, PID veilleur `11588`)** : a franchi **`+6,088 Ga`** (dépassant l'ancien point de crash `+6,082 Ga` du 28/11) avec conservation d'énergie stable (`corrigée -0,314 %`), `avancement/groupe_local.txt` à jour (`14:33:07`, `+6,09 Ga`), RTX 5080 à `98 %` (`15 614 / 16 303 MiB`, `47,0 °C`, `118 W`), et retrait/reprise automatique code 3 validé en conditions réelles.

## Pause Automatique Jeu, Durabilité, Tableau de Santé & Mise en ligne Firebase Privée (2 déc. 2026)

- **Mise en ligne Firebase Hosting privé (formule Spark 0 $)** `[Certain]` :
  - Projet dédié **`univers-sim-perso`** (`Univers`, appli Web `1:1063081999296:web:d6637f3154572e2c3d2625`), déployé exclusivement sur **Firebase Hosting** (`--only hosting`, gratuit Spark, sans toucher aux autres projets Firebase).
  - URL en ligne vérifiée **`https://univers-sim-perso.web.app`** : `GET /`, `/manifest.json`, `/firebase-config.js` (empreinte SHA-256 uniquement, aucun e-mail en clair ni secret dans le dépôt) et `/app.html` répondent **`HTTP 200`** avec `X-Robots-Tag: noindex, nofollow`. Activation initiale du fournisseur *Google Sign-In* en 1 clic : `https://console.firebase.google.com/project/univers-sim-perso/authentication/providers`.
- **Pause automatique jeu/GPU & durabilité des calculs (`pipeline/fusion/gardien_univers.ps1`, `carte.py`, `rencontre.py`, `reprendre_vingt_fin.ps1`, `test_durabilite_pause.py`)** `[Certain]` :
  - `gardien_univers.ps1` : détection multi-signaux toutes les `5 s` sans fenêtre (`Win32_Process.Create`, journal rotatif `5 Mo`) — plein écran D3D/Vulkan (`SHQueryUserNotificationState` filtré contre l'écran verrouillé et Lively Wallpaper), jeux / montage vidéo / 3D / `UniversPC.exe`, RTX 5080 `> 83 °C`, disque `C:` `< 80 Go`, `pmon > 25 %` ; hystérésis calme `120 s` ; distinction stricte `auto:` vs pause manuelle (jamais retirée par le gardien).
  - Tâche planifiée utilisateur **`Univers-Gardien-GPU`** (ouverture de session, sans droits admin) et raccourci Bureau **`Pause-Reprise Univers.lnk`** installés ; gardien démarré en arrière-plan sans perturber le film 20 M.
  - `rencontre.py` : sauvegarde tournante atomique `reprise.prev.npz` (lien physique NTFS + `.tmp` → `os.replace`) et bascule automatique en cas de `reprise.npz` corrompu ; `reprendre_vingt_fin.ps1` : backoff exponentiel anti-boucle (max 5 crashs hors code 3) et rotation des journaux (`50 Mo` / `5 Mo`).
- **Tableau de bord de santé & Mode d'emploi (`pipeline/sante_univers.py`, `test_sante_univers.py`, `docs/MODE_EMPLOI.md`)** `[Certain]` :
  - `python pipeline/sante_univers.py` (`--json`, `--strict`, `< 0,3 s`, 100 % lecture seule, 0 GPU) contrôle les **6 étages** (Git, Appli PC / 257 liens NTFS / 26 BH DR4, Film 20 M / intégrité ZIP `reprise.npz`, Gaia DR4 & stockage, Web & Firebase / 0 secret, Sécurité GPU & pause).
  - `docs/MODE_EMPLOI.md` rédigé en français simple avec toutes les commandes, raccourcis et l'URL `https://univers-sim-perso.web.app`.
  - Validations 100 % CPU : `test_durabilite_pause.py` (`4/4`), `test_reprise_colab.py` (`7/7`), `test_sante_univers.py` (`7/7`), `infra/test_firebase_config.py` (`8/8`), `27/27` `app/test/*.test.js`, et 7/7 suites Python de non-régression OK.

## Refonte visuelle Web/Mobile & Domaine personnalisé `univers.hubperso.com` (2 déc. 2026, 0 GPU)

- **Interface Web/Mobile « plus utilisable, plus belle, moins grosse » (`app/src/index.html`, `app/src/60_app.js`, `app/test/test_mobile_ui.py`)** `[Certain]` :
  - Pilules flottantes fines en verre dépoli (`backdrop-filter: blur(14px) saturate(135%)`), tiroirs fins (`290 px`) avec accordéons `<details>`, fermeture au clic extérieur (`light-dismiss`) ou `Échap`, **Mode cinéma** (`H` / bouton plein écran), bascule thème `#b-theme` anti-FOUC, fiche objet compacte 2 lignes + badge Okabe-Ito + `Détails (+N)`, et **10 destinations phares en 1 clic** dans « Aller à… ».
  - Métriques mesurées sous Playwright CPU SwiftShader (`test_mobile_ui.py` + `ui_chevauchement.py phone desk` : **0 erreur, 0 chevauchement 13/13**) : Desktop `1280×720` **HUD `5,2 %`** (**`94,8 %`** d'univers 3D libre, barre temps `5,6 %`) ; Mobile `390×844` **HUD `9,7 %`** (**`90,3 %`** libre, barre `5,9 %`, cibles `≥ 44 px`, contraste `16,9:1` sombre / `12,6:1` clair) ; Mobile `412×915` **HUD `8,4 %`** (**`91,6 %`** libre).
- **Domaine personnalisé `https://univers.hubperso.com` & portail affiné (`infra/web_auth_gate.html`, `infra/cors.json`, `docs/GUIDE_DEPLOIEMENT_FIREBASE.md`, `docs/MODE_EMPLOI.md`)** `[Certain]` :
  - Enregistré sur Firebase Hosting (`univers-sim-perso`) + DNS Cloudflare (`CNAME univers.hubperso.com → univers-sim-perso.web.app` + `TXT _acme-challenge`, `proxied: false`), certificat TLS actif.
  - Redéploiement Hosting Spark (0 $) vérifié en direct : `https://univers.hubperso.com` et `https://univers-sim-perso.web.app` répondent **`HTTP 200`** sur `/`, `/manifest.json`, `/firebase-config.js` (SHA-256 uniquement) et `/app.html` (`16 689 494 o`) avec `X-Robots-Tag: noindex, nofollow`.
  - Portail cosmique minimaliste (`max-width: 332 px`, bouton déconnexion discret `30×30`). Seule étape console restante pour Marc : activer **Google Sign-In** et ajouter `univers.hubperso.com` aux **Domaines autorisés** dans Firebase Authentication (`univers-sim-perso`).

## Diffusion live de l'appli PC sur `https://univers.hubperso.com`, Refonte ImGui & Coordination `auto:web-live` (2 déc. 2026)

- **Retrait de l'ancien site Web Three.js et passage à la vraie appli PC en direct** `[Certain]` :
  - À la demande de Marc, l'ancien site Web Three.js sur Firebase Hosting (`univers-sim-perso`) a été désactivé (`firebase hosting:disable --force`) afin que **`https://univers.hubperso.com`** diffuse uniquement la **vraie application scientifique PC (`UniversPC.exe` sur la RTX 5080)** via **Cloudflare Tunnel (`univers-pc`) + Cloudflare Access (« Moi uniquement », 0 $, zéro clic Firebase)**.
  - **Refonte ImGui de `UniversPC.exe` + mode `--flux-web <port>`** (`natif/src/flux_web.h`, `interface_*.h`, `fenetre.cpp`) : `≥ 90 %` d'écran libre au repos (pilules fines, barre de temps flottante compacte, panneau `300 px` avec sections repliables, fiche compacte avec badge Okabe-Ito, **Mode cinéma `H`**, **10 destinations phares en 1 clic**) et diffusion loopback JPEG/JSON en fenêtre cachée (`SW_HIDE`, pilotage souris, clavier, tactile `orbit`/`zoom`, `goto`, `action`, `resize`).
  - **Pont Web basse latence & client tactile (`pipeline/web_bridge/`)** : `serveur_univers.py` (WebSocket RFC 6455 stdlib, `GET /`, `/manifest.json`, `/health`, `/ws`), `client.html` (plein écran `100dvh`, contrôles desktop & tactiles téléphone avec pilule repliable), `lancer_tunnel_univers.ps1` (tâche utilisateur `Univers-Web-Bridge`, token lu hors Git dans `C:\Users\marcr\.cloudflared\univers-pc.token`). Démarrage à la demande (**0 % GPU au repos**) et arrêt propre après `30 s` d'inactivité.
- **Coordination auto-pause `auto:web-live`, Santé globale & Mode d'emploi unifié (`carte.py`, `gardien_univers.ps1`, `sante_univers.py`, `test_sante_univers.py`, `docs/MODE_EMPLOI.md`)** `[Certain]` :
  - `carte.py` : `lever_pause(..., prefixe_auto='auto:', exclure_prefixes_auto=())` et `poser_pause(..., proteger_prefixes_auto=())` permettent au gardien et au pont web (`auto:web-live`) de ne lever chacun que leur propre pause auto sans jamais toucher une pause manuelle ni marcher sur la pause de l'autre.
  - `gardien_univers.ps1` : ne recouvre ni ne retire `auto:web-live` tant que `serveur_univers.py` est actif (vérification `/health` + PID + processus), avec nettoyage de sécurité uniquement si `serveur_univers.py` meurt brutalement depuis `> 120 s` (`-WebOrphelinSecondes`) sans autre activité GPU.
  - `pipeline/sante_univers.py` : étage 5 (*Web / Mobile & Accès à distance*) actualisé pour contrôler `pipeline/web_bridge/` (`serveur_univers.py`, `client.html`, `lancer_tunnel_univers.ps1`), l'état en direct de `http://127.0.0.1:8765/health`, la présence active de `cloudflared` et l'absence de tout secret/token Cloudflare ou e-mail personnel dans le dépôt (`test_sante_univers.py` étendu en conséquence).
  - `docs/MODE_EMPLOI.md` unifié : documente l'interface PC affinée (mode cinéma `H`, pilules fines, fiche compacte, 10 destinations), l'accès live `https://univers.hubperso.com` (démarrage à la demande, contrôles tactiles téléphone, reprise auto du film 20 M) et la coordination `auto:web-live`.

## Gaia DR4 complet (Paliers 1–2 intégrés + Streaming Palier 3 actif, 2 déc. 2026)

- **Paliers 1 & 2 téléchargés et vérifiés MD5 (`pipeline/natif/gaia_dr4_paliers.py`, `gaia_dr4_extraire_paliers.py`)** `[Certain]` :
  - **Palier 1 (`14` jeux, `~1,19 Go`)** : `NearestStarsDynamics` (`1 077`), `BrightSourceAstrometry` (`49`), `GaiaExoplanetCandidates` (`9 595` bruts → `925` confirmés, `8 667` candidats, `3` SPURIOUS écartés), `M31M33Members` (`147 252` : `46 026` M31, `27 577` M33 à `p > 0,5`), `TotalGalacticExtinctionMapOpt` (`3 145 728` cellules HEALPix), `GravLensCombination` (`4 016 822`) + `GravLensRedshift` (`6 109 832` → `3 000` top exportés), `NssMasses` (`4 323 300`), `NssMultipleOrbits` (`16 681`), `VariCompactCompanion` (`6 224` → `1 500` exportés), `VariPlanetaryTransit` (`1 007`), `AstrometricSatelliteDetections` (`1 200`), `AstrometricSatellitePhysModel` (`719`), `SsoSource` (`436 551`) + `gaia_dr4_bh.tsv` (`26` BHs).
  - **Palier 2 (`3` jeux, `35,34 Go` SI)** : `GaiaSourceWithRv` (`1 788` fichiers, `28,68 Go`, `84 325 724` étoiles RV), `LmcSmcMembers` (`25` fichiers, `4,03 Go`, `24 019 393` lignes : `12 735 921` LMC et `2 224 767` SMC à `p > 0,5`), `NssTwoBodyOrbit` (`1 788` fichiers, `2,63 Go`, `5 901 111` orbites → `2 000` binaires remarquables exportées).
- **Enrichissement de `gaia.bin` (`pipeline/natif/gaia_dr4_enrichir_rv.py`)** `[Certain]` :
  - Octree `UNIVGAI1`, feuilles et positions des `98 278 350` étoiles préservés (`C:\tmp\natif\gaia\gaia.bin.dr3.bak` conservé en lien dur backup) ; `51 266 935` étoiles appariées et mises à jour en `27,8 s` : vitesses radiales mesurées **`25 878 859 → 53 476 950`** (`77 → 102` sur `150` à `< 10 pc`), orbites 3D `< 10 km/s` **`23 524 736 → 45 341 202`**, liens durs NTFS maintenus (`st_nlink = 3`).
- **Intégration C++ dans `UniversPC.exe` & tests CPU** `[Certain]` :
  - `natif/src/gaia_dr4_donnees.h`, `simulation.h`, `interface_fiche.h`, `interface_panneau.h`, `completude.h`, `installer.ps1`, `essai_gaia_dr4.cpp`, `essai_completude.cpp` (mis à jour à `102` RV `< 10 pc`). Compilés Release (`C:\tmp\natif\build-dr4`, `71/71`), installés via `installer.ps1`, validés 100 % CPU (`0` GPU).
- **Streaming Palier 3 (`586 Go` SI `Gaia/gdr4/GaiaSource/`)** `[Certain]` :
  - `pipeline/natif/gaia_dr4_flux_complet.py` + `lancer_gaia_dr4_complet.ps1` (`-Demarrer`/`-Statut`/`-Arreter` sans fenêtre) : streaming résumable (`progression.json`, `donnees/pc/avancement/gaia_dr4.txt`, pause `pause_carte.txt`, seuil `150 Go` libres), extraction immédiate Jeu A (`> 10σ`), Jeu B (`5..10σ`), Jeu C (`HEALPix NESTED` ordre 7 `196 608` cellules) et suppression immédiate du `.parquet` brut.
