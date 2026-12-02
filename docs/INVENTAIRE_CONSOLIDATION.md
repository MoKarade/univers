# Inventaire et Traçabilité de la Consolidation (35 dossiers → `c:\dev\univers`)

- **Date de vérification :** 2026-11-30T19:39:08Z (`consolidation_traceability_report.json`)
- **Commit code/tests vérifié (`<C1>`) :** `6d2fc7e` sur `appli-pc` (`696` commits sur la branche active, `835` commits toutes branches confondues ; consolidation tracée à `c4f5c5e` ; avec le présent commit de synchronisation documentaire `HEAD` : `appli-pc` (697 commits), total `--all` (836 commits))
- **État disque réel mesuré lors de la consolidation (`c4f5c5e`) :** `2 344` fichiers hors `.git/` (`2 728` fichiers incl. `.git/` à `c4f5c5e` ; `28 376 162 928` octets / `26,43 GiB`)
- **Manifeste de référence :** `baseline_35_manifest.json` (`21067` entrées, `33 137 802 711` octets)
- **Entrées non tracées (`untraced_count`) :** **0**
- **Dossiers restants dans `c:\dev` hors `univers` :** `[]` (aucun des 34 autres dossiers ne subsiste)
- **Liens physiques NTFS préservés dans `donnees/pc/` :** **256** / `280` fichiers

## Répartition exacte des 21 067 entrées

| Disposition (`consolidation_traceability_report.json`) | Nombre d'entrées | Justification |
|---|---:|---|
| `moved` | 2235 | Fichiers déplacés ou conservés à leur emplacement cible principal dans `c:\dev\univers` (`donnees/`, `captures/`, `pipeline/`, etc.) |
| `dedup_merged` | 13867 | Copies exactes SHA-256 fusionnées vers leur cible unique sur disque (`16 102` entrées dans l'arbre de travail avec `moved`, dont `00100M.track.eep`) |
| `git_superseded` | 3625 | Révisions antérieures et branches nommées conservées dans `c:\dev\univers\.git` (`3 140` blobs indexés à `c4f5c5e`, `29` HEAD vérifiés) |
| `git_metadata` | 1297 | Métadonnées internes `.git/` fusionnées (`1 272`) et pointeurs `.git` des `25` worktrees démontés proprement |
| `temp_junk_documented` | 43 | Artefacts régénérables documentés (`39` `__pycache__/*.pyc` + `2` anciens `dist/index.html` + `2` `essai.ppm`) |
| **Total** | **21067** | **100 % tracé (`UNTRACED = 0`)** |

## Charges déplacées et organisation cible dans `c:\dev\univers`

- `C:\dev\Univers-PC` → `donnees/pc/` (déplacement atomique même volume ; 280 fichiers, 256 liens physiques NTFS préservés)
- `C:\dev\univers-ondes-donnees` → `pipeline/ondes/` (7 scripts versionnés) + `donnees/ondes/` (984 fichiers de cache HiPS, paquets et journaux + 3 dossiers vides)
- `C:\dev\univers-contraint\pipeline\contraint\resultats` → `donnees/contraint/` (30 fichiers conservés avec les 20 `rcv*_1_genetic_128.npy`)
- `C:\dev\univers-natif\pipeline\fusion\sortie` → `pipeline/fusion/sortie/` (24 fichiers, gitignorés)
- `C:\dev\univers-natif\captures\interface-minimaliste.png` → `captures/interface-minimaliste.png`
- `C:\dev\univers-revue-captures\*.png` → `captures/revue-film1/` (7 captures)
- `C:\dev\univers-mist-dl\mist.txz` → `donnees/raw/mist.txz` (`00100M.track.eep` dédupliqué contre `pipeline/raw/mist_v1.2_feh0_00100M.track.eep`)
- Fichiers racine `c:\dev\univers-*.png` et `VP_VULKANINFO_*.json` → `captures/` et `docs/`

## Résumé par dossier d'origine (35 dossiers)

| Dossier d'origine | Entrées | Non tracées | Détail des dispositions |
|---|---:|---:|---|
| `Univers-PC` | 280 | 0 | `moved`: 280 |
| `univers` | 725 | 0 | `git_metadata`: 437, `git_superseded`: 66, `moved`: 220, `temp_junk_documented`: 2 |
| `univers-arbitres` | 601 | 0 | `dedup_merged`: 440, `git_metadata`: 1, `git_superseded`: 136, `moved`: 22, `temp_junk_documented`: 2 |
| `univers-audit` | 864 | 0 | `dedup_merged`: 472, `git_metadata`: 1, `git_superseded`: 150, `moved`: 241 |
| `univers-audit-doc` | 864 | 0 | `dedup_merged`: 712, `git_metadata`: 1, `git_superseded`: 151 |
| `univers-bac-a-sable` | 569 | 0 | `dedup_merged`: 446, `git_metadata`: 1, `git_superseded`: 121, `temp_junk_documented`: 1 |
| `univers-contraint` | 670 | 0 | `dedup_merged`: 446, `git_metadata`: 1, `git_superseded`: 133, `moved`: 85, `temp_junk_documented`: 5 |
| `univers-cycle` | 701 | 0 | `dedup_merged`: 546, `git_metadata`: 1, `git_superseded`: 154 |
| `univers-espace` | 713 | 0 | `dedup_merged`: 561, `git_metadata`: 1, `git_superseded`: 151 |
| `univers-etoiles` | 552 | 0 | `dedup_merged`: 352, `git_metadata`: 75, `git_superseded`: 122, `moved`: 3 |
| `univers-expo` | 723 | 0 | `dedup_merged`: 572, `git_metadata`: 1, `git_superseded`: 150 |
| `univers-fiche` | 684 | 0 | `dedup_merged`: 533, `git_metadata`: 1, `git_superseded`: 148, `temp_junk_documented`: 2 |
| `univers-fige` | 109 | 0 | `dedup_merged`: 104, `git_superseded`: 5 |
| `univers-gaia-eclat` | 552 | 0 | `dedup_merged`: 437, `git_metadata`: 1, `git_superseded`: 114 |
| `univers-galaxie` | 465 | 0 | `dedup_merged`: 358, `git_metadata`: 1, `git_superseded`: 106 |
| `univers-gaz` | 830 | 0 | `dedup_merged`: 674, `git_metadata`: 1, `git_superseded`: 155 |
| `univers-gaz-film3` | 555 | 0 | `dedup_merged`: 413, `git_metadata`: 1, `git_superseded`: 124, `moved`: 17 |
| `univers-gravite` | 111 | 0 | `dedup_merged`: 102, `git_superseded`: 9 |
| `univers-hors-galaxies` | 555 | 0 | `dedup_merged`: 439, `git_metadata`: 1, `git_superseded`: 115 |
| `univers-interface` | 880 | 0 | `dedup_merged`: 713, `git_metadata`: 1, `git_superseded`: 50, `moved`: 108, `temp_junk_documented`: 8 |
| `univers-m77` | 710 | 0 | `dedup_merged`: 557, `git_metadata`: 1, `git_superseded`: 152 |
| `univers-mist-dl` | 2 | 0 | `dedup_merged`: 1, `moved`: 1 |
| `univers-natif` | 1030 | 0 | `dedup_merged`: 219, `git_metadata`: 431, `git_superseded`: 124, `moved`: 248, `temp_junk_documented`: 8 |
| `univers-nuages` | 836 | 0 | `dedup_merged`: 674, `git_metadata`: 1, `git_superseded`: 154, `moved`: 7 |
| `univers-ondes` | 408 | 0 | `dedup_merged`: 311, `git_metadata`: 1, `git_superseded`: 93, `temp_junk_documented`: 3 |
| `univers-ondes-donnees` | 991 | 0 | `git_superseded`: 6, `moved`: 985 |
| `univers-perf` | 872 | 0 | `dedup_merged`: 812, `git_metadata`: 1, `git_superseded`: 54, `moved`: 5 |
| `univers-precision` | 560 | 0 | `dedup_merged`: 429, `git_metadata`: 1, `git_superseded`: 117, `moved`: 6, `temp_junk_documented`: 7 |
| `univers-revue` | 811 | 0 | `dedup_merged`: 579, `git_metadata`: 1, `git_superseded`: 231 |
| `univers-revue-captures` | 7 | 0 | `moved`: 7 |
| `univers-sources` | 508 | 0 | `dedup_merged`: 142, `git_metadata`: 329, `git_superseded`: 33, `temp_junk_documented`: 4 |
| `univers-spirales` | 553 | 0 | `dedup_merged`: 436, `git_metadata`: 1, `git_superseded`: 116 |
| `univers-structures` | 581 | 0 | `dedup_merged`: 455, `git_metadata`: 1, `git_superseded`: 125 |
| `univers-temps` | 567 | 0 | `dedup_merged`: 446, `git_metadata`: 1, `git_superseded`: 120 |
| `univers-vue` | 628 | 0 | `dedup_merged`: 486, `git_metadata`: 1, `git_superseded`: 140, `temp_junk_documented`: 1 |
