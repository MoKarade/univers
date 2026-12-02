# Audit scientifique exhaustif — Projet Univers (2 décembre 2026)

> **Périmètre** : application PC native (`natif/`, branche `appli-pc`), application Web (`app/`), chaînes de données et de simulation (`pipeline/`), données consolidées (`donnees/pc/`).  
> **Convention de vérité (`CLAUDE.md`)** :  
> - `[Certain]` : vérifié directement dans le code source, les fichiers de données présents sur disque ou une mesure exécutée.  
> - `[Probable]` : fondé sur une publication scientifique nommée ou un résultat établi de la littérature 2024–2026.  
> - `[Supposition]` : choix de modélisation ou ordre de grandeur estimé ici.  
> - `[À vérifier]` : non encore mesuré ou en attente d'une validation GPU/numérique dédiée.

---

## Synthèse exécutive : classement (A) / (B) / (C)

| Catégorie | Contenu principal |
|---|---|
| **(A) Déjà au niveau recherche 2025–2026** | Éphémérides JPL DE440 (`< 1 mm` planètes) & intégrateur symplectique Wisdom-Holman + arbitre REBOUND IAS15 ; `192,1 M` étoiles Gaia DR3 individuelles + `1,61 Ga` agrégées ; carte 3D de poussière Edenhofer et al. (2024) ; évolution stellaire MIST v1.2 + naines blanches Montréal (2020) ; `113/113` naines du Groupe local (LVDB v1.1.2) ; N-corps GPU arbitré par GADGET-4 (`arbitrage-barre.md`) + `GazThermique` (Townsend 2009, Monaghan 1992, Dalla Vecchia & Schaye 2012) ; `18,34 M` galaxies et quasars (DESI DR1 complet) + `56 334` distances CF4 + `100/100` vides Manticore-Local (2026) + `27` cartes tout-ciel multi-ondes ; `391` événements d'ondes gravitationnelles (GWTC-1 à GWTC-5.0) ; physique subatomique CT18NNLO (LHAPDF6) & PySCF (`aug-cc-pVTZ`/`pV5Z`) ; cadence RTX 5080 tenue à `≤ 14,01 ms` p95 (`60 ips`). |
| **(B) Corrigé ou livré en Phase 3 (2 déc. 2026)** | Mode *Ceintures repères* rendant visibles les `8 350` TNOs / `6 554` Kuiper (`9 105` petits corps `a ≥ 30 UA`), Centaures, Troyens et comètes ; magnitude `M1` des `1 778` comètes + orbites ouvertes `e ≥ 1` (`1I`, `2I`, `3I`) + survol Arrokoth (New Horizons) ; visibilité de Pluton et des `437` lunes (`kMax 32 → 512`, sphères neutres sans texture) ; continuité `TDB-UTC` (`69,184 s`) ; correction des 2 bugs Gaia (`voie_lactee.py` bras `3-kpc` et `test_gaia_unitaire.py`) ; cosmologie strictement plate (`Ω_k = 0`) par défaut + garde-fou CPL $a > 1$ + préréglages **DESI DR2** ($w_0 = -0{,}80, w_a = -0{,}72$), **SH0ES** et **ACT DR6** ; repère **CMB Planck 2018** remplaçant Yahil (1977) + harmonisation $H_0$ CF4 ; note **Sawala et al. (2025)** ; vitesses radiales absentes explicites ; trous noirs stellaires **BlackCAT** + **26 trous noirs dormants confirmés Gaia DR4 (`Gaia BH1–BH26`) téléchargés et vérifiés par MD5 le jour même du lancement (02/12/2026)** ; **27 étoiles frôleuses** Bailer-Jones (2022) sur PC ; métrique de **Kerr** (Bardeen 1973, croissant Doppler EHT, test de profondeur, repli ciel complet, $GM_\odot/c^2$ IAU 2015 B3) ; chaîne **Gaia DR4** (`gaia_dr4_cdn.py`, VOParquet, garde-fou `150 Go`, pause `pause_carte.txt`) ; `np.trapz → np.trapezoid` dans `proton_pdf.py`. |
| **(C) Chantiers Phases 4–5** | Migration complète des `2 813` fichiers VOParquet Gaia DR4 (`586 Go SI`) + `GaiaSourceWithRv` (`84,3 M` vitesses radiales) + `gaia_exoplanet_candidates` + `nearest_stars_dynamics` ; branchement de `GazThermique` + pas de temps adaptatif Courant + arbitrage **GIZMO** (MFM) dans le grand film ; raccord du départ cosmologique contraint (`v17` GADGET-4) avec gaz et CAMB (BAO exactes) ; passage aux cartes **Planck PR4 (NPIPE)** et futurs relevés **DESI DR2 complet / Euclid DR1 / Rubin LSST** ; perturbations planétaires sur les `1,58 M` petits corps et intégration mutuelle des lunes galiléennes/saturniennes ; perte de masse solaire séculaire & engloutissement maréal en phase géante rouge ; 24 lunes manquantes et sondes orbitales additionnelles. |

---

## Domaine 1 — Système solaire

### 1.1 Éphémérides, intégration N-corps et chaos séculaire
- **État actuel `[Certain]`** : entre 1550 et 2650, les planètes et la Lune sont lues dans JPL **DE440** (`donnees/pc/de440.bsp`, 119,8 Mo). Les contrôles automatisés (`essai_ephem` contre JPL Horizons, 112 dates de 1650 à 2026) mesurent un écart `< 1 mm` pour les planètes, `3,5 m` pour la Terre et `282 m` pour la Lune. Au-delà, `natif/physique/nbody_noyau.h` utilise un intégrateur symplectique **Wisdom-Holman** en coordonnées démocratiques (pas fixe de `4` jours) avec terme post-newtonien de Schwarzschild du Soleil (avance du périhélie de Mercure $\approx 43''/\text{siècle}$).
- **Arbitre indépendant `[Certain]`** : `pipeline/arbitres/rebound_systeme_solaire.py` utilise **REBOUND** (intégrateur adaptatif **IAS15** à précision machine + correction post-newtonienne) sur `±200 ans` pour valider indépendamment le moteur natif.
- **Chaos à long terme `[Certain]`** : `chaos_futur_60ma.bin` (et son pendant passé) simule **32 clones** écartés de `15 m` sur `±60 Ma` pour matérialiser l'horizon de prévisibilité chaotique (Laskar & Gastineau 2009 `[Probable]`), sans jamais afficher une position déterministe inventée au-delà.
- **Discontinuité `TDB-UTC` (`69,184 s`) — corrigée en Phase 3 (B) `[Certain]`** : la transition entre DE440 (temps dynamique barycentrique TDB) et `phys::Suivi` (`simulation.h`) ainsi que l'époque des astéroïdes GPU (`fenetre.cpp`) présentaient un saut de `69,184 s` (32,184 s TT-TAI + 37 s de secondes intercalaires) ; le Lot 1 unifie les horloges en TDB continu.
- **Perte de masse solaire — chantier Phase 4–5 (C) `[Probable]`** : le Soleil perd actuellement $\dot{M}_\odot / M_\odot \approx -9 \times 10^{-14}\text{ an}^{-1}$ (rayonnement $L_\odot/c^2 \approx 4{,}28 \times 10^9\text{ kg/s}$ + vent solaire $\sim 1{,}4 \times 10^9\text{ kg/s}$). L'effet est négligeable (`< 10 m` sur le rayon orbital terrestre par siècle) dans la fenêtre DE440, mais devient majeur à l'échelle du milliard d'années et en phase géante rouge MIST (où le Soleil perd `0,46 M☉`, élargissant adiabatiquement les orbites $a \propto M_\odot^{-1}$ tout en subissant les marées stellaires non encore modélisées dans `vie_cycle.bin` `[Certain]`).

### 1.2 Lunes (437/461) et Pluton
- **Inventaire vérifié `[Certain]`** : `donnees/pc/lunes.tsv` contient **437 lunes** (hors la Lune de DE440, soit **438** au total : Mars `2/2`, Jupiter `116/115` dont `1` non encore ratifiée UAI, Saturne `290/293`, Uranus `15/29`, Neptune `9/16`, Pluton `5/5`), issues des fichiers SPK officiels du NAIF (`jup347–365`, `sat415–459`, `ura116xl`, `ura184_part-3`, `nep097–105`, `plu060`, `mar099s`). Précision mesurée : `< 1 mm` sur 14 lunes majeures, `255 km` sur Triton (fichier plus ancien).
- **Défauts corrigés en Phase 3 (B) `[Certain]`** :
  1. `points_planetes.h` plafonnait `kMax = 32` et ignorait tout corps sans photométrie (`!b.hasPhotometry`), cachant la quasi-totalité des 437 lunes. Phase 3 porte `kMax = 512` avec photométrie de secours depuis `radiusKm` (ou repère faible explicitement marqué *albédo supposé*).
  2. `spheres.h` sautait Pluton et les lunes ayant `radiusKm > 0` mais pas de texture (`if (map < 0) continue;`). Phase 3 les dessine en sphère éclairée par le Soleil avec teinte neutre et étiquette *surface non cartographiée*.
- **Manques Phases 4–5 (C) `[Certain]`** : 24 lunes connues absentes des SPK légers (14 Uranus, 7 Neptune, 3 Saturne) ; fichier SPK plus récent pour Triton ; gravité mutuelle / résonances de Laplace des lunes au-delà des fenêtres SPK.

### 1.3 Petits corps, Ceinture de Kuiper, Comètes et Objets interstellaires
- **Inventaire mesuré dans `donnees/pc/asteroides.bin` (02/12/2026) `[Certain]`** : **`1 582 067` petits corps** (`UNIVAST1`, époque `JJ 2461200.5`), composés de **`1 580 289` astéroïdes** et **`1 778` comètes périodiques** :
  - **Objets transneptuniens (TNOs, `a ≥ 30 UA`)** : **`8 350` astéroïdes** (`6 554` ceinture de Kuiper `30–55 UA` + `1 796` disque épars/détaché `≥ 55 UA`), soit **`9 105` petits corps au total** (`6 631` dans `30–55 UA` + `2 474` à `≥ 55 UA`, comètes à longue période incluses).
  - **Centaures (`5,5 ≤ a < 30 UA`, astéroïdes)** : **`1 098`**.
  - **Troyens de Jupiter (`5,05 ≤ a ≤ 5,4 UA`, astéroïdes)** : **`16 296`**.
- **Problème de visibilité corrigé en Phase 3 (B) `[Certain]`** : en photométrie physique pure $m = H + 5\log_{10}(r\Delta)$ (`asteroides.vert:24-28`), les objets de la ceinture de Kuiper (`m ≈ 24,4`) tombaient à `0/255` sous `kExposure = 40`. Le Lot 1 introduit le mode **« Ceintures repères »** (activé par défaut, basculable vers *lumière réelle pure*, étiqueté *repère amplifié*) en **1 seul draw call GPU** afin de visualiser Kuiper, disque épars, Centaures, Troyens, ceinture principale et comètes sans perte de cadence 60 ips.
- **Comètes & objets interstellaires — corrigé en Phase 3 (B) `[Certain]`** : dans `pipeline/natif/asteroides_jpl.py:54`, toutes les `1 778` comètes avaient `H = NaN → 99.0` (ignorant la colonne `M1` déjà téléchargée). Phase 3 récupère `M1`, ajoute le support propre des orbites hyperboliques (`e ≥ 1`, notamment les objets interstellaires confirmés **`1I/'Oumuamua`**, **`2I/Borisov`** et **`3I/ATLAS`**) sans casser `UNIVAST1`.
- **Limite physique Phase 4–5 (C) `[Certain]`** : le rendu GPU propage les `1,58 M` petits corps par équation de Kepler pure (sans perturbations planétaires ; écart mesuré jusqu'à `300 000 km` / `0,002 UA` sur 10 corps de contrôle contre JPL Horizons).

### 1.4 Nuage d'Oort et sondes spatiales
- **Nuage d'Oort `[Certain]`** : `structures.bin` génère un modèle de **`1 000 000` comètes** (profil en $r^{-3,5}$ de `3 000` à `100 000 UA`, Duncan, Quinn & Tremaine 1987 ; aplatissement intérieur Kaib & Quinn 2008), toujours étiqueté *supposé* (`100 à 1 000 milliards` estimées, aucune vue sur place). La réponse dynamique aux étoiles frôleuses est calculée dans la version Web (`oortInit`), non encore portée en natif avec marée galactique (Phase 4–5).
- **Sondes spatiales `[Certain]`** : `sondes.bin` suit les **5 sondes d'évasion** (Pioneer 10, Pioneer 11, Voyager 1, Voyager 2, New Horizons) avec un écart mesuré `≤ 0,7 km` contre JPL Horizons (survols compris). En Phase 3 (B), le survol d'**Arrokoth (`486958`, 1er janv. 2019)** est ajouté pour New Horizons dans `pipeline/natif/sondes.py`.

---

## Domaine 2 — Étoiles, Gaia DR3 → DR4, Poussière, MIST & Exoplanètes

### 2.1 Étoiles proches et catalogue Gaia DR3 actuel
- **Données présentes `[Certain]`** : `donnees/pc/` charge **`192 109 786` étoiles Gaia DR3 individuelles** (`gaia.bin` : `98 278 350` étoiles à $\pi/\sigma_\pi > 10$, distance `< 10 %` ; `gaia_b.bin` : `93 831 436` à $5 < \pi/\sigma_\pi \le 10$, distance `10–20 %`) ainsi que **`1 614 057 108` sources additionnées** dans `gaia_agrege.bin` (`UNIVGAG2`, HEALPix niveau 7, sources sans distance fiable montrées dans le ciel d'aujourd'hui), soit **99,6 %** des `1 811 709 771` sources de Gaia DR3 (`0,45–1,8 %` des 100–400 milliards d'étoiles estimées de la Galaxie). S'y ajoutent `58 967` étoiles brillantes du catalogue principal (`etoiles.bin`), dont exactement **`9 034` sans vitesse radiale** (`etoiles_sans_vr.txt`).
- **Corrections Phase 3 (B) `[Certain]`** :
  1. Deux bugs préexistants du pipeline Gaia (`voie_lactee.py:57,126`, où la rampe fixe de `8°` écrasait le bras `3-kpc` à `0.0`, et `test_gaia_unitaire.py:63-64`) sont corrigés par le Lot 2 pour obtenir `100 %` de réussite.
  2. `interface_fiche.h` affiche désormais explicitement « *vitesse radiale inconnue (mise à 0 dans le mouvement)* » pour les étoiles dépourvues de mesure $v_r$.

### 2.2 Sonde réelle Gaia DR4 du 2 décembre 2026 et plan de migration
- **Constat factuel de la sonde (`pipeline/natif/gaia_dr4_cdn.py --sonde` et `--trous-noirs`, exécutés le 02/12/2026 à 16 h 32 UTC) `[Certain]`** :
  - **ESA CDN77 (`https://cdn.gea.esac.esa.int/Gaia/gdr4/`)** : **EN LIGNE (`HTTP 200`, latence `0,06–0,16 s`)** ! L'ESA a migré le téléchargement massif de `.csv.gz` vers **VOParquet (`.parquet`)** :
    - `Gaia/gdr4/GaiaSource/_MD5SUM.txt` : **`2 813` fichiers VOParquet** (`586 Go SI`), `123` colonnes incluant directement `tentative_parallax_bias`, `radial_velocity`, `radial_velocity_error`, `ruwe`, `ag`, `ebpminrp`, `distance_gspphot`, `astrometry_origin`.
    - `Gaia/gdr4/GaiaSourceWithRv/_MD5SUM.txt` : **`1 788` fichiers VOParquet** (`29 Go SI`), **`84 325 724` sources avec vitesse radiale** (soit **× 2,5** par rapport aux 33,8 M de Gaia DR3 !).
    - `Gaia/gdr4/Performance_verification/BhTwoBodyOrbit/data/BhTwoBodyOrbit.parquet` (`108 214 o`, MD5 vérifié `38401062fc88d2c86e4fcab2903b56be`) : **126 lignes** (`26` confirmés `confidence_level = 1`, `29` candidats `level = 2`, `71` réfutés `level = 3`). Les **26 trous noirs dormants confirmés (`Gaia BH1` à `Gaia BH26`)** ont été **réellement téléchargés et convertis** en `donnees/raw/gaia_dr4_bh.json` et `donnees/pc/gaia_dr4_bh.tsv`, dont **`Gaia BH21`** à **`199,3 (+4,6/−4,4) pc`** (`10,24 ± 0,76 M☉`, le trou noir connu le plus proche de la Terre), **`Gaia BH26`** à `295,3 ± 1,2 pc` (`8,13 M☉`) et **`Gaia BH15`** à **`37,40 ± 1,73 M☉`** (le trou noir d'origine stellaire le plus massif connu de la Voie lactée).
    - Produits complémentaires repérés dans `_catalogue_sizes.txt` pour la Phase 4 : `gaia_exoplanet_candidates` (`138 ko`), `nearest_stars_dynamics` (`666 ko`), `lmc_smc_members` (`4,1 Go`), `m31_m33_members` (`33 Mo`), `nss_two_body_orbit` (`2,7 Go`).
  - **Miroirs TAP & secondaires le jour du lancement (02/12/2026 à 16 h 32 UTC) `[Certain]`** :
    - **ESA TAP (`gea.esac.esa.int/tap-server/tap`)** : **`HTTP 429`** (`1,30 s`, limitation de débit / forte charge du jour de sortie).
    - **VizieR** : FTP `I/360/` **`HTTP 404 Not Found`** (`0,37 s`) ; VizieR TAP **`timeout`** (`15,12 s`).
    - **GAVO ARI** : CDN `gdr4/` **`TimeoutError`** (`29,61 s`) ; GAVO TAP **`TimeoutError`** (`22,56 s` ; `HTTP 400` sur clause `LOWER`).
- **Pipeline prêt pour la migration complète (Phase 4) `[Certain]`** : `pipeline/natif/gaia_dr4_cdn.py` (couvert à 100 % par `test_gaia_dr4.py`, `8/8` tests) gère le multi-miroirs avec backoff exponentiel, le format VOParquet DR4 et ECSV, la vérification MD5/SHA256, la colonne séparée `parallax_corr` (défaut `-0,017 mas` Lindegren 2021 ou colonne DR4 `tentative_parallax_bias` via `--utiliser-zp-dr4`, **sans jamais écraser `parallax` brute**), le garde-fou strict **`150 Go` libres** (`C:` dispose de `551,03 Gio` libres, `G:` de `523,48 Gio` libres le 02/12/2026), la pause jeu/GPU (`C:/tmp/natif/pause_carte.txt`) et l'avancement atomique dans `donnees/pc/avancement/gaia_dr4.txt`.

### 2.3 Poussière 3D (Edenhofer 2024), Évolution stellaire (MIST v1.2), Exoplanètes & Étoiles frôleuses
- **Poussière interstellaire 3D (A) `[Certain]`** : issue de la carte bayésienne **Edenhofer et al. (2024, A&A 685, A82)** jusqu'à `1,25 kpc` (grille `160 × 160 × 52`, pas `15,6 pc`, loi de rougissement Cardelli et al. 1989). Contrôlée (`app/test/dust.test.js`) sur Taureau (`148 pc`) et Orion A (`422 pc`) ; erreur médiane `0,014 mag`. Limites dites : bulle locale `< 68,8 pc` incertaine (`~0,02 mag`), absence d'émission/diffusion propre, extinction inconnue au-delà de `1,25 kpc` (d'où l'intérêt de `ag` / `ebpminrp` et `total_galactic_extinction_map` de Gaia DR4 en Phase 4).
- **Cycle de vie stellaire (A) `[Certain]`** : table `vie_cycle.bin` construite depuis **MIST v1.2** (`[Fe/H]=0`, sans rotation, `182` masses `0,1–300 M☉`, Choi et al. 2016 ; Dotter 2016), raccordée aux modèles de refroidissement de naines blanches de **Montréal** (Bédard et al. 2020, raccord à `7 × 10⁻⁷ dex`) et à la recette de restes de supernovæ de **Fryer et al. (2012)**. Masse conservée à `< 10⁻⁶` (`essai_cycle`). Limites (C) : métallicité unique solaire, sans rotation ni binarité ; les étoiles Gaia anonymes ne vieillissent pas encore individuellement sur `appli-pc` (travail sur la branche `etoiles-vie`).
- **Exoplanètes (A / C) `[Certain]`** : `6 436` exoplanètes (NASA Exoplanet Archive) sur Web et **`2 998`** reliées aux étoiles dans `donnees/pc/exoplanetes_app.tsv` ; l'orientation 3D des orbites sur le ciel reste inconnue et déclarée telle quelle. Intégration de `gaia_exoplanet_candidates` (DR4) prévue en Phase 4.
- **Étoiles frôleuses (B) `[Certain]`** : les **27 rencontres fiables** à `< 3 Ma` de **Bailer-Jones (2022, ApJL 935, L9)** (déjà sur Web dans `data13.js` avec 42 rencontres dont l'étoile de Scholz) sont portées sur l'appli PC en Phase 3 (`natif/src/etoiles_froleuses.h` + affichage dans `interface_fiche.h`). Mise à jour avec `nearest_stars_dynamics` DR4 en Phase 4.

---

## Domaine 3 — Voie lactée, Groupe local, N-corps + SPH & Trous noirs

### 3.1 Voie lactée, Groupe local & Sawala et al. (2025)
- **Recensement Groupe local (A) `[Certain]`** : recoupement nom/direction à **100 % (`113/113`)** des galaxies confirmées à `< 1 Mpc` de la **Local Volume Database v1.1.2** (Pace 2024, `completude_groupe_local.h` du 20/11/2026), avec `166` entrées dans `galaxies_noms.tsv` et `135` dans `naines.tsv`.
- **Conditions initiales & constantes unifiées (A) `[Certain]`** : `pipeline/constantes/univers.json` regroupe les profils de masse publiés (Voie lactée McMillan 2017 ; M31 Tamm 2012 / Blaña Díaz 2018 ; M33 Corbelli 2014 ; Grand Nuage Erkal 2019 `1,38 × 10¹¹ M☉` ; Petit Nuage Di Teodoro 2019), les mouvements propres Gaia DR3 **Wu et al. (2025, A&A 701, A265 ; 2026)** et les tirages d'ensemble de **Sawala et al. (2025, Nature Astronomy, arXiv:2408.00064)**.
- **Intégration de Sawala et al. (2025) dans l'interface — Phase 3 (B) `[Certain]`** : le résultat majeur de Sawala et al. (2025) — probabilité de fusion Voie lactée–Andromède ramenée à **~50 % sur 10 Ga** et **`< 2 %` sous 5 Ga**, largement influencée par l'attraction du Grand Nuage de Magellan et de M33 — est désormais affiché et sourcé directement dans les fiches d'Andromède et de la Voie lactée (`interface_savoir.h` / `interface_fiche.h`).

### 3.2 Moteur N-corps GPU, Hydrodynamique SPH (`GazThermique`) et Arbitres
- **Moteur N-corps GPU & Arbitrage GADGET-4 (A) `[Certain]`** : le moteur `pipeline/fusion/gravite_gpu.py` (arbre Barnes-Hut Karras 2012 sur GPU, quadripôles, conditions d'équilibre **AGAMA**, terme d'énergie noire $\Omega_\Lambda H_0^2 \vec{r}$) a été arbitré indépendamment par **GADGET-4** sous WSL2 (`pipeline/arbitres/arbitrage-barre.md`). À départ identique et sans gaz, les deux codes concordent à **`1–2,5 km/s/kpc`** sur la vitesse de barre ($\Omega_b = 30{,}2$ vs `29,9` pour la Voie lactée v16 ; `27,9` vs `30,4` pour M31 v16), sur l'épaisseur du disque (`0,41` vs `0,40 kpc`) et sur la rotation (`190 km/s`), démontrant que le ralentissement séculaire de la barre vient du modèle de masse et de l'absence de gaz, et non du moteur GPU.
- **Physique du gaz SPH (`Gaz` vs `GazThermique`) — bilan (A / C) `[Certain]`** :
  - Le gaz des films actuels (`film-3`) est isotherme tiède (`10 km/s`) à pas fixe `0,25 Ma` (alors que la condition de Courant dans un choc à `200 km/s` et `h = 0,02 kpc` exige `~0,03 Ma` `[Supposition]`).
  - `pipeline/fusion/gaz_physique.py` et `GazThermique` implémentent et valident sur CPU (`essai_gaz_physique.py`, `TOUT BON` le 24/11/2026) : refroidissement exact sans boucle (**Townsend 2009**, écart `< 10⁻⁴` vs RK adaptatif), forme énergétique de **Monaghan (1992)** corrigeant la création artificielle d'énergie sur Sedov (`+6,6 % → -0,09 %`) et prédiction de vitesse réduisant l'erreur thermique (`+3,1 % → -0,04 %`), supernovæ II (Chabrier 2003 / Raiteri 1996) et Ia (Maoz & Mannucci 2012) avec registre d'énergie exact à `10⁻¹²` (**Dalla Vecchia & Schaye 2012**).
  - **Chantiers Phase 4 (C)** : brancher `GazThermique` et un pas de temps adaptatif Courant dans le grand film ; vérifier la normalisation `n_e n_i` vs `n²` contre les tables de **Grackle** / Sutherland & Dopita (1993) `[À vérifier]` ; exécuter l'arbitre **GIZMO** (MFM) sous WSL2 pour valider les chocs et la rétroaction ; ajouter gaz froid `< 10⁴ K` et métallicité évolutive.

### 3.3 Trous noirs, métrique de Kerr et lentille gravitationnelle
- **Catalogues (A + B) `[Certain]`** :
  - **`295` trous noirs supermassifs** (`donnees/pc/trous_noirs.tsv`, dont `278` préférés, Sgr A* et M87*).
  - **Trous noirs stellaires** : enrichissement Phase 3 dans `trous_noirs_catalogue.h` avec les binaires X dynamiquement confirmées de **BlackCAT** (Corral-Santana et al. 2016 : V404 Cyg, GRS 1915+105, A0620-00, LMC X-1/X-3, M33 X-7…) + **les 26 trous noirs dormants confirmés Gaia DR4 (`Gaia BH1–BH26`)** dans `donnees/pc/gaia_dr4_bh.tsv` (chargés dynamiquement).
- **Passage de Schwarzschild à Kerr — Phase 3 (B) `[Certain, validé GPU RTX 5080 le 02/12/2026]`** :
  - `deviation.h` implémente le contour d'ombre critique de **Kerr** (**Bardeen 1973**) en fonction du spin $a_* \in [0, 0{,}998]$ et de l'inclinaison $i$ (réduction exacte à $b_c = 3\sqrt{3}\,GM/c^2$ pour $a_* = 0$), avec paramètres contraints par l'**EHT** (M87* $i \approx 17^\circ$, EHT 2019/2021 ; Sgr A* $i < 50^\circ$, EHT 2022/2024) et $a_* = 0$ exact ailleurs.
  - Unification de $GM_\odot/c^2 = 1476{,}6250\text{ m}$ (**IAU 2015 B3**) entre `trous_noirs.h` et `deviation.h` (suppression de l'écart de `0,023 %`).
  - Anneau de photons et croissant Doppler relativiste ($g^3/g^4$, étiqueté *modèle relativiste*) pour $D < 100\,r_s$ dans `lentille.frag`.
  - **Test de profondeur** (les étoiles situées devant la lentille ne sont plus déviées) et **repli ciel complet** supprimant l'ovale noir observé en Phase 2 sous fort champ (`60°`).

---

## Domaine 4 — Cosmologie, Grandes structures, Ondes gravitationnelles & Quantique

### 4.1 Équations de Friedmann, DESI DR2 ($w_0 w_a$) et tension de Hubble
- **Corrections & préréglages Phase 3 (B) `[Certain]`** :
  - `natif/src/cosmologie.h` impose désormais un univers **strictement plat par défaut** ($\Omega_k = 0 \implies \Omega_\Lambda = 1 - \Omega_m - \Omega_r$) et signale explicitement la limite physique d'extrapolation future ($a > 1$) de la paramétrisation CPL $w(a) = w_0 + w_a(1-a)$ (où une valeur négative de $w_a$ peut faire diverger $w(a)$ loin dans le futur).
  - `pipeline/constantes/univers.json` corrige le statut de `w0 = -1, wa = 0` de `"mesuré"` en `"modèle"`.
  - Préréglages cosmologiques 2025–2026 ajoutés dans l'interface :
    - **Planck 2018 $\Lambda$CDM** : $H_0 = 67{,}4\text{ km/s/Mpc}, \Omega_m = 0{,}315, w_0 = -1, w_a = 0$ `[Probable]`.
    - **DESI DR2 + CMB + SN (2025)** : $w_0 = -0{,}80, w_a = -0{,}72, H_0 = 67{,}4, \Omega_m = 0{,}315$ (étiqueté *ajustement DESI DR2 ~3σ*, reflétant la préférence observée pour une énergie noire évolutive `[Probable]`).
    - **SH0ES (Riess et al.)** : $H_0 = 73{,}04\text{ km/s/Mpc}$ (matérialisant la tension de Hubble `> 5σ` avec le CMB `[Probable]`).
    - **ACT DR6 + Planck + DESI (2025)** : $H_0 = 68{,}43\text{ km/s/Mpc}$ `[Probable]`.

### 4.2 Repère CMB vs Yahil (1977) et harmonisation $H_0$ (CF4 vs Planck)
- **Correction Phase 3 (B) `[Certain]`** :
  - `pipeline/natif/galaxies_complet.py` et `pipeline/sources/build_openngc.py` remplacent l'ancienne correction Groupe local de **Yahil et al. (1977)** par le **repère du dipôle CMB Planck 2018** ($v_{\text{CMB}} = 369{,}82\text{ km/s}$ vers $l = 264{,}021^\circ, b = 48{,}253^\circ$), cohérent avec les relevés modernes.
  - `pipeline/natif/galaxies_cf4.py` ajoute une harmonisation documentée de $H_0$ entre les `56 334` distances directes de **Cosmicflows-4** (calibrées à $H_0 \approx 74{,}6\text{ km/s/Mpc}$) et les `18 343 142` galaxies par décalage (`galaxies.bin`, $H_0 = 67{,}4$), supprimant le saut artificiel de ~`10 %` à la jonction.

### 4.3 Départ cosmologique contraint, Grandes structures & Cartes multi-ondes
- **Départ cosmologique contraint (A / C) `[Certain]`** : `pipeline/contraint/` réalise une chaîne de conditions initiales contraintes de type **HESTIA/CLUES** (filtre de Wiener sur `38 053` groupes CF4 + CORAS 2MRS + Hoffman & Ribak 1991 + Zel'dovich inverse + **genetIC** + **GADGET-4**). Le zoom fin retenu (`v17`, `Δχ² = 4,97`) forme un amas de la Vierge de `1,19 × 10¹⁵ M☉` à `5,3 Mpc` de sa position et une paire Voie lactée/Andromède de `2,10` et `1,74 × 10¹² M☉` à `1 028 kpc` (`-61 km/s`, `27 km/s` transverse, passant les critères HESTIA). **Limites (C)** : fonction de transfert d'Eisenstein & Hu sans oscillations BAO (`~5 %` sur $P(k)$, faute de CAMB), matière noire seule sans gaz, vitesse d'approche deux fois trop lente vs `-110 km/s` mesurés, raccord à `-1 Ga` à finaliser.
- **Vides et bassins d'attraction (A) `[Certain]`** : `structures.bin` inclut Laniakea et ses 5 bassins voisins (`6/6`, Dupuy & Courtois 2023), **`100/100` vides du voisinage Manticore-Local 2026** (Malandrino et al. 2026, A&A 705, A160, `< 200 Mpc/h`, forme publiée), `899` vides SDSS DR7 (Douglass et al. 2023) et `1 228` vides BOSS DR12 (Mao et al. 2017, sphères équivalentes). Manques (C) : vides entre `330 Mpc/h` et `z = 0,2` et dans le ciel Sud `> 200 Mpc/h`.
- **Cartes tout-ciel & Planck PR4 (A / C) `[Certain]`** : `donnees/pc/` embarque **27 cartes tout-ciel mesurées** (`ciel_*.bin`, de Haslam 408 MHz à Fermi gamma en passant par HI4PI, Hα, Planck 30–857 GHz + CMB, AKARI, WISE, GALEX, RASS, eROSITA, INTEGRAL) + catalogues ponctuels `4FGL` et `eRASS1`. **Chantier Phase 4 (C)** : mise à jour des cartes Planck vers le retraitement **Planck PR4 (NPIPE)** (bruit réduit et meilleure calibration sur grandes échelles `[Probable]`).

### 4.4 Ondes gravitationnelles (GWTC-4.1 / 5.0) et échelle quantique
- **Ondes gravitationnelles (A) `[Certain]`** : `donnees/pc/ondes_gravitationnelles.tsv` rassemble **`391` événements réels** publiés par la collaboration LIGO–Virgo–KAGRA (répartition vérifiée : `GWTC-1` `1`, `GWTC-2.1` `54`, `GWTC-3` `35`, **`GWTC-4.1` `140`**, **`GWTC-5.0` `161`**), incluant masses composantes/finales et distances de luminosité avec barres d'erreur.
- **Physique subatomique et chimie quantique (A / B) `[Certain]`** :
  - **Structure du proton** (`pipeline/quantique/proton_pdf.py`) : distributions de partons **CT18NNLO** (Hou et al. 2021, Phys. Rev. D 103, 014013, via LHAPDF6) intégrées sur 24 échelles $Q \in [1{,}3 ; 10^4]\text{ GeV}$ ($\lambda = \hbar c / Q$), vérifiant les règles de somme de valence ($\int (u-\bar{u})\,dx = 2$, $\int (d-\bar{d})\,dx = 1$). Compatibilité NumPy 2.x (`np.trapz → np.trapezoid`) corrigée en Phase 3 (B).
  - **Molécule d'eau et hydrogène** (`pipeline/quantique/eau_pyscf.py`) : calculs ab initio Hartree-Fock via **PySCF** (Sun et al. 2018, 2020) dans les bases de Dunning `aug-cc-pV5Z` (contrôle exact de l'hydrogène $E = -0{,}5\text{ Ha}, \langle r^2 \rangle = 3\,a_0^2$) et `aug-cc-pVTZ` pour $\text{H}_2\text{O}$ (`16 000` points échantillonnés directement sur la densité électronique 3D). Limite (C) : corrélation électronique post-HF (CCSD(T) / DFT) non nécessaire au nuage visuel mais améliorant les énergies d'ionisation de Koopmans.

---

## Phase 4 (2 décembre 2026) — Sécurisation Film 20 M, Kit Colab 20M/50M, Passé contraint & Arbitrage GIZMO

- **Audit du crash du 28/11/2026 sur `C:\tmp\natif\vingt-fin` et durcissement anti-TDR (`[Certain]`)** :
  - **Constat factuel** : la reprise 20 M (`19 600 000` particules de masse + `8 500 041` étoiles visibles = `28 100 041` particules, `--gaz=1`, commit `dae4d3ca`) s'est interrompue brutalement le `28/11` à `19 h 48` (code `1` dans `journal.txt`), suivie 3 min plus tard d'une erreur pilote `nvlddmkm` dans `garde_carte.log` (identique aux incidents du `26/11 21:05` et `27/11 11:47`). L'ancien `carte.py` fixait `MEMOIRE_AUTRES_MO = 7000` Mo (trop permissif sur une RTX 5080 16 Go déjà occupée à 12–14 Go par le calcul 20 M) et n'interrogeait que `--query-compute-apps` (aveugle aux jeux DX12/Vulkan sans contexte compute).
  - **Santé de la sauvegarde** : `C:\tmp\natif\vingt-fin\film\reprise.npz` (`2 304 205 872` octets ≈ `2,30 Go`) est **100 % sain** à **`t = +6,074 Ga`** (`0` NaN/Inf sur `pos`, `vel`, `m`, `eps`, `h_gaz` ; `film.json` v3 jusqu'à `+6,080 Ga`).
  - **Remèdes livrés** : durcissement de `pipeline/fusion/carte.py` (`MEMOIRE_AUTRES_MO = 1500` Mo, `UTILISATION_AUTRES_PCT = 25 %`, détection processus Windows + GPU, libération explicite `cp.get_default_memory_pool().free_all_blocks()` et `get_default_pinned_memory_pool().free_all_blocks()`, CLI `--pause`/`--reprendre`), gestionnaire dédié `pipeline/fusion/reprendre_vingt_fin.ps1` (`-Verifier`, `-Lancer` détaché sans fenêtre avec `UNIVERS_SAUVEGARDE_MA=14`, `--pas-rencontre-ma=0.0625`, `UNIVERS_CEDER=1`, `UNIVERS_CHANGER_CODE=1`, `-Pause`/`-Reprendre`, `-Basculer` après contrôle `+10,00 Ga` et `essai_film.exe`).
- **Kit Google Colab 20 M / 50 M (`[Certain]`)** : `pipeline/fusion/lancer_colab.sh` nettoyé (reprise légère automatique avant toute vérification de `UNIVERS_DONNEES`/`GALAXIES`/`ETAT`, support `--gaz=1` et `--gaz=2`, sauvegarde `14 Ma`) et notebook Jupyter `pipeline/fusion/univers_colab_20m_50m.ipynb` clé en main (zéro coût hors exécution).
- **Autres lots Phase 4 en cours d'intégration (`[À vérifier]` avant revue finale)** : raccord du passé cosmologique contraint (`-13,2 Ga → -1,0 Ga`, `v17` HESTIA/CLUES) dans l'appli PC (`passe_contraint.h`), arbitrage hydrodynamique `GazThermique` vs `GIZMO` sous WSL2, énergie noire dans `stabilite_tir.py` et terme $\Omega_r$ + biais de Malmquist dans `pipeline/contraint/`.

---

## Annexe — Contrôles et preuves associés à cet audit

| Vérification | Résultat constaté (02/12/2026) | Statut |
|---|---|---|
| Inventaire des fichiers `donnees/pc/` (`asteroides.bin`, `lunes.tsv`, `galaxies.bin`, `gaia*.bin`, `ondes_gravitationnelles.tsv`, `ciel_*.bin`, `completude_groupe_local.h`) | Comptages exacts vérifiés par lecture directe des en-têtes binaires et TSV | `[Certain]` |
| Sonde réelle Gaia DR4 (`pipeline/natif/gaia_dr4_cdn.py --sonde --timeout 15`) | ESA CDN77 `HTTP 200` (`2 813` fichiers `GaiaSource`, `1 788` `GaiaSourceWithRv`, `1` `BhTwoBodyOrbit`) ; ESA TAP `429` ; VizieR `404`/timeout ; GAVO timeout | `[Certain]` |
| Téléchargement réel des trous noirs Gaia DR4 (`--trous-noirs --timeout 20`) | `26` trous noirs confirmés (`Gaia BH1–BH26`), MD5 `38401062fc88d2c86e4fcab2903b56be` vérifié, écrits dans `donnees/raw/gaia_dr4_bh.json` et `donnees/pc/gaia_dr4_bh.tsv` | `[Certain]` |
| Tests unitaires `python -B pipeline/natif/test_gaia_dr4.py` | `8/8` tests verts (`0,19 s`, 0 avertissement) : garde-fou 150 Go, pause `pause_carte.txt`, atomicité `avancement/gaia_dr4.txt`, ZP parallaxe, VOParquet/ECSV, reprise, bascule miroir timeout/503, intégrité, règle de vérité `--trous-noirs` | `[Certain]` |
| Validation Vulkan (`--validation`, `--validation-gpu`) et cadence `60 ips` Phase 3 sur RTX 5080 (`ee0e751`, `origin/appli-pc`) | `10/10` + post-install `0` erreur (`0` code 3) ; `64/64` vues `≤ 14,0 ms` méd./p95 ; Kuiper `9,2 ms` (`10,4 ms` p95) ; Sgr A* Kerr `6,3 ms` (`8,6 ms` p95) ; M87* Kerr `6,0 ms` (`7,7 ms` p95) ; `20/20` `controle.sh` (`28` cassures `≤ 28`) ; `256/256` liens physiques NTFS intacts | `[Certain]` |
| Audit & sécurité reprise 20 M / Colab (`python -B pipeline/fusion/test_reprise_colab.py`) | Intégrité `reprise.npz` (`+6,074 Ga`, `28 100 041` part., `0` non-fini), durcissement `carte.py`, syntaxe PowerShell/Bash/Jupyter validés sans GPU | `[Certain]` |
