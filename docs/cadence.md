# Cadence de l'appli PC (20 novembre 2026)

Demande de Marc : « 60 images par seconde constantes, faire les calculs en amont pour libérer l'affichage ».

## Comment c'est mesuré

- `src/chrono.h` : chronomètre par image, allumé seulement par `UNIVERS_CHRONO=<fichier.csv>`. Côté processeur, temps entre
  repères posés dans la boucle (`fenetre.cpp`) ; côté carte, horodatages Vulkan posés entre les étapes du dessin, lus à
  l'image suivante sans attente. Éteint, il ne coûte rien.
- `natif/mesure_cadence.sh` : balayage du zoom de 10 µal à 10 Gal autour du Soleil (16 vues, 40 images chacune), à quatre
  dates (aujourd'hui, +1 Ma, +100 Ma, +4 Ga). `natif/resume_cadence.py` fait le tableau ; `--saccades` liste les images
  au-dessus de 25 ms et les étapes qui pèsent dans chacune.
- Zoom continu (une distance par image) : `UNIVERS_BALAYAGE="1e-5:1e10:900:-"` (le « - » n'écrit aucune image).
- Temps qui défile : `--date 500000027 --trajet 27,0 --vitesse 1e8 --horloge-reelle` (100 Ma par seconde, 5 s).
- Fenêtre cachée 1600 × 900 [Certain]. L'appli n'est pas déclarée « consciente de l'échelle d'affichage » : sur l'écran 4K de
  Marc (échelle 225 %), Windows lui donne une fenêtre agrandie d'environ 1711 × 941 points, agrandie ensuite à l'écran. La
  taille mesurée est donc proche de la vraie [Probable].
- Carte graphique seule (grand calcul en pause) pour les mesures de carte : avec lui, une étape de 1 ms en pèse 350.

## Ce qui ralentissait (mesuré) et ce qui a été fait

| Goulot mesuré | Avant | Correction | Après |
|---|---|---|---|
| Choix des étoiles Gaia et Gaia B (processeur, un seul cœur), vu de loin | jusqu'à 30 ms | tranches de feuilles sur 16 cœurs, remises dans l'ordre (`parallele.h`, `gaia.h`) ; fait avant d'attendre la carte | ~2 ms, en temps masqué |
| Étoiles visibles du modèle, vues de près, dans le futur (carte) | 30 à 47 ms | partie propre à chaque étoile (orbite, 16 lectures de poussière, vieillissement) calculée une fois par image et par étoile dessinée (`gaia_traceur.comp`), au lieu de 16 fois (une par étoile du sous-nuage) | 4 à 7 ms |
| Orbite multipliée par zéro (près d'aujourd'hui, film à la date exacte) | 2 accélérations par étoile | sautée quand son poids vaut exactement zéro | identique |
| Calcul des états du film refait à chaque image, temps arrêté | 2 à 4 ms | sauté quand date, Soleil et film n'ont pas changé | 0 |
| Naines : points retirés au hasard à chaque image quand le temps défile | 15 ms | tirés une fois, puis seulement replacés | ~1 ms |
| Orbites des étoiles nommées (un seul cœur), refaites deux fois par image près d'une limite de pas (aujourd'hui en est à 27 ans) | 3 à 16 ms | 16 cœurs et deux pas gardés | < 0,5 ms |
| Formes des galaxies (processeur) | 1,4 ms | 16 cœurs, mêmes plafonds dans le même ordre | ~0,7 ms |
| Affichage : attendait la fin du dessin, puis tout le travail du processeur venait après | — | l'image est affichée après le travail suivant du processeur qui ne touche pas à la carte | 3 à 5 ms gagnées |

## Images par seconde (carte seule, médiane)

Avant (`appli-pc` du 20/11) puis après les corrections mesurées sur carte seule (avant le report de l'affichage).

| Date | Pire échelle avant | Pire échelle après | Meilleure après |
|---|---|---|---|
| Aujourd'hui | 20 (10⁵ al) | 42 (10⁴ al) | 84 |
| +1 Ma | 20 (10⁹ al) | 37 (10⁴ al) | 70 |
| +100 Ma | 23 (10⁴ al) | 91 | 123 |
| +4 Ga | 17 (près) | 36 (10⁵ al) | 114 |
| Temps qui défile à 100 Ma/s | 9 à 12 | 43 (carte partagée) | — |

## Image inchangée

Captures comparées à l'appli d'avant, mêmes vues (3 dates × 3 distances) :
- tri sur plusieurs cœurs, calculs sautés : identiques au pixel près aux dates futures ;
- précalcul des étoiles du modèle : même lumière moyenne (à 0,001 près sur 255) ; au plus 29 pixels sur 1,44 million changent
  de plus de 1 %, un point qui tombe dans le pixel voisin (arrondi d'un calcul fait ailleurs) ;
- aujourd'hui : seuls l'heure affichée et un trait de l'interface qui suit l'horloge réelle changent.

## Après la PR 137

- PR 138 : la mise à jour du cycle de vie des étoiles (PR 136) coûtait 10 à 14 ms par image sur un seul cœur ; sur tous les
  cœurs : 1,6 ms [mesuré].
- Lecture de l'état d'orbite sautée quand son poids vaut zéro (près d'aujourd'hui) : 32 octets de moins par étoile Gaia, soit
  ~4,5 Go par image vers 10 000 al ; image identique [mesuré sur captures ; gain de temps non mesuré carte seule : le grand
  calcul occupait la carte jusqu'à minuit].
- Essai : étoiles Gaia ajoutées par un calcul dans une somme exacte par pixel (`gaia_points.h`, `shaders/gaia_points.comp`),
  au lieu du tracé de points. Carte libre : 10 à 30 % plus rapide sur ce dessin, image quasi identique (un peu plus claire,
  +0,7 % au plus : les étoiles très faibles ne se perdent plus à l'addition en demi-flottants). Carte partagée avec le grand
  calcul : 0,3 image/s contre 4 avec le tracé de points (le calcul de l'appli passe après celui du grand calcul). Gardé
  seulement derrière `UNIVERS_POINTS=calcul` ; le tracé de points reste la règle.

## Mesure finale (22/11/2026, carte seule, `appli-pc` avec les PR 137, 138, 143 et celles des autres fils jusqu'à la 142)

| Date | Pire échelle (im/s) | Autres échelles |
|---|---|---|
| Aujourd'hui | 43 (10⁴ al), 60 (10⁵ al), 62 (10³ al) | 72 à 112 |
| +1 Ma | 41 (10⁴ al), 47 (10³ al) | 55 à 108 |
| +100 Ma | 71 (10⁴ al) | 80 à 125 |
| +4 Ga | 52 (10⁵ al) | 67 à 101 |
| Temps à 100 Ma/s, vu de 30 000 al | 32 | — |

Au départ (20/11) : pire 17 à 23 im/s selon la date ; temps qui défile 9 à 12. [Mesuré]

## Ce qui ralentissait encore en Phase 1 et ce qui a été levé (Phase 2a + 2b, 30 nov. – 2 déc. 2026)

| Goulot mesuré en Phase 1 | Avant (Phase 1, 30/11) | Correction | Après (Finale, 02/12) |
|---|---|---|---|
| Attente bloquante entre deux images (~5 ms CPU après la carte, `endOnce` / tampons simples) | 1 image en vol | 2 images en vol (`kFrames = 2`), tampons doublés/en anneau, barrière inter-images sans `vkDeviceWaitIdle` | Masqué en recouvrement CPU–GPU `[Mesuré]` |
| ~140 M points Gaia vers 10 000 al (tracé de points `23,21–24,07 ms` médiane) | `23,21 ms` (`0 aj.`), `24,07 ms` (`+1 Ma`) | Activation par défaut du calcul dans une somme entière (`gaia_points.comp` / `GaiaPointsSum`) quand la carte est libre (`!partage.light`), avec repli au-dessus du seuil d'exposition et lissage continu de `fluxMin` | `12,25 ms` (`0 aj.`), `12,14 ms` (`+1 Ma`) `[Mesuré]` |
| Saturation à 10⁵ al / +4 Ga (6 M d'étoiles du modèle sur peu de pixels) | `17,01 ms` (p95 `17,43 ms`, `59 im/s`) | Repli des sous-nuages lointains / galaxie entière à distance (`gaia.h`), tri et précalcul optimisés | `3,78 ms` (p95 `3,95 ms`, `265 im/s`) `[Mesuré]` |
| Temps qui défile à `100 Ma/s` (`--vitesse 1e8 --horloge-reelle`, `30 000 al`) | Actif `23,68 ms` (p95 `30,52 ms`, `42 im/s`) ; arrêt `18,49 ms` | Film v3 en `pStaging_` + lecture d'avance alternée (`filmTurn`, `requestAhead(true)`), passe unique `GalaxyShapes::prepare`, cache `galIndices_` (`simulation.h`), `drawLabels` sans allocation | Actif `8,89 ms` (p95 `15,21 ms`, `113 im/s`) ; arrêt `5,53 ms` (p95 `5,70 ms`, `181 im/s`) `[Mesuré]` |
| Lentille gravitationnelle active (`lentille.frag`, `LensPass`, `PoseAuto`) | absente sur `appli-pc` | Portage depuis `etoiles-vie` (`deviation.h`, `lentille.h`, `lentille.frag`), table RK4 parallèle (`fillTable`), sortie `lens.target` vers `screenLens` et `autoPose` | Soleil `6,71 ms` (p95 `7,35 ms`) ; Sgr A* `5,96 ms` (p95 `6,56 ms`), dont passe `lentille` `1,43–1,47 ms` GPU `[Mesuré]` |

## Mesures complètes Avant / Après sur RTX 5080 (fenêtre cachée `1600×900`, carte libre) [Certain]

Toutes les vues des 4 balayages (`64` points de vue de `10⁻⁵` à `10¹⁰ al`, 40 images par vue, 5 premières écartées), le trajet à `100 Ma/s` et les vues sous lentille active respectent `≤ 16,67 ms` en médiane et au 95ᵉ centile `[Mesuré]` :

| Scénario / Date | Pire médiane avant (Phase 1) | Pire 95ᵉ centile avant | Pire médiane après (Finale) | Pire 95ᵉ centile après | Meilleure médiane après | Statut |
|---|---|---|---|---|---|---|
| Aujourd'hui (`maintenant`, 16 vues) | `23,21 ms` (`43 im/s`, `10⁴ al`) | `23,61 ms` | `12,25 ms` (`82 im/s`, `10⁴ al`) | `12,35 ms` | `5,91 ms` (`169 im/s`) | Mesuré |
| `+1 Ma` (`1000027`, 16 vues) | `24,07 ms` (`42 im/s`, `10⁴ al`) | `25,87 ms` | `13,65 ms` (`73 im/s`, `10³ al`) | `14,01 ms` | `5,42 ms` (`184 im/s`) | Mesuré |
| `+100 Ma` (`100000027`, 16 vues) | `12,25 ms` (`82 im/s`, `10⁻⁵ al`) | `14,58 ms` | `5,73 ms` (`175 im/s`, `10⁴ al`) | `6,18 ms` | `3,41 ms` (`293 im/s`) | Mesuré |
| `+4 Ga` (`4000000027`, 16 vues) | `17,01 ms` (`59 im/s`, `10⁵ al`) | `17,43 ms` | `6,81 ms` (`147 im/s`, `10⁴ al`) | `7,74 ms` | `3,52 ms` (`284 im/s`) | Mesuré |
| Temps rapide `100 Ma/s` actif (`< 500 Ma`) | `23,68 ms` (`42 im/s`) | `30,52 ms` | `8,89 ms` (`113 im/s`) | `15,21 ms` | — | Mesuré |
| Temps rapide `100 Ma/s` arrêté (`≥ 500 Ma`) | `18,49 ms` (`54 im/s`) | `19,19 ms` | `5,53 ms` (`181 im/s`) | `5,70 ms` | — | Mesuré |
| Lentille active : Soleil (`2e-4 al`, `0,5°`) | — | — | `6,71 ms` (`149 im/s`) | `7,35 ms` | — | Mesuré |
| Lentille active : Sgr A* (`5,37e-5 al`, `60°`) | — | — | `5,96 ms` (`168 im/s`) | `6,56 ms` | — | Mesuré |

À noter : dans `resume_cadence.py --saccades`, les 16 images `k = 40, 80, ..., 600` (à ~`400 ms`) correspondent à l'écriture disque des captures `b_NNN.ppm` par `UNIVERS_BALAYAGE` (non représentatives du rendu) `[Certain]`. Le mécanisme de pause GPU (`C:/tmp/natif/pause_carte.txt`, `carte_partagee.h`, `mesure_cadence.sh`, `pipeline/fusion/carte.py`) interrompt proprement les mesures sans lancer `univers.exe` `[Mesuré]`.

- **Contexte des captures `+4 Ga` (`avant_4ga_100k` vs `apres_4ga_100k`)** `[Mesuré]` : la mesure Phase 1 (`30/11`, `cadence-phase1-base/4000000027.log`) utilisait le **Film v2** (`ancres des galaxies voisines dans le film : lues`, `999 999` étoiles), tandis que la mesure finale (`02/12`, `cadence-finale/4000000027.log`) utilise le **Film v3** (`film v3`, `ancres des galaxies voisines dans le film : absentes (centre ecrit par le calcul)`, `4 000 000 + 4 500 000` traceurs). Cela explique le déplacement du *Grand Nuage de Magellan* (haut-droite en Phase 1, bas-droite derrière la barre de temps en Finale), la barre de la Voie lactée, l'orbite du Soleil et la densité stellaire restant fidèles `[Certain]`.
- **Note lentille fort champ (`lentille.frag:50-52`, `preuve_sgra.png`)** `[Certain]` : sous fort champ à `60°`, l'écrêtage de la texture HDR 2D dans `[0, 1]` (repris à l'identique de `etoiles-vie` `c877e36`) formait un ovale noir vertical en Phase 2 ; **résolu en Phase 3 (02/12/2026)** par le repli tout-ciel équirectangulaire (`skyFallback` construit depuis `etoiles.bin` + repli galactique continu) et le fondu bord conditionné au déplacement `length(s - uv)`.

## Mesures Phase 3 sur RTX 5080 (02/12/2026, fenêtre cachée `1600×900`, carte libre) [Certain]

Mesurées sur `C:\tmp\natif\build-phase3\univers.exe` (Ceintures repères activées par défaut, 437 lunes `kMax = 512`, Pluton/lunes en sphères neutres, métrique de Kerr + disque Doppler EHT + repli tout-ciel, 19 trous noirs stellaires BlackCAT/DR3 + 23 nouveaux trous noirs dormants Gaia DR4 `BH4–BH26`) :

| Scénario / Date (Phase 3) | Pire médiane | Pire 95ᵉ centile | Meilleure médiane | Détail GPU clé | Statut |
|---|---|---|---|---|---|
| Aujourd'hui (`maintenant`, 16 vues) | `12,3 ms` (`81 im/s`, `10⁴ al`) | `12,3 ms` | `5,7 ms` (`176 im/s`) | `asteroides` `0,6–2,2 ms`, `Gaia` `4,8 ms` | Mesuré |
| `+1 Ma` (`1000027`, 16 vues) | `14,0 ms` (`71 im/s`, `10³ al`) | `14,0 ms` | `6,5 ms` (`155 im/s`) | `Gaia` `5,6 ms`, `Gaia B` `2,2 ms` | Mesuré |
| `+100 Ma` (`100000027`, 16 vues) | `6,1 ms` (`164 im/s`, `10 al`) | `8,4 ms` (`10¹⁰ al`) | `3,7 ms` (`267 im/s`) | `modele` `1,6 ms` | Mesuré |
| `+4 Ga` (`4000000027`, 16 vues) | `7,3 ms` (`138 im/s`, `10³ al`) | `8,4 ms` (`10⁴ al`) | `3,5 ms` (`284 im/s`) | `precalcul modele` `3,4 ms` | Mesuré |
| Ceintures repères — Kuiper (`45 UA`, `7,12e-4 al`) | `9,2 ms` (`109 im/s`) | `10,4 ms` | — | `carte 9,1 ms` (1 seul draw call GPU) | Mesuré |
| Lentille Kerr + EHT + ciel complet : **Sgr A*** (`35 r_s`, `4,7e-5 al`) | `6,3 ms` (`158 im/s`) | `8,6 ms` | — | passe `lentille` `2,4 ms` GPU | Mesuré |
| Lentille Kerr + EHT + ciel complet : **M87*** (`35 r_s`, `0,071 al`) | `6,0 ms` (`168 im/s`) | `7,7 ms` | — | passe `lentille` `3,0 ms` GPU | Mesuré |
| Temps rapide `100 Ma/s` (`30 000 al`, actif `< 500 Ma`, bureau IDE chargé) | `12,54 ms` (`80 im/s`) | `22,36 ms` (CPU IDE ; GPU `8,52 ms` méd. / `12,58 ms` p95) | Arrêt `≥ 500 Ma` : `5,98 ms` (`167 im/s`), p95 `8,70 ms` | Contrôle A/B simultané sur binaire Phase 2 : `12,78 ms` méd. / `22,88 ms` p95 (zéro régression, −0,24 ms) | Mesuré |
