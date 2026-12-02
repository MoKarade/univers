// Appli PC « Univers » : trous noirs stellaires à masse et distance mesurées (catalogue pur, sans dépendance circulaire
// avec simulation.h ni trous_noirs.h). Les trous noirs supermassifs (Sagittarius A*, M87*, etc.) sont déjà chargés sur
// leur galaxie depuis trous_noirs.tsv (trous_noirs.h).
//
// Sources publiées :
//   - Trous noirs dormants astrométriques Gaia DR3 : Gaia BH1, BH2 (El-Badry et al. 2023), Gaia BH3 (Panuzzo et al. 2024).
//   - Binaires X dynamiquement confirmées : catalogue BlackCAT (Corral-Santana et al. 2016, A&A 587, A61) et mesures
//     individuelles de référence (Miller-Jones et al. 2009, 2021 ; Cantrell et al. 2010 ; Khargharia et al. 2010, 2013 ;
//     Reid et al. 2014 ; Orosz et al. 1998, 2007, 2009, 2011, 2014 ; Greene et al. 2001 ; Heida et al. 2017 ;
//     MacDonald et al. 2014 ; Wu et al. 2016).
//   - Chargement dynamique optionnel : loadGaiaDr4BlackHoles() lit donnees/pc/gaia_dr4_bh.tsv s'il est présent
//     (écrit par pipeline/natif/gaia_dr4_cdn.py --trous-noirs quand l'archive ESA Gaia DR4 est publiée).
// Rien d'autre ici que les valeurs publiées et leur source.
#pragma once
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "commun.h"

namespace univers {

constexpr double kPcLy = 3.2615637769;

// Trous noirs stellaires à masse et distance mesurées. Coordonnées ICRS J2000 (SIMBAD / Gaia DR3 / VLBA / BlackCAT).
struct StellarHole {
    const char* name;
    double raDeg, decDeg, distPc, distErrUpPc, distErrDownPc, massSun, massErrSun;
    const char* method;
    const char* source;
    const char* searchAliases;
};

inline constexpr StellarHole kStellarHoles[] = {
    // --- Trous noirs dormants astrométriques (Gaia DR3) ---
    {"Gaia BH1", 262.17125, -0.58097, 478.0, 5.0, 5.0, 9.62, 0.18,
     "orbite astrométrique (Gaia DR3)",
     "El-Badry et al. 2023 (MNRAS 518, 1057) : 9,62 ± 0,18 M☉, 478 ± 5 pc ; Gaia DR3 4373465352415301632",
     "trou noir ; Gaia DR3 4373465352415301632"},
    {"Gaia BH2", 207.56978, -59.23898, 1160.0, 20.0, 20.0, 8.94, 0.34,
     "orbite astrométrique (Gaia DR3)",
     "El-Badry et al. 2023 (MNRAS 521, 4323) : 8,94 ± 0,34 M☉, 1 160 ± 20 pc ; Gaia DR3 5870569352746779008",
     "trou noir ; Gaia DR3 5870569352746779008"},
    {"Gaia BH3", 294.82797, 14.93167, 590.6, 5.8, 5.8, 32.70, 0.82,
     "orbite astrométrique (Gaia DR3)",
     "Gaia Collaboration, Panuzzo et al. 2024 (A&A 686, L2) : 32,70 ± 0,82 M☉, 590,6 ± 5,8 pc ; Gaia DR3 4318465066420528000",
     "trou noir ; Gaia DR3 4318465066420528000"},

    // --- Binaires X galactiques dynamiquement confirmées (BlackCAT, Corral-Santana et al. 2016, A&A 587, A61) ---
    {"Cygnus X-1", 299.59031, 35.20161, 2220.0, 180.0, 170.0, 21.2, 2.2,
     "parallaxe radio VLBA et modélisation du système binaire",
     "Miller-Jones et al. 2021 (Science 371, 1046) : 21,2 ± 2,2 M☉, 2 220 (+180/−170) pc ; HDE 226868",
     "trou noir ; HDE 226868 ; V1357 Cyg ; Cyg X-1"},
    {"A0620-00", 95.68542, -0.34576, 1060.0, 120.0, 120.0, 6.61, 0.25,
     "dynamique orbitale optique/IR (binaire X de faible masse)",
     "Cantrell et al. 2010 (ApJ 710, 1127) ; BlackCAT (Corral-Santana et al. 2016, A&A 587, A61) : 6,61 ± 0,25 M☉, 1 060 ± 120 pc",
     "trou noir ; V616 Mon ; 1A 0620-00 ; Nova Mon 1975"},
    {"XTE J1118+480", 169.54496, 48.03678, 1720.0, 100.0, 100.0, 7.55, 0.65,
     "dynamique orbitale IR (binaire X du halo galactique)",
     "Khargharia et al. 2013 (AJ 145, 21) ; BlackCAT (Corral-Santana et al. 2016) : 6,9–8,2 M☉, 1 720 ± 100 pc",
     "trou noir ; KV UMa"},
    {"V404 Cygni", 306.01592, 33.86719, 2390.0, 140.0, 140.0, 9.0, 0.6,
     "parallaxe radio VLBA et spectroscopie IR orbitale",
     "Miller-Jones et al. 2009 (ApJ 706, L230) : 2 390 ± 140 pc ; Khargharia et al. 2010 (ApJ 716, 1105) : 9,0 ± 0,6 M☉ ; BlackCAT",
     "trou noir ; V404 Cyg ; GS 2023+338"},
    {"GS 2000+251", 300.70617, 25.23649, 2700.0, 700.0, 700.0, 6.55, 1.0,
     "dynamique orbitale optique/IR (binaire X transitoire)",
     "Ioannou et al. 2004 (A&A 419, 1085) ; BlackCAT (Corral-Santana et al. 2016) : 6,55 ± 1,0 M☉, 2 700 ± 700 pc",
     "trou noir ; QZ Vul ; Nova Vul 1988"},
    {"GRO J1655-40", 253.50058, -39.84578, 3200.0, 200.0, 200.0, 6.3, 0.5,
     "dynamique orbitale optique et cinématique radio (microquasar)",
     "Greene, Bailyn et Orosz 2001 (ApJ 554, 1290) : 6,3 ± 0,5 M☉ (Beer & Podsiadlowski 2002 : 5,4 ± 0,3) ; Hjellming & Rupen 1995 : 3 200 ± 200 pc ; BlackCAT",
     "trou noir ; V1033 Sco ; Nova Sco 1994"},
    {"XTE J1550-564", 237.74458, -56.47644, 4380.0, 580.0, 410.0, 9.10, 0.61,
     "dynamique orbitale optique/IR (microquasar)",
     "Orosz et al. 2011 (ApJ 730, 75) ; BlackCAT (Corral-Santana et al. 2016) : 9,10 ± 0,61 M☉, 4 380 (+580/−410) pc",
     "trou noir ; V381 Nor"},
    {"GRS 1124-684", 171.61104, -68.67579, 4950.0, 650.0, 650.0, 11.0, 2.1,
     "dynamique orbitale optique (binaire X transitoire)",
     "Wu et al. 2016 (ApJ 825, 46) ; BlackCAT (Corral-Santana et al. 2016) : 11,0 (+2,1/−1,4) M☉, 4 950 ± 650 pc",
     "trou noir ; GU Mus ; Nova Mus 1991"},
    {"V4641 Sgr", 274.83992, -25.40697, 6200.0, 700.0, 700.0, 6.4, 0.6,
     "dynamique orbitale optique (microquasar à jets superluminiques apparents)",
     "MacDonald et al. 2014 (ApJ 784, 2) ; BlackCAT (Corral-Santana et al. 2016) : 6,4 ± 0,6 M☉, 6 200 ± 700 pc",
     "trou noir ; SAX J1819.3-2525 ; XTE J1819-254"},
    {"4U 1543-475", 236.78467, -47.66967, 7500.0, 500.0, 500.0, 9.4, 1.0,
     "dynamique orbitale optique (binaire X transitoire)",
     "Orosz et al. 1998 (ApJ 499, 375) ; Park et al. 2004 (ApJ 610, 378) ; BlackCAT (Corral-Santana et al. 2016) : 9,4 ± 1,0 M☉, 7 500 ± 500 pc",
     "trou noir ; IL Lup ; 4U 1543-47"},
    {"GX 339-4", 255.70583, -48.78983, 8000.0, 2000.0, 2000.0, 5.9, 3.6,
     "spectroscopie IR de la compagne (fonction de masse dynamique)",
     "Heida et al. 2017 (ApJ 846, 132) : 2,3 à 9,5 M☉ ; Zdziarski et al. 2004 (≥ 6 kpc, ~8 kpc) ; BlackCAT (Corral-Santana et al. 2016)",
     "trou noir ; 1H 1659-487 ; V821 Ara"},
    {"GRS 1915+105", 288.79813, 10.94578, 8600.0, 2000.0, 1600.0, 12.4, 2.0,
     "parallaxe radio VLBA et spectroscopie IR (microquasar)",
     "Reid et al. 2014 (ApJ 796, 2) ; BlackCAT (Corral-Santana et al. 2016) : 12,4 (+2,0/−1,8) M☉, 8 600 (+2 000/−1 600) pc",
     "trou noir ; V1487 Aql"},
    {"H 1705-250", 257.06467, -25.09171, 8600.0, 2100.0, 2100.0, 6.4, 1.5,
     "dynamique orbitale optique (binaire X transitoire)",
     "Remillard et al. 1996 (ApJ 459, 226) ; BlackCAT (Corral-Santana et al. 2016) : 6,4 ± 1,5 M☉, 8 600 ± 2 100 pc",
     "trou noir ; V2107 Oph ; Nova Oph 1977"},

    // --- Binaires X extragalactiques proches dynamiquement confirmées (Grand Nuage de Magellan & M33) ---
    {"LMC X-1", 84.91179, -69.74319, 48100.0, 2220.0, 2220.0, 10.91, 1.41,
     "dynamique orbitale optique (binaire X massive dans le Grand Nuage de Magellan)",
     "Orosz et al. 2009 (ApJ 697, 573) : 10,91 ± 1,41 M☉, 48,1 ± 2,2 kpc (Grand Nuage de Magellan)",
     "trou noir ; LMC X-1 ; Grand Nuage de Magellan"},
    {"LMC X-3", 84.73542, -64.08417, 48100.0, 2220.0, 2220.0, 6.98, 0.56,
     "dynamique orbitale optique (binaire X massive dans le Grand Nuage de Magellan)",
     "Orosz et al. 2014 (ApJ 794, 154) : 6,98 ± 0,56 M☉, 48,1 ± 2,2 kpc (Grand Nuage de Magellan)",
     "trou noir ; LMC X-3 ; Grand Nuage de Magellan"},
    {"M33 X-7", 23.39221, 30.53647, 840000.0, 20000.0, 20000.0, 15.65, 1.45,
     "binaire X massive à éclipses dans la galaxie du Triangle (M33)",
     "Orosz et al. 2007 (Nature 449, 872) : 15,65 ± 1,45 M☉, 840 ± 20 kpc (M33)",
     "trou noir ; M33 X-7 ; Triangle"},
};
constexpr int kStellarHoleCount = static_cast<int>(sizeof(kStellarHoles) / sizeof(kStellarHoles[0]));

// Entrée chargée dynamiquement depuis un fichier TSV externe (ex. donnees/pc/gaia_dr4_bh.tsv).
struct DynamicStellarHole {
    std::string name;
    double raDeg = 0, decDeg = 0, distPc = 0, distErrUpPc = 0, distErrDownPc = 0, massSun = 0, massErrSun = 0;
    std::string method, source, searchAliases;

    StellarHole view() const {
        return {name.c_str(), raDeg, decDeg, distPc, distErrUpPc, distErrDownPc, massSun, massErrSun,
                method.c_str(), source.c_str(), searchAliases.c_str()};
    }
};

// Charge des trous noirs stellaires additionnels depuis `gaia_dr4_bh.tsv` s'il est présent dans donnees/pc/.
// Format TSV (11 colonnes, produit par pipeline/natif/gaia_dr4_cdn.py --trous-noirs) :
//   name, ra_deg, dec_deg, dist_pc, dist_err_up_pc, dist_err_down_pc, mass_sun, mass_err_sun, method, source, search_aliases
// Si skipBuiltIn vaut vrai, les noms déjà présents dans kStellarHoles (ex. Gaia BH1–BH3) sont écartés pour éviter tout
// doublon lors d'un ajout après kStellarHoles. Rend un vecteur vide si le fichier manque (jamais de données inventées).
inline std::vector<DynamicStellarHole> loadGaiaDr4BlackHoles(const std::string& path, bool skipBuiltIn = false) {
    std::vector<DynamicStellarHole> out;
    std::ifstream f(path);
    if (!f) return out;
    std::string line;
    bool headerSkipped = false;
    while (std::getline(f, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty() || line[0] == '#') continue;
        std::vector<std::string> c;
        std::stringstream ss(line);
        for (std::string tok; std::getline(ss, tok, '\t');) c.push_back(tok);
        if (!headerSkipped && !c.empty() && (c[0] == "name" || c[0] == "nom")) {
            headerSkipped = true;
            continue;
        }
        headerSkipped = true;
        if (c.size() < 10) continue;
        char *e1 = nullptr, *e2 = nullptr, *e3 = nullptr, *e4 = nullptr;
        DynamicStellarHole h;
        h.name = c[0];
        h.raDeg = std::strtod(c[1].c_str(), &e1);
        h.decDeg = std::strtod(c[2].c_str(), &e2);
        h.distPc = std::strtod(c[3].c_str(), &e3);
        h.distErrUpPc = std::atof(c[4].c_str());
        h.distErrDownPc = std::atof(c[5].c_str());
        h.massSun = std::strtod(c[6].c_str(), &e4);
        h.massErrSun = std::atof(c[7].c_str());
        h.method = c[8];
        h.source = c[9];
        h.searchAliases = c.size() >= 11 ? c[10] : "trou noir ; Gaia DR4";
        if (h.name.empty() || e1 == c[1].c_str() || e2 == c[2].c_str() || e3 == c[3].c_str() || e4 == c[6].c_str()) continue;
        if (!(h.distPc > 0.0) || !(h.massSun > 0.0)) continue;
        if (skipBuiltIn) {
            bool dup = false;
            for (const StellarHole& b : kStellarHoles)
                if (h.name == b.name) { dup = true; break; }
            if (dup) continue;
        }
        out.push_back(std::move(h));
    }
    return out;
}

// Charge et conserve en mémoire stable (durée de vie du processus) les trous noirs Gaia DR4 afin que les vues
// `StellarHole` (pointeurs const char* de Body::method et Body::source) restent valides indéfiniment.
inline const std::vector<DynamicStellarHole>& cachedGaiaDr4BlackHoles(const std::string& path, bool skipBuiltIn = true) {
    static std::string loadedPath;
    static bool loadedSkip = true;
    static std::vector<DynamicStellarHole> cache;
    if (loadedPath != path || loadedSkip != skipBuiltIn) {
        loadedPath = path;
        loadedSkip = skipBuiltIn;
        cache = loadGaiaDr4BlackHoles(path, skipBuiltIn);
    }
    return cache;
}

// Repère de l'appli : écliptique J2000, années-lumière, origine au Soleil (obliquité 84 381,448″, comme ephemeride.h).
inline Vec3 icrsToEcl(double raDeg, double decDeg, double distLy) {
    const double a = raDeg * kPi / 180.0, d = decDeg * kPi / 180.0, e = 84381.448 / 3600.0 * kPi / 180.0;
    const double x = std::cos(d) * std::cos(a), y = std::cos(d) * std::sin(a), z = std::sin(d);
    return {distLy * x, distLy * (std::cos(e) * y + std::sin(e) * z), distLy * (-std::sin(e) * y + std::cos(e) * z)};
}

}  // namespace univers
