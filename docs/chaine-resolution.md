# Refaire le grand calcul à une autre résolution (20 M, puis 50 M de particules)

Écrit le 23 novembre 2026, mis à jour le **2 décembre 2026 (Phase 4)** pour le dépôt consolidé `c:\dev\univers` (branche `appli-pc`). Marc : « fiabilité maximale possible, pour tout ». Le film 3 du PC tourne à 9,8 M de particules de masse ; un état « aujourd'hui » ne se gonfle pas (la barre et les bras dépendent du nombre de particules), donc toute la chaîne se refait à chaque résolution.

Tout le code est sur la branche `appli-pc`, dossier `pipeline/fusion`. `F` est le facteur de résolution : 1 = film 3 (9,8 M), 2 = 19,6 M (film 20 M), 5 = 49 M (film 50 M).

## Kit Google Colab clé en main (20 M et 50 M, zéro coût hors exécution)

- **Notebook prêt à ouvrir** : `pipeline/fusion/univers_colab_20m_50m.ipynb` (JSON Jupyter valide, formulaires `#@param` pour choisir `FACTEUR_F = 2` ou `5`, `MODE_GAZ = 1` isotherme tiède ou `2` `GazThermique`, `SAUVEGARDE_MA = 14`, `PAS_RENCONTRE_MA = 0.0625`).
- **Lanceur Linux** : `pipeline/fusion/lancer_colab.sh <dossier_sortie>` (sans aucun chemin Windows codé en dur). Si `<dossier_sortie>/film/reprise.npz` et `film.json` existent déjà sur Google Drive, le script bascule automatiquement en **reprise légère** sans exiger `UNIVERS_DONNEES`, `UNIVERS_GALAXIES` ni `UNIVERS_ETAT` ; il ne relit que le code, `maree_ciel_reel.csv` et `<dossier_sortie>/film/`, en sauvegardant toutes les `14 Ma` pour absorber sans perte les coupures Colab (12 h / 24 h).
- **Zéro coût** tant que Marc n'ouvre et n'exécute pas le notebook sur un runtime GPU payant.

## Reprise sécurisée sur le PC local (`C:\tmp\natif\vingt-fin`, +6,074 → +10,00 Ga)

Le film 20 M démarré sur Colab puis poursuivi sur le PC (`C:\tmp\natif\vingt-fin`, `19 600 000` particules de masse + `8 500 041` étoiles visibles = `28 100 041` particules) s'est arrêté le **28/11 à 19 h 48** (code `1`, suivi à 19 h 51 d'une erreur pilote Windows `nvlddmkm` dans `garde_carte.log`). L'audit du 02/12/2026 (`[Certain]`) montre que :
- `film/reprise.npz` (`2,30 Go`) est **100 % sain** à **`t = +6,074 Ga`** (`0` valeur non finie sur `pos`, `vel`, `m`, `eps`, `h_gaz` ; `film.json` v3 jusqu'à `+6,080 Ga`).
- Le crash venait d'un seuil VRAM trop haut dans l'ancien `carte.py` (`7 000 Mo` alors que le calcul 20 M occupe déjà ~12–14 Go des 16 Go de la RTX 5080) et de la non-détection des jeux DX12/Vulkan absents de `--query-compute-apps`.
- `pipeline/fusion/carte.py` est durci (seuil VRAM autres processus ramené à **`1 500 Mo`**, utilisation GPU autres `> 25 %`, détection processus Windows + GPU, libération immédiate des pools mémoire CuPy `free_all_blocks()`, commande 1 ligne `--pause` / `--reprendre`).
- Gestionnaire dédié `pipeline/fusion/reprendre_vingt_fin.ps1` :
  - `pwsh -NoProfile -File pipeline/fusion/reprendre_vingt_fin.ps1 -Verifier` (audit complet lecture seule)
  - `pwsh -NoProfile -File pipeline/fusion/reprendre_vingt_fin.ps1 -Lancer` (reprise détachée sans fenêtre, `UNIVERS_SAUVEGARDE_MA=14`, `--pas-rencontre-ma=0.0625`, `UNIVERS_CEDER=1`, `UNIVERS_CHANGER_CODE=1`)
  - `pwsh -NoProfile -File pipeline/fusion/reprendre_vingt_fin.ps1 -Pause` / `-Reprendre` (pose/lève `C:/tmp/natif/pause_carte.txt` en 1 ligne)
  - `pwsh -NoProfile -File pipeline/fusion/reprendre_vingt_fin.ps1 -Basculer` (vérifie `+10,00 Ga` + `essai_film.exe`, sauvegarde `film_dossier.txt.bak` et bascule `donnees/pc/film_dossier.txt` vers `C:/tmp/natif/vingt-fin/film`).

## Ce qu'il faut sur la machine (chaîne complète hors reprise légère)

- le dépôt (branche `appli-pc`), python avec `cupy`, `scipy`, `numpy` ;
- un dossier de données `$D` rangé comme `C:/tmp/natif` : `gaia/gaia.bin`, `gaia/gaia_b.bin`, `gaia/gaia_agrege.bin`,
  `donnees/etoiles.bin`, `donnees/etoiles-visibles/` (contrats des étoiles visibles, dont
  `etoiles_visibles_voie_lactee.npz.film1`), `spirales-sortie/` (contrats des voisines) ;
- la marée : `maree_ciel_reel.csv` (`pipeline/contraint/tables_raccord/ciel_reel/`) ;
- les traceurs, qui ne dépendent pas de la résolution : `C:/tmp/natif/groupe-local-3/traceurs/gaia.npz` et `naines.npz` ;
- l'état de départ des orbites déjà réglé : `C:/tmp/analyse-architecture/galaxies/v25/tir11/etat_corrige.json`.

## (a) et (b) Galaxies de départ, halo tournant compris — processeur seul

```bash
bash pipeline/fusion/tirer_galaxies.sh <galaxies> 2
```

AGAMA s'installe au premier passage (compilation). Sortie : `<galaxies>/plein/*.npz`. L'adoucissement suit N^(−1/3)
tout seul (× 0,79 à F = 2, × 0,58 à F = 5). Fait pour F = 2 sur le PC : `C:/tmp/analyse-architecture/galaxies/v26/plein`.

## (c) Réglage des orbites — 2 ou 3 tirs à basse résolution (environ 2 M de particules chacun)

```bash
cd pipeline/fusion
python -u rencontre.py tir <galaxies>/plein <tirs>/tir1 --fraction=0.1 --etat=<v25/tir11/etat_corrige.json> --releve-ma=50 --maree=<maree.csv>
python -u rencontre.py tir <galaxies>/plein <tirs>/tir2 --fraction=0.1 --etat=<tirs>/tir1/etat_corrige.json --releve-ma=50 --maree=<maree.csv>
python -u rencontre.py tir <galaxies>/plein <tirs>/tir3 --fraction=0.1 --etat=<tirs>/tir2/etat_corrige.json --releve-ma=50 --maree=<maree.csv>
```

(`--fraction=0.04` à F = 5.) Bon quand la fin du journal donne chaque galaxie à moins de 3 kpc de sa place mesurée
(référence : tir 11 du 20/11, 1,1 à 2,2 kpc). Le Petit Nuage est replacé d'office il y a 300 Ma (c'est écrit dans l'état).

## (d) Les deux passes, la barre, les étoiles visibles, puis le film — un seul lanceur, qui reprend où il s'est arrêté

```bash
export UNIVERS_PYTHON=python UNIVERS_DONNEES=$D
export UNIVERS_GALAXIES=<galaxies>/plein UNIVERS_ETAT=<tirs>/tir3/etat_corrige.json
export UNIVERS_CONTRAT=$D/donnees/etoiles-visibles/etoiles_visibles_voie_lactee.npz.film1 UNIVERS_CONTRATS_VOISINES=$D/spirales-sortie
export UNIVERS_GAZ=1 UNIVERS_EFFICACITE=0.0115 UNIVERS_MAREE=<maree.csv>
export UNIVERS_FILM=3 UNIVERS_GAIA=<traceurs>/gaia.npz UNIVERS_NAINES=<traceurs>/naines.npz UNIVERS_FIN_GA=10
bash pipeline/fusion/lancer_colab.sh <sortie>
```

Étapes, dans `<sortie>/journal.txt` : passe 1 (−1,25 Ga à aujourd'hui), mesure de la barre, passe 2 avec la barre de la
Voie lactée calée, Andromède tournée sur elle-même (`tour.json`), contrôle de l'arrivée, plan du disque calé, étoiles
visibles tirées de la masse (`etoiles/`), film (`film/`). Relancer la même commande reprend à la dernière sauvegarde
(toutes les 50 Ma). Pour s'arrêter après les passes : `UNIVERS_FIN_GA=0.1` (film d'essai de 100 Ma), puis relancer avec 10
après avoir déplacé `film/`.

Contrôles à faire avant le film long (valeurs du film 3 à 9,8 M, entre parenthèses) :
- arrivée des quatre voisines à moins de 3 kpc (1,2 ; 0,9 ; 0,95 ; 2,7) ;
- barre de la Voie lactée : force 0,25 à 0,30 entre 2 et 4 kpc, à moins de 5° de la direction mesurée (0,258 ; 2°) ;
- `python pipeline/fusion/barre_rayon.py <sortie>/passage1.npz 0` : gaz + étoiles nées de la Voie lactée ≈ 200 000 × F
  particules (157 800 + 42 100), sinon le retour de masse est faux ;
- film d'essai de 100 Ma : rayons des vieilles étoiles de chaque galaxie stables à 3 % près.

Pas de temps : 0,25 Ma. À F = 5, vérifier d'abord sur 100 Ma que l'énergie ne dérive pas plus qu'à F = 1 (0,008 % en
100 Ma) ; sinon ajouter `--pas-ma` au mode futur (à coder : le pas est fixé dans `avancer`).

## (e) Bulletin de la Voie lactée seule — pour savoir si le réglage v24 tient à cette résolution

```bash
cd pipeline/fusion
python -u stabilite_tir.py <galaxies>/brut/voie_lactee.npz 2.25 <bulletin>/vl_tir.json --releve-ma=10 --halo-tourne=0.35 --gaz=1 --efficacite=0.0115 --instantanes=0.25
python bulletin.py <bulletin>/vl_tir_t1.25.npz <bulletin>/vl_tir.json 1.25
```

(Fichier `brut/` : le halo n'y est pas encore tourné, `--halo-tourne` le fait.) Référence à 3,5 M (v24, 20/11) : barre
36,9 km/s/kpc et 5 kpc à 1,25 Ga, force 0,25, tout dans la marge des mesures sauf l'agitation au Soleil (46 pour 35 ± 5).
Si la barre sort de la marge, retoucher les options du tirage de la Voie lactée dans `tirer_galaxies.sh`.

## Mémoire et durées (mesures du PC, RTX 5080, 23/11)

- film 3 (9,8 M + 15,4 M de traceurs) : 11,4 Go de carte, 228 s pour 10 Ma au calme ;
- à F = 2 avec les traceurs : environ 16 Go, donc pas sur la 5080 ; durées estimées sur la G4 : passes ~16 h, film ~70 h ;
- à F = 5 : passes ~40 h, film ~130 h [estimations en N log N, à mesurer sur 15 minutes avant tout calcul long].
