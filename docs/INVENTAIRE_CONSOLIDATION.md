# Inventaire et Traçabilité de la Consolidation (35 dossiers → `c:\dev\univers`)

- **Date de vérification :** 2026-11-30T16:36:30Z
- **Manifeste de référence :** `baseline_35_manifest.json` (`21067` entrées, `33 137 802 711` octets)
- **Entrées non tracées (`untraced_count`) :** **0**
- **Dossiers restants dans `c:\dev` hors `univers` :** `[]` (aucun des 34 autres dossiers ne subsiste)
- **Liens physiques NTFS préservés dans `donnees/pc/` :** **256** / `280` fichiers

## Répartition exacte des 21 067 entrées

| Disposition | Nombre d'entrées | Justification |
|---|---:|---|
| `present_in_working_tree` | 16250 | Présent à son emplacement dans `c:\dev\univers` (travail actif ou données déplacées dans `donnees/`, `captures/`, `pipeline/`) |
| `preserved_in_git_history` | 3476 | Anciennes révisions et branches nommées conservées dans l'entrepôt Git unifié (`c:\dev\univers\.git`, 3030 blobs indexés, 29 HEAD vérifiés) |
| `consolidated_git_object_store` | 1272 | Métadonnées internes `.git/` fusionnées dans `c:\dev\univers\.git` (`git fsck --full` valide) |
| `disposed_git_worktree_pointer` | 25 | Pointeurs `.git` des 25 worktrees démontés proprement (chaque commit HEAD conservé dans `.git`) |
| `explicit_disposition_regenerable_pyc` | 39 | Caches Python `__pycache__/*.pyc` régénérables |
| `explicit_disposition_regenerable_build` | 2 | Anciens `dist/index.html` régénérés par `python app/build.py` |
| `explicit_disposition_temp_duplicate` | 2 | Doublons `essai.ppm` jetables identiques octet pour octet à `129446e8:essai.ppm` |
| `explicit_disposition_deduplicated` | 1 | `00100M.track.eep` de `univers-mist-dl` identique SHA-256 à `pipeline/raw/mist_v1.2_feh0_00100M.track.eep` |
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
| `Univers-PC` | 280 | 0 | `present_in_working_tree`: 280 |
| `univers` | 725 | 0 | `consolidated_git_object_store`: 437, `explicit_disposition_regenerable_build`: 1, `explicit_disposition_regenerable_pyc`: 1, `present_in_working_tree`: 224, `preserved_in_git_history`: 62 |
| `univers-arbitres` | 601 | 0 | `disposed_git_worktree_pointer`: 1, `explicit_disposition_regenerable_pyc`: 2, `present_in_working_tree`: 466, `preserved_in_git_history`: 132 |
| `univers-audit` | 864 | 0 | `disposed_git_worktree_pointer`: 1, `present_in_working_tree`: 718, `preserved_in_git_history`: 145 |
| `univers-audit-doc` | 864 | 0 | `disposed_git_worktree_pointer`: 1, `present_in_working_tree`: 717, `preserved_in_git_history`: 146 |
| `univers-bac-a-sable` | 569 | 0 | `disposed_git_worktree_pointer`: 1, `explicit_disposition_temp_duplicate`: 1, `present_in_working_tree`: 450, `preserved_in_git_history`: 117 |
| `univers-contraint` | 670 | 0 | `disposed_git_worktree_pointer`: 1, `explicit_disposition_regenerable_pyc`: 5, `present_in_working_tree`: 543, `preserved_in_git_history`: 121 |
| `univers-cycle` | 701 | 0 | `disposed_git_worktree_pointer`: 1, `present_in_working_tree`: 551, `preserved_in_git_history`: 149 |
| `univers-espace` | 713 | 0 | `disposed_git_worktree_pointer`: 1, `present_in_working_tree`: 566, `preserved_in_git_history`: 146 |
| `univers-etoiles` | 552 | 0 | `consolidated_git_object_store`: 75, `present_in_working_tree`: 359, `preserved_in_git_history`: 118 |
| `univers-expo` | 723 | 0 | `disposed_git_worktree_pointer`: 1, `present_in_working_tree`: 577, `preserved_in_git_history`: 145 |
| `univers-fiche` | 684 | 0 | `disposed_git_worktree_pointer`: 1, `explicit_disposition_regenerable_pyc`: 2, `present_in_working_tree`: 538, `preserved_in_git_history`: 143 |
| `univers-fige` | 109 | 0 | `present_in_working_tree`: 104, `preserved_in_git_history`: 5 |
| `univers-gaia-eclat` | 552 | 0 | `disposed_git_worktree_pointer`: 1, `present_in_working_tree`: 441, `preserved_in_git_history`: 110 |
| `univers-galaxie` | 465 | 0 | `disposed_git_worktree_pointer`: 1, `present_in_working_tree`: 362, `preserved_in_git_history`: 102 |
| `univers-gaz` | 830 | 0 | `disposed_git_worktree_pointer`: 1, `present_in_working_tree`: 679, `preserved_in_git_history`: 150 |
| `univers-gaz-film3` | 555 | 0 | `disposed_git_worktree_pointer`: 1, `present_in_working_tree`: 434, `preserved_in_git_history`: 120 |
| `univers-gravite` | 111 | 0 | `present_in_working_tree`: 102, `preserved_in_git_history`: 9 |
| `univers-hors-galaxies` | 555 | 0 | `disposed_git_worktree_pointer`: 1, `present_in_working_tree`: 443, `preserved_in_git_history`: 111 |
| `univers-interface` | 880 | 0 | `disposed_git_worktree_pointer`: 1, `explicit_disposition_regenerable_pyc`: 8, `present_in_working_tree`: 828, `preserved_in_git_history`: 43 |
| `univers-m77` | 710 | 0 | `disposed_git_worktree_pointer`: 1, `present_in_working_tree`: 562, `preserved_in_git_history`: 147 |
| `univers-mist-dl` | 2 | 0 | `explicit_disposition_deduplicated`: 1, `present_in_working_tree`: 1 |
| `univers-natif` | 1030 | 0 | `consolidated_git_object_store`: 431, `explicit_disposition_regenerable_pyc`: 7, `explicit_disposition_temp_duplicate`: 1, `present_in_working_tree`: 471, `preserved_in_git_history`: 120 |
| `univers-nuages` | 836 | 0 | `disposed_git_worktree_pointer`: 1, `present_in_working_tree`: 686, `preserved_in_git_history`: 149 |
| `univers-ondes` | 408 | 0 | `disposed_git_worktree_pointer`: 1, `explicit_disposition_regenerable_pyc`: 3, `present_in_working_tree`: 315, `preserved_in_git_history`: 89 |
| `univers-ondes-donnees` | 991 | 0 | `present_in_working_tree`: 991 |
| `univers-perf` | 872 | 0 | `disposed_git_worktree_pointer`: 1, `present_in_working_tree`: 824, `preserved_in_git_history`: 47 |
| `univers-precision` | 560 | 0 | `disposed_git_worktree_pointer`: 1, `explicit_disposition_regenerable_pyc`: 7, `present_in_working_tree`: 440, `preserved_in_git_history`: 112 |
| `univers-revue` | 811 | 0 | `disposed_git_worktree_pointer`: 1, `present_in_working_tree`: 584, `preserved_in_git_history`: 226 |
| `univers-revue-captures` | 7 | 0 | `present_in_working_tree`: 7 |
| `univers-sources` | 508 | 0 | `consolidated_git_object_store`: 329, `explicit_disposition_regenerable_build`: 1, `explicit_disposition_regenerable_pyc`: 3, `present_in_working_tree`: 145, `preserved_in_git_history`: 30 |
| `univers-spirales` | 553 | 0 | `disposed_git_worktree_pointer`: 1, `present_in_working_tree`: 441, `preserved_in_git_history`: 111 |
| `univers-structures` | 581 | 0 | `disposed_git_worktree_pointer`: 1, `present_in_working_tree`: 460, `preserved_in_git_history`: 120 |
| `univers-temps` | 567 | 0 | `disposed_git_worktree_pointer`: 1, `present_in_working_tree`: 450, `preserved_in_git_history`: 116 |
| `univers-vue` | 628 | 0 | `disposed_git_worktree_pointer`: 1, `explicit_disposition_regenerable_pyc`: 1, `present_in_working_tree`: 491, `preserved_in_git_history`: 135 |
