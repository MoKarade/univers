# Plan Superpowers — Univers Phase 3 : Kuiper, Science 2025–2026, Kerr & Gaia DR4

> **Date** : 2 décembre 2026  
> **Dépôt** : `c:\dev\univers` (branche `appli-pc`, outils natifs `C:\dev\outils-natif`, données `donnees/pc/` avec 256 liens physiques NTFS préservés)  
> **Objectif** : rendre pleinement visibles la ceinture de Kuiper, les comètes, Pluton et les 437 lunes ; corriger les biais scientifiques (Gaia, repère CMB, $H_0$, $\Omega_k = 0$) et intégrer la science 2025–2026 (DESI DR2, Sawala 2025, BlackCAT, étoiles frôleuses) ; passer les trous noirs en métrique de Kerr avec test de profondeur et repli ciel complet ; préparer la migration Gaia DR4 et l'audit scientifique 2026 ; valider le tout à **60 ips constants (`≤ 16,67 ms`)** et **0 erreur Vulkan** (`--validation` et `--validation-gpu`) sur RTX 5080.

---

## Règles transverses de la Phase 3

1. **Règle de vérité (`CLAUDE.md`)** : chaque donnée affichée ou documentée porte son statut (`[Certain]`, `[Probable]`, `[Supposition]`, `[À vérifier]`) et sa source. Aucune donnée n'est inventée ; tout mode amplifié (ex. *Ceintures repères*) ou surface sans carte (Pluton, lunes) est étiqueté explicitement à l'écran.
2. **Séparation stricte CPU / GPU** : les lots 1 à 5 travaillent uniquement en CPU (compilation Ninja isolée, `glslang -V`, tests unitaires Python/C++/JS). Seul le **Lot 6 (`@verifier`)** exécute Vulkan/GPU sur la RTX 5080, en vérifiant d'abord l'absence de `C:/tmp/natif/pause_carte.txt` et de tout jeu actif.
3. **Préservation Git & données** : seul le Lot 6 réalise les opérations Git (`add`, `commit`, `push`) après revue complète ; **aucune des 69 branches locales existantes n'est supprimée** ; les **256 liens physiques NTFS** de `donnees/pc/` vers `C:\tmp\natif\*` restent intacts.

---

## Vue d'ensemble des 6 lots

| Lot | Responsable | Intitulé | Dépendances | Statut |
|---|---|---|---|---|
| **Lot 1** | `@solaire` | Visibilité Système solaire (Kuiper, comètes M1/interstellaires, Pluton & 437 lunes, TDB-UTC) | Indépendant | En cours / à vérifier |
| **Lot 2** | `@science` | Corrections scientifiques (2 bugs Gaia, $\Omega_k = 0$, repère CMB Planck 2018, harmonisation $H_0$) | Indépendant | En cours / à vérifier |
| **Lot 3** | `@science` | Science 2025–2026 (préréglages DESI DR2/SH0ES/ACT, Sawala 2025, BlackCAT, étoiles frôleuses PC, $v_r$ absente) | Lié au Lot 2 | En cours / à vérifier |
| **Lot 4** | `@kerr` | Trous noirs de Kerr (Bardeen 1973, anneau Doppler EHT, test de profondeur, repli ciel complet) | Indépendant (mini-câblage `fenetre.cpp` en Lot 6 si requis) | En cours / à vérifier |
| **Lot 5** | `@gaia-dr4` | Migration Gaia DR4 reprenable + sonde réelle + Audit scientifique 2026 + Plan + Complétude | Indépendant | En cours / à vérifier |
| **Lot 6** | `@verifier` | Intégration, validation Vulkan (`--validation` & `--validation-gpu`), 60 ips, captures, install PC & push | Après Lots 1–5 `[done]` | En attente Lots 1–5 |

---

## Lot 1 — Visibilité Système solaire & précision horaire (`@solaire`)

### Objectifs
- **Ceinture de Kuiper & populations de petits corps** : `donnees/pc/asteroides.bin` contient `1 582 067` petits corps (`1 580 289` astéroïdes dont `8 350` TNOs à `a ≥ 30 UA` + `1 778` comètes périodiques ; `9 105` petits corps au total à `a ≥ 30 UA` dont `6 631` dans `30–55 UA`), mais la photométrie pure $m = H + 5\log_{10}(r\Delta)$ rend la ceinture de Kuiper invisible (`m ≈ 24,4`). Ajouter un mode **« Ceintures repères »** (activé par défaut, basculable vers *lumière réelle pure*, clairement étiqueté *repère amplifié*) rendant lisibles la ceinture de Kuiper, le disque épars, les Centaures, les Troyens, la ceinture principale et les comètes en **1 seul draw call GPU** sans neige autour de la Terre.
- **Comètes & objets interstellaires** : corriger `pipeline/natif/asteroides_jpl.py:54` pour conserver la magnitude totale `M1` (colonne 9) au lieu de `H = NaN → 99.0` ; ajouter le support propre des orbites ouvertes (`e ≥ 1`, notamment `1I/'Oumuamua`, `2I/Borisov`, `3I/ATLAS`) sans casser `UNIVAST1` ; ajouter le survol d'Arrokoth (`486958`, 1er janv. 2019) pour New Horizons dans `pipeline/natif/sondes.py`.
- **Pluton & 437 lunes visibles** : relever `kMax` de `32` à `512` dans `natif/src/points_planetes.h` et rendre toutes les lunes de `lunes.tsv` (photométrie de secours depuis `radiusKm` ou repère marqué *albédo supposé*) ; dans `natif/src/spheres.h`, ne plus sauter Pluton ni les lunes sans texture (`radiusKm > 0`, sphère éclairée teinte neutre *surface non cartographiée*) ; auditer les 24 lunes manquantes vs JPL 461 dans `pipeline/natif/lunes_toutes.py`.
- **Discontinuité `TDB-UTC` (`69,184 s`)** : éliminer le saut temporel aux bords de DE440 vers `phys::Suivi` (`simulation.h`) et sur les astéroïdes GPU (`fenetre.cpp`).

### Fichiers exclusifs
- `natif/shaders/asteroides.vert`, `natif/src/asteroides.h`, `natif/src/points_planetes.h`, `natif/src/spheres.h`, `natif/src/simulation.h`, `natif/src/interface_panneau.h`, `natif/src/fenetre.cpp`
- `pipeline/natif/asteroides_jpl.py`, `pipeline/natif/lunes_toutes.py`, `pipeline/natif/sondes.py`, `pipeline/natif/test_solaire_phase3.py` (nouveau)

### Critères de vérification
- [ ] `python -B pipeline/natif/test_solaire_phase3.py` passe à 100 % (`M1` comètes, `e ≥ 1` / interstellaires, survol Arrokoth).
- [ ] `glslang -V --quiet -Inatif/shaders natif/shaders/asteroides.vert` retourne `0` erreur.
- [ ] Build Release Ninja dans `/c/tmp/natif/build-solaire` sans erreur.
- [ ] Essais CPU (`essai_ephem`, `essai_orientation`, `essai_eclipse`, `essai_completude`, `essai_selection`, `essai_interface`) 100 % verts.

---

## Lot 2 — Corrections scientifiques : Gaia, Cosmologie & Redshifts (`@science`)

### Objectifs
- **2 bugs Gaia préexistants** :
  - `pipeline/natif/voie_lactee.py` : corriger la rampe fixe de `8°` qui écrasait le bras `3-kpc` (`bmin=15, bmax=18`) à `0.0`.
  - `pipeline/natif/test_gaia_unitaire.py` : séparer le contrôle du bras Local des bras prolongés (`PROLONGES`) pour obtenir `100 %` (0 échec).
- **Cosmologie exacte (`natif/src/cosmologie.h`, `essai_cosmologie.cpp`, `univers.json`, `constantes_univers.h`)** :
  - Rendre le défaut strictement plat (`Omega_k = 0` : `ode = 1.0 - om - omegaR()`).
  - Ajouter un avertissement clair sur l'extrapolation future $a > 1$ de la paramétrisation CPL $w(a) = w_0 + w_a(1-a)$.
  - Corriger le statut de `w0=-1, wa=0` dans `pipeline/constantes/univers.json` (`"modèle"`), synchroniser `constantes_univers.h`, et remplacer `np.trapz` par `np.trapezoid` dans `pipeline/quantique/proton_pdf.py`.
- **Repère CMB & unification $H_0$** :
  - Remplacer la correction Groupe local Yahil (1977) par le dipôle CMB Planck 2018 ($369{,}82\text{ km/s}$ vers $l = 264{,}021^\circ, b = 48{,}253^\circ$) dans `pipeline/natif/galaxies_complet.py` et `pipeline/sources/build_openngc.py`.
  - Ajouter l'harmonisation documentée de $H_0$ dans `pipeline/natif/galaxies_cf4.py` pour lever la discontinuité de ~10 % entre CF4 (`74,6`) et les distances par décalage (`67,4 km/s/Mpc`).

### Fichiers exclusifs (partagés avec Lot 3 pour `@science`)
- `pipeline/natif/voie_lactee.py`, `pipeline/natif/test_gaia_unitaire.py`, `pipeline/natif/galaxies_complet.py`, `pipeline/sources/build_openngc.py`, `pipeline/natif/galaxies_cf4.py`, `pipeline/natif/test_science_phase3.py` (nouveau)
- `pipeline/quantique/proton_pdf.py`, `pipeline/constantes/univers.json`, `pipeline/constantes/construire.py`, `natif/physique/constantes_univers.h`
- `natif/src/cosmologie.h`, `natif/src/essai_cosmologie.cpp`, `natif/src/interface_cosmo_courbes.h`

### Critères de vérification
- [ ] `python pipeline/natif/test_gaia_unitaire.py` passe à **100 % (0 échec)**.
- [ ] `python -B pipeline/natif/test_science_phase3.py` vérifie la transformation CMB Planck 2018 et la mise à l'échelle $H_0$ CF4.
- [ ] `essai_cosmologie` valide `omegaK() == 0`, `wa != 0` (DESI DR2), courbure non nulle et `scaleFactorAt`.

---

## Lot 3 — Science 2025–2026 dans les fiches & catalogues (`@science`)

### Objectifs
- **Préréglages cosmologiques 2025–2026 (`interface_bas.h`, synchro `interface_panneau.h` via `@verifier`)** :
  - **DESI DR2 + CMB + SN** ($w_0 = -0{,}80, w_a = -0{,}72, H_0 = 67{,}4, \Omega_m = 0{,}315$, étiqueté *ajustement DESI DR2 ~3σ*),
  - **SH0ES** ($H_0 = 73{,}04$),
  - **ACT DR6 + Planck + DESI** ($H_0 = 68{,}43$).
- **Sawala et al. (2025, Nature Astronomy)** : note sourcée sur la probabilité de fusion Voie lactée–Andromède (~50 % sur 10 Ga, `< 2 %` sous 5 Ga, effet du Grand Nuage de Magellan et M33) dans `interface_savoir.h` et `interface_fiche.h`.
- **Vitesses radiales manquantes** : mention explicite « vitesse radiale inconnue (mise à 0 dans le mouvement) » dans `interface_fiche.h` pour les étoiles sans $v_r$ mesurée.
- **Trous noirs stellaires BlackCAT & support DR4 (`natif/src/trous_noirs_catalogue.h`)** : ajout des systèmes dynamiquement confirmés publiés (Corral-Santana et al. 2016 : V404 Cyg, GRS 1915+105, A0620-00, XTE J1118+480, GRO J1655-40, LMC X-1, LMC X-3, M33 X-7, GX 339-4…) + chargement dynamique optionnel de `donnees/pc/gaia_dr4_bh.tsv`.
- **Étoiles frôleuses sur PC (`natif/src/etoiles_froleuses.h`)** : portage des 27 rencontres fiables de Bailer-Jones (2022, ApJL 935, L9) depuis `app/gen/data13.js` et affichage dans `interface_fiche.h`.

### Fichiers exclusifs
- `natif/src/interface_bas.h`, `natif/src/interface_fiche.h`, `natif/src/interface_savoir.h`, `natif/src/trous_noirs_catalogue.h`, `natif/src/completude.h`, `natif/src/etoiles_froleuses.h` (nouveau)

### Critères de vérification
- [ ] `python app/build.py` + 26 `.test.js` + contrôle R7 (`! grep -rn FATE_P app/src`) verts.
- [ ] Compilation CPU Release dans `/c/tmp/natif/build-science` + `essai_cosmologie`, `essai_interface`, `essai_completude` verts.

---

## Lot 4 — Trous noirs de Kerr & Lentille gravitationnelle ciel complet (`@kerr`)

### Objectifs
- **Métrique de Kerr & ombre asymétrique (`deviation.h`, `lentille.h`, `lentille.frag`)** :
  - Contour d'ombre critique de Bardeen (1973) $(\alpha, \beta)$ en fonction du spin $a_* \in [0, 0{,}998]$ et de l'inclinaison $i$, avec réduction exacte à $b_c = 3\sqrt{3}\,GM/c^2$ quand $a_* = 0$.
  - Déviation asymétrique prograde/rétrograde (entraînement des référentiels, forme en D à fort spin).
  - Paramètres EHT contraints pour M87* ($i \approx 17^\circ$, spin prograde EHT 2019/2021) et Sgr A* ($i < 50^\circ$, EHT 2022/2024) ; $a_* = 0$ exact ailleurs.
  - Unification de `kGmSunOverC2M = 1476.6250` (IAU 2015 B3) entre `trous_noirs.h` et `deviation.h` (suppression de l'écart de `0,023 %`).
- **Anneau / disque relativiste Doppler EHT (`lentille.frag`, `trous_noirs.h`)** : pour $D < 100\,r_s$, anneau de photons + croissant Doppler-beamé ($g^3/g^4$), `< 1 ms` sur RTX 5080, étiqueté *modèle relativiste* et sûr `--validation-gpu`.
- **Test de profondeur** : les objets situés entre la caméra et la lentille ne sont plus déviés.
- **Repli ciel complet** : suppression du noir pur aux lignes 50–52 de `lentille.frag` lorsque les rayons déviés sortent de `[0,1]²` ou proviennent de derrière la caméra (`d.z ≤ 1e-6`), via échantillonnage lisse du fond tout-ciel.

### Fichiers exclusifs
- `natif/src/deviation.h`, `natif/src/lentille.h`, `natif/shaders/lentille.frag`, `natif/src/essai_lentille.cpp`, `natif/src/trous_noirs.h`

### Critères de vérification
- [ ] `glslang -V --quiet -Inatif/shaders natif/shaders/lentille.frag` retourne `0` erreur.
- [ ] Compilation CPU dans `/c/tmp/natif/build-kerr` sans erreur.
- [ ] `essai_lentille.exe` passe à 100 % : Soleil `1,7512″`, champ faible `0,3 %`, Sgr A* `53,3 µas`, M87* `39,7 µas`, Kerr `a*=0` == Schwarzschild `< 1e-5`, Kerr `a*=0,9, i=90°` D-shape Bardeen 1973, $r_s$ IAU 2015, test de profondeur, direction monde du repli ciel complet.

---

## Lot 5 — Migration Gaia DR4, Audit scientifique 2026 & Complétude (`@gaia-dr4`)

### Objectifs
- **Chaîne Gaia DR4 (`pipeline/natif/gaia_dr4_cdn.py` + `test_gaia_dr4.py`)** :
  - Multi-miroirs configurables (ESA CDN, ESA TAP, VizieR, GAVO) avec backoff exponentiel et reprise fichier par fichier.
  - Vérification SHA256/MD5 publiée, conversion Parquet zstd, nouvelles colonnes DR4 (`radial_velocity`, `radial_velocity_error`, `ruwe`, `non_single_star`, `ag_gspphot`, `ebpminrp_gspphot`), correction de point zéro parallaxe configurable (`-0,017 mas` par défaut dans `parallax_corr`, parallaxe brute préservée).
  - Garde-fou espace disque strict (`150 Go` libres minimum), pause jeu/GPU (`C:/tmp/natif/pause_carte.txt`), écriture atomique `.tmp → .txt` dans `donnees/pc/avancement/gaia_dr4.txt`.
  - Sonde réelle `--sonde` et `--trous-noirs` le 2 déc. 2026 avec consignation factuelle des réponses serveurs (sans jamais inventer de données).
- **Rapport d'audit scientifique 2026 (`docs/AUDIT_SCIENTIFIQUE_2026.md`)** : audit sourcé des 4 grands domaines avec étiquettes de confiance et classement (A) niveau recherche 2025–2026, (B) corrigé en Phase 3, (C) chantiers Phases 4–5.
- **Plan Superpowers (`docs/superpowers/plans/2026-12-02-phase3-science-kuiper.md`)** : présent document.
- **Mise à jour de `docs/completude.md`** : actualisation complète des totaux réels présents dans `donnees/pc/` au 2 déc. 2026.

### Fichiers exclusifs
- `pipeline/natif/gaia_dr4_cdn.py`, `pipeline/natif/test_gaia_dr4.py`
- `docs/AUDIT_SCIENTIFIQUE_2026.md`, `docs/superpowers/plans/2026-12-02-phase3-science-kuiper.md`, `docs/completude.md`
- `donnees/raw/gaia_dr4_bh.json` et `donnees/pc/gaia_dr4_bh.tsv` (uniquement si la sonde réelle TAP renvoie des objets publiés Gaia DR4)

### Critères de vérification
- [ ] `python -B pipeline/natif/test_gaia_dr4.py` passe à 100 % (garde-fou 150 Go, pause `pause_carte.txt`, atomicité `avancement/gaia_dr4.txt`, ZP parallaxe, reprise, bascule miroir timeout/503, intégrité, règle de vérité `--trous-noirs`).
- [ ] Sonde réelle `--sonde` et `--trous-noirs` exécutée le 2 déc. 2026 et résultats réels consignés dans `docs/AUDIT_SCIENTIFIQUE_2026.md` et `docs/completude.md`.

---

## Lot 6 — Intégration, Validation Vulkan GPU, 60 ips & Livraison (`@verifier`)

### Objectifs
- **Revue & intégration propre** : inspecter les modifications des Lots 1–5, appliquer les jonctions mineures éventuelles (`fenetre.cpp`, `interface_panneau.h`, `CMakeLists.txt`), vérifier qu'aucune des 69 branches locales n'est supprimée.
- **Contrôles sans GPU** :
  - `glslang -V --quiet -Inatif/shaders` sur tous les shaders (`0` erreur).
  - `python app/build.py` + 26 `.test.js` + contrôle R7 (`! grep -rn FATE_P app/src`).
  - `python pipeline/natif/test_gaia_unitaire.py` (`100 %`), `python -B pipeline/natif/test_gaia_dr4.py`, `python -B pipeline/natif/test_solaire_phase3.py`, `python -B pipeline/natif/test_science_phase3.py`, `python -B pipeline/test_hardening_tier5.py`.
  - Build Release Ninja complet dans `/c/tmp/natif/build-phase3`.
- **Contrôles GPU exclusifs RTX 5080 (fenêtre cachée, carte libre)** :
  - Contrôle préalable absence de `C:/tmp/natif/pause_carte.txt` et de jeu actif.
  - `bash natif/controle.sh /c/tmp/natif/build-phase3`.
  - Validation Vulkan `--validation` (`UNIVERS_VALIDATION=1`) et `--validation-gpu` (`UNIVERS_VALIDATION=gpu`, SDK `C:\VulkanSDK\1.4.363.1`) sur vue normale, Ceintures repères (Kuiper), Pluton/lunes, Sgr A* et M87* Kerr — **0 erreur, aucun code 3**.
  - Mesure de cadence 60 ips (`mesure_cadence.sh` + `resume_cadence.py` + `100 Ma/s` + Ceintures repères + Kerr actif) : **médiane et p95 `≤ 16,67 ms`**.
  - Captures visuelles de preuve : Ceinture de Kuiper (~45 UA), Comètes / Pluton + lunes, Sgr A* & M87* en métrique de Kerr + repli ciel complet.
- **Livraison PC & GitHub** :
  - Installation dans `donnees/pc/` via `pwsh natif/installer.ps1 -Build C:\tmp\natif\build-phase3`.
  - Vérification de l'intégrité des **256 liens physiques NTFS** dans `donnees/pc/`.
  - Mise à jour de `HANDOVER.md` et `docs/cadence.md`, commit propre sur `appli-pc` et push sur `origin/appli-pc`.

### Checklist finale de sortie Phase 3
- [ ] Lots 1, 2, 3, 4, 5 tous `[done]` et relus sans violation de `CLAUDE.md`.
- [ ] Tous les tests Python, JS, C++ et `glslang -V` verts à 100 %.
- [ ] `--validation` et `--validation-gpu` : `0` erreur sur tous les scénarios.
- [ ] Cadence RTX 5080 : `≤ 16,67 ms` en médiane et au 95ᵉ centile sur toutes les vues (dont Kuiper & Kerr).
- [ ] Captures de preuve archivées et inspectées visuellement.
- [ ] `installer.ps1` exécuté, `256` liens physiques NTFS intacts, `≥ 69` branches locales conservées, push `origin/appli-pc` réussi.
