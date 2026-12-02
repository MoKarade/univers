# Arbitrage hydrodynamique : `GazThermique` (SPH) vs `GIZMO` (MFM + COOLING + GALSF)

Validation croisée reproductible du moteur de gaz galactique d'Univers (`pipeline/fusion/gaz_cpu.py` — schéma SPH conservatif de Monaghan — couplé à `pipeline/fusion/gaz_physique.py` — refroidissement exact de Townsend 2009, formation stellaire stochastique, équation d'état effective de Schaye & Dalla Vecchia 2008 et rétroaction supernovae de Dalla Vecchia & Schaye 2012) face à l'arbitre public **GIZMO** (Hopkins 2015, méthode *Meshless Finite-Mass* MFM + `COOLING` + `GALSF`) sur des **conditions initiales strictement identiques**.

---

## 1. Protocole reproductible

- **Génération des CI et exécution GIZMO (WSL2 CPU)** : [`pipeline/arbitres/wsl/gizmo_vs_gaz_thermique.sh`](../pipeline/arbitres/wsl/gizmo_vs_gaz_thermique.sh)
- **Comparaison CPU `GazThermique` + rapport JSON** : [`pipeline/arbitres/comparer_gizmo_gaz.py`](../pipeline/arbitres/comparer_gizmo_gaz.py)
- **Données brutes mesurées** : `C:\tmp\natif\arbitrage-gaz\comparaison_gizmo_gaz.json` (hors dépôt Git)

### Conditions initiales (identiques au bit près, `float32`) `[Certain]`

| Paramètre | Valeur | Remarque |
| :--- | :---: | :--- |
| Disque de gaz exponentiel | $N_{\rm gaz} = 2\,048$, $M_{\rm gaz} = 10^{10}\,M_\odot$ | $R_d = 3{,}0\text{ kpc}$, $h_z = 0{,}25\text{ kpc}$, $m_{\rm gaz} = 4{,}883\times 10^6\,M_\odot$ |
| Température initiale du gaz | $T_0 = 2\times 10^5\text{ K}$ | Gaz chaud qui doit d'abord se refroidir jusqu'au plancher $10^4\text{ K}$ |
| Halo de matière noire (Hernquist) | $N_{\rm halo} = 2\,048$, $M_h = 2\times 10^{11}\,M_\odot$ | $a = 15{,}0\text{ kpc}$, vitesses tirées par la fonction de distribution isotrope exacte d'Eddington |
| Adoucissement gravitationnel | $\varepsilon_{\rm gaz} = 0{,}05\text{ kpc}$, $\varepsilon_{\rm halo} = 0{,}20\text{ kpc}$ | Fixe en `GazThermique` ; adaptatif (`ADAPTIVE_GRAVSOFT_FORGAS`) pour le gaz dans GIZMO |
| Paramètres de formation stellaire | $n_{H,\min} = 0{,}1\text{ cm}^{-3}$, $\epsilon_{\rm ff} = 0{,}01$, $T_{\rm floor} = 10^4\text{ K}$ | Alignés entre `CritPhysDensity 0.1`, `SfEffPerFreeFall 0.01`, `MinGasTemp 10000` (GIZMO) et `SEUIL_NH = 0.1`, `EFFICACITE = 0.01`, `T_PLANCHER = 1e4` (`GazThermique`) |
| Durée intégrée | $50{,}0\text{ Ma}$ (`TimeMax = 0.051135` en unités GIZMO) | + contrôle adiabatique pur Monaghan sur $20{,}0\text{ Ma}$ ($\Delta t = 1{,}0\text{ Ma}$) |

> **Configuration exacte du binaire GIZMO testé (`~/arbitres/gizmo/GIZMO`) `[Certain]`** : compilé avec `HYDRO_MESHLESS_FINITE_MASS`, `ADAPTIVE_GRAVSOFT_FORGAS`, `COOLING` (`TREECOOL` primordial H/He), `GALSF`, `OUTPUT_IN_DOUBLEPRECISION` (et **sans** `INPUT_IN_DOUBLEPRECISION`, d'où l'export des CI en `float32` identique des deux côtés), et **sans** module de rétroaction stellaire (`GALSF_FB_*` inactif). Exécuté sous WSL2 Ubuntu 24.04 (`mpirun -np 4`) en **3,0 s** (380 *Sync-Points*, 6 instantanés `000..005`).

---

## 2. Résultats quantitatifs mesurés à $t = 50{,}0\text{ Ma}$ `[Certain]`

### 2.1 Masse de gaz convertie en étoiles et thermodynamique globale

| Modèle | Temps CPU | $M_\star(50\text{ Ma})$ ($M_\odot$) | Part du gaz convertie | $N_\star$ | SFR moyen ($M_\odot/\text{an}$) | $T_{\rm med}$ (K) | $T_{q25}$–$T_{q75}$ (K) | Gaz $> 10^5\text{ K}$ | $\Delta E / E_0$ |
| :--- | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :---: |
| **GIZMO** (MFM + COOLING + GALSF, sans SN ni EOS) | 3,0 s (4 MPI) | $3{,}174 \times 10^8$ | **3,17 %** | 65 | **6,35** | 9 986 | 9 986 – 9 986 | 0,00 % | $-1{,}97\,\%$ |
| **`GazThermique` sans SN** (SPH Monaghan + Townsend + EOS) | 93,3 s (1 CPU) | $2{,}246 \times 10^8$ | **2,25 %** | 46 | **4,49** | 10 784 | 10 000 – 24 534 | 0,00 % | $-1{,}85\,\%$ |
| **`GazThermique` avec SN** (idem + Dalla Vecchia & Schaye) | 110,3 s (1 CPU) | $1{,}611 \times 10^8$ | **1,61 %** | 33 | **3,22** | 10 779 | 10 000 – 21 936 | **0,30 %** | $-0{,}74\,\%$ |
| **Contrôle adiabatique** (`GazThermique` Monaghan, 20 Ma) | 18,8 s (1 CPU) | 0 | 0,00 % | 0 | 0,00 | 113 070 | 90 987 – 144 626 | 65,67 % | **$-1{,}04 \times 10^{-4}$** |

### 2.2 Évolution temporelle de la masse stellaire formée $M_\star(t)$ `[Certain]`

| Temps (Ma) | GIZMO ($N_\star$ / $M_\star$ en $10^7\,M_\odot$) | `GazThermique` sans SN ($N_\star$ / $M_\star$) | `GazThermique` avec SN ($N_\star$ / $M_\star$) | Ratio sans SN / GIZMO |
| :---: | :---: | :---: | :---: | :---: |
| 10,0 | 3 / 1,465 | 3 / 1,465 | 4 / 1,953 | **1,000** |
| 20,0 | 7 / 3,418 | 7 / 3,418 | 7 / 3,418 | **1,000** |
| 30,0 | 25 / 12,207 | 14 / 6,836 | 14 / 6,836 | 0,560 |
| 40,0 | 41 / 20,020 | 26 / 12,695 | 23 / 11,230 | 0,634 |
| **50,0** | **65 / 31,738** | **46 / 22,461** | **33 / 16,113** | **0,708** |

### 2.3 Profils radiaux à $t = 50{,}0\text{ Ma}$ (GIZMO vs `GazThermique` sans SN / avec SN) `[Certain]`

| Anneau $R$ (kpc) | $\Sigma$ GIZMO ($10^7\,M_\odot/\text{kpc}^2$) | $\Sigma$ GT sans SN (ratio) | $n_{H,\rm med}$ GIZMO ($\text{cm}^{-3}$) | $n_{H,\rm med}$ GT sans SN (ratio) | $n_{H,\rm med}$ GT avec SN | $T_{\rm med}$ GIZMO (K) | $T_{\rm med}$ GT sans SN (K) | $v_\phi$ GIZMO / GT sans SN (km/s) | $h_z$ GIZMO / GT sans SN (kpc) |
| :---: | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :---: |
| `[0, 2]` | 19,86 | 20,52 (**1,033**) | 51,53 | 36,31 (0,705) | 24,32 | 9 986 | 28 062 | 117,0 / 112,6 | 0,232 / 0,234 |
| `[2, 4]` | 7,05 | 6,97 (**0,989**) | 9,50 | 8,16 (0,858) | 10,14 | 9 986 | 17 059 | 172,4 / 171,4 | 0,408 / 0,384 |
| `[4, 6]` | 2,60 | 2,67 (**1,024**) | 0,64 | 0,73 (1,148) | 0,83 | 9 986 | 10 000 | 156,5 / 155,8 | 0,327 / 0,267 |
| `[6, 9]` | 1,16 | 1,17 (**1,012**) | 0,19 | 0,24 (1,262) | 0,23 | 9 986 | 10 000 | 148,4 / 148,3 | 0,434 / 0,211 |
| `[9, 14]` | 0,33 | 0,32 (**0,992**) | 0,040 | 0,054 (1,370) | 0,055 | 9 986 | 10 000 | 141,5 / 140,8 | 0,724 / 0,241 |

### 2.4 Conservation de l'énergie et bilan énergétique `[Certain]`

- **Contrôle adiabatique pur (`GazThermique` Monaghan, 20 Ma, sans refroidissement ni SF)** :
  - $E_0 = -2{,}6978 \times 10^{15}$, $E_{\rm fin} = -2{,}6981 \times 10^{15}$ (unités $M_\odot\cdot(\text{km/s})^2$), soit **$\Delta E / E_0 = -1{,}038 \times 10^{-4}$ (0,010 %)**. Le schéma hydrodynamique de Monaghan + intégrateur saute-mouton conserve l'énergie mécanique et thermique à mieux que $0{,}011\,\%$.
- **Régime dissipatif (refroidissement + formation stellaire, 50 Ma)** :
  - GIZMO : l'énergie mécanique+thermique totale varie de $\Delta E / E_0 = -1{,}97\,\%$ (principalement perte d'énergie thermique par rayonnement : $E_{\rm gaz}$ passe de $4{,}21 \times 10^{13}$ à $9{,}88 \times 10^{11}$).
  - `GazThermique` sans SN : $\Delta E / E_0 = -1{,}85\,\%$ (accord à 6 % sur la dissipation nette avec GIZMO) ; énergie rayonnée cumulée $2{,}346 \times 10^{58}\text{ erg}$, compensation plancher/EOS $2{,}246 \times 10^{58}\text{ erg}$.
  - `GazThermique` avec SN : 26 événements de chauffage stochastique ($\Delta T = 10^{7{,}5}\text{ K}$), bilan comptable exact à la précision machine : $E_{\rm SN,\ liberee} = 9{,}5376 \times 10^{56}\text{ erg}$, $E_{\rm SN,\ deposee} = 1{,}6499 \times 10^{57}\text{ erg}$, $E_{\rm SN,\ reserve} = -6{,}9613 \times 10^{56}\text{ erg}$ ($E_{\rm deposee} + E_{\rm reserve} = E_{\rm liberee}$ exact ; la réserve négative correspond aux paquets discrets $\Delta T = 10^{7{,}5}\text{ K}$ tirés en avance sur la libération continue des étoiles jeunes).

---

## 3. Analyse physique des écarts mesurés

Les écarts entre GIZMO et `GazThermique` sont **entièrement expliqués par des différences physiques connues et documentées** entre les deux modèles — il n'y a aucune anomalie numérique cachée :

1. **Accord remarquable sur la dynamique globale du disque `[Certain]`** :
   - La densité surfacique $\Sigma(R)$ coïncide à **$\pm 3{,}3\,\%$** sur les 5 anneaux de $0$ à $14\text{ kpc}$ (ratios `0,989` à `1,033`).
   - La courbe de rotation $v_\phi(R)$ coïncide à **$< 1\,\%$** au-delà de $2\text{ kpc}$ et à **3,8 %** au centre.
   - Entre $0$ et $20\text{ Ma}$, la masse stellaire formée est identique à la particule près ($3$ étoiles à $10\text{ Ma}$, $7$ étoiles à $20\text{ Ma}$).

2. **Écart de $-29{,}2\,\%$ sur $M_\star(50\text{ Ma})$ sans SN (ratio `0,708`) et températures centrales (`28 062 K` vs `9 986 K`) `[Certain]`** :
   - **Cause principale : l'équation d'état effective de Schaye & Dalla Vecchia (2008)** ($P/\rho = c_{\rm seuil}^2\,(n_H / 0{,}1)^{1/3}$ avec $c_{\rm seuil}^2 = 54{,}2\text{ (km/s)}^2$ comme dans `gaz_galaxie.py`, soit $T_{\rm eff} \simeq 3\,933\,(n_H / 0{,}1)^{1/3}\text{ K}$ dès que cela dépasse le plancher $10^4\text{ K}$, c'est-à-dire $n_H > 1{,}64\text{ cm}^{-3}$), active dans `GazThermique` et absente de la configuration GIZMO sans rétroaction.
   - Vérification directe exacte : dans `[0, 2] kpc`, `GazThermique` sans SN mesure $n_{H,\rm med} = 36{,}31\text{ cm}^{-3}$, d'où $T_{\rm eff} = 3\,933\,(36{,}31 / 0{,}1)^{1/3} = 28\,060\text{ K}$ (mesuré : **`28 062 K`**) ; dans `[2, 4] kpc`, $n_{H,\rm med} = 8{,}16\text{ cm}^{-3}$ donne $T_{\rm eff} = 17\,057\text{ K}$ (mesuré : **`17 059 K`**). Cette pression effective soutient le gaz central, réduit $n_{H,\rm med}$ de $51{,}53$ à $36{,}31\text{ cm}^{-3}$ ($-29{,}5\,\%$), et freine la formation stellaire en conséquence.
   - Dans les anneaux externes ($R > 4\text{ kpc}$), où $n_H < 1{,}64\text{ cm}^{-3}$, les deux codes convergent sur le plancher à $10^4\text{ K}$ (`9 986 K` vs `10 000 K`, ratio `1,001`).

3. **Écart supplémentaire de $-28{,}3\,\%$ avec rétroaction SN (`ratio = 0,508` vs GIZMO) `[Certain]`** :
   - Le binaire GIZMO utilisé est compilé sans module de rétroaction stellaire (`COOLING` + `GALSF` seuls), ce qui entraîne un effondrement non régulé du disque central après $20\text{ Ma}$ (SFR grimpant à $> 10\,M_\odot/\text{an}$ dans `gizmo_sfr.txt`).
   - L'activation de la rétroaction thermique stochastique de Dalla Vecchia & Schaye (2012) dans `GazThermique` chauffe localement $0{,}30\,\%$ du gaz au-dessus de $10^5\text{ K}$, abaisse la densité centrale de $36{,}3$ à $24{,}3\text{ cm}^{-3}$, et autorégule le SFR moyen à $3{,}22\,M_\odot/\text{an}$ (un ordre de grandeur réaliste pour un disque de $M_{\rm gaz} = 10^{10}\,M_\odot$).

4. **Épaisseur verticale $h_z$ dans le disque externe ($R > 6\text{ kpc}$ : `0,43–0,72 kpc` dans GIZMO vs `0,21–0,24 kpc` dans `GazThermique`) `[Probable]`** :
   - GIZMO est compilé avec `ADAPTIVE_GRAVSOFT_FORGAS`, qui fixe l'adoucissement gravitationnel du gaz à la taille du noyau MFM $h_i$ (plus grand dans les régions externes peu denses, $\sim 0{,}5\text{–}1\text{ kpc}$), aplatissant le puits vertical dans le disque externe.
   - `GazThermique` utilise un adoucissement fixe $\varepsilon_{\rm gaz} = 0{,}05\text{ kpc}$, produisant un puits vertical plus profond dans le disque externe — d'où une épaisseur $h_z$ plus fine et une densité volumique médiane $n_H$ supérieure de $+26\,\%$ à $+37\,\%$ pour une densité surfacique $\Sigma(R)$ pourtant identique à $1\,\%$ près.
   - Un second facteur mineur est la différence de table de refroidissement : `TREECOOL` (H/He primordial) dans GIZMO contre la table CIE à métallicité solaire (Cholla/Cloudy, Townsend 2009) dans `GazThermique`, qui refroidit plus vite le gaz externe de $2\times 10^5\text{ K}$ vers $10^4\text{ K}$ dans les premiers millions d'années.

5. **Différence de schéma hydrodynamique (MFM vs SPH Monaghan) et de résolution temporelle `[Probable]`** :
   - GIZMO emploie un solveur de Riemann sans maillage (*Meshless Finite-Mass*, pas de temps individuels adaptatifs) tandis que `GazThermique` CPU utilise SPH Monaghan à pas global ($\Delta t = 1{,}0\text{ Ma}$). À $N_{\rm gaz} = 2\,048$, les écarts entre MFM et SPH sur la structure radiale globale restent inférieurs à quelques pourcents.

---

## 4. Verdict et limites

- **Validation `[Certain]`** : Sur conditions initiales identiques, `GazThermique` (SPH Monaghan + Townsend 2009 + SF) reproduit la dynamique du disque de GIZMO (`MFM + COOLING + GALSF`) à **$\pm 3{,}3\,\%$ sur $\Sigma(R)$**, **$< 4\,\%$ sur $v_\phi(R)$**, et conserve l'énergie adiabatique à **$0{,}010\,\%$** sur $20\text{ Ma}$. Les écarts sur $M_\star$ (`-29 %` sans SN, `-49 %` avec SN) et sur $T(R < 4\text{ kpc})$ proviennent directement de l'EOS effective de Schaye & Dalla Vecchia (2008) et de la rétroaction SN de Dalla Vecchia & Schaye (2012), volontairement présentes dans `GazThermique` et absentes du binaire GIZMO de référence.
- **Limites connues `[À vérifier]`** :
  - Comparaison réalisée à $N_{\rm gaz} = 2\,048$ (coût CPU $O(N^2)$ de la gravité directe dans `comparer_gizmo_gaz.py`) ; une comparaison à $N_{\rm gaz} \ge 32\,768$ avec gravité GPU (ou arbre Barnes-Hut) et rétroaction activée des deux côtés (`GALSF_FB_THERMAL` dans GIZMO) permettrait de tester la convergence fine des profils verticaux et de la fonction de distribution des températures chaudes ($T > 10^5\text{ K}$).
  - La comparaison porte sur un disque isolé ; un test ultérieur sur une collision galactique (Antennes / Voie lactée–Andromède) vérifiera le comportement en chocs forts (viscosité artificielle SPH vs solveur de Riemann MFM).
