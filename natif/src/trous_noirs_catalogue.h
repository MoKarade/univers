// Appli PC « Univers » : trous noirs stellaires à masse et distance mesurées (catalogue pur, sans dépendance circulaire
// avec simulation.h ni trous_noirs.h). Les trous noirs supermassifs (Sagittarius A*, M87*, etc.) sont déjà chargés sur
// leur galaxie depuis trous_noirs.tsv (trous_noirs.h). Rien d'autre ici que les valeurs publiées et leur source.
#pragma once
#include "commun.h"

namespace univers {

constexpr double kPcLy = 3.2615637769;

// Trous noirs stellaires à masse et distance mesurées. Coordonnées ICRS J2000 (SIMBAD / Gaia DR3 / VLBA).
struct StellarHole {
    const char* name;
    double raDeg, decDeg, distPc, distErrUpPc, distErrDownPc, massSun, massErrSun;
    const char* method;
    const char* source;
    const char* searchAliases;
};

inline constexpr StellarHole kStellarHoles[] = {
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
    {"Cygnus X-1", 299.59031, 35.20161, 2220.0, 180.0, 170.0, 21.2, 2.2,
     "parallaxe radio VLBA et modélisation du système binaire",
     "Miller-Jones et al. 2021 (Science 371, 1046) : 21,2 ± 2,2 M☉, 2 220 (+180/−170) pc ; HDE 226868",
     "trou noir ; HDE 226868 ; V1357 Cyg ; Cyg X-1"},
};

// Repère de l'appli : écliptique J2000, années-lumière, origine au Soleil (obliquité 84 381,448″, comme ephemeride.h).
inline Vec3 icrsToEcl(double raDeg, double decDeg, double distLy) {
    const double a = raDeg * kPi / 180.0, d = decDeg * kPi / 180.0, e = 84381.448 / 3600.0 * kPi / 180.0;
    const double x = std::cos(d) * std::cos(a), y = std::cos(d) * std::sin(a), z = std::sin(d);
    return {distLy * x, distLy * (std::cos(e) * y + std::sin(e) * z), distLy * (-std::sin(e) * y + std::cos(e) * z)};
}

}  // namespace univers
