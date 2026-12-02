// Appli PC « Univers » : déviation de la lumière par une masse (relativité générale, Schwarzschild et Kerr),
// calcul pur, sans carte graphique.
// Utilisé par lentille.h (image), trous_noirs.h (anneaux de photons) et essai_lentille.cpp (contrôle).
#pragma once
#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

namespace univers {

constexpr double kPiD = 3.14159265358979323846;
constexpr double kGmSunOverC2M = 1476.6250;            // G M☉ / c², mètres (IAU 2015 B3 : GM☉ nominal / c²)
constexpr double kLyM = 9.4607304725808e15;            // année-lumière julienne en mètres (IAU)
constexpr double kShadowCritSchw = 5.196152422706632;  // 3√3 : paramètre d'impact critique de Schwarzschild (en G M / c²)

// Rayon de Schwarzschild r_s = 2 G M / c² en années-lumière (constante nominale IAU 2015 B3).
inline double schwarzschildRadiusLy(double massSun) { return 2.0 * massSun * kGmSunOverC2M / kLyM; }

// Champ faible, source à l'infini, observateur à la distance D de la masse (G M / c² en mêmes unités) : angle de déviation
// vu par l'observateur pour une direction à l'angle chi de la masse (formule utilisée par Gaia : Klioner 2003).
inline double weakDeflection(double gmOverC2, double D, double chi) { return 2.0 * gmOverC2 / D * (1.0 + std::cos(chi)) / std::sin(chi); }

// Test de profondeur (lentille mince) : un objet situé devant la lentille (dObj <= dLens) n'est PAS dévié (facteur 0).
// Derrière la lentille, facteur géométrique D_LS / D_S = (dObj - dLens) / dObj ; distance inconnue (<= 0) : infini (1).
inline double lensDepthFactor(double dObj, double dLens) {
    if (!(dObj > 0.0) || !(dLens > 0.0)) return 1.0;
    if (dObj <= dLens) return 0.0;
    return (dObj - dLens) / dObj;
}

// Déviation d'un rayon remonté depuis une caméra à r0 (en G M / c²), qui part à l'angle chi de la direction du trou noir.
// Rend la déviation alpha (angle d'arrivée - angle de départ, voir lentille.frag) ou -1 si la lumière est capturée.
inline double traceRay(double r0, double chi) {
    if (r0 <= 2.0001) return -1;
    if (chi >= kPiD - 1e-9) return 0.0;
    const double s = std::sin(chi);
    if (s <= 0.0) return -1;
    const double b = r0 * s / std::sqrt(1.0 - 2.0 / r0);      // paramètre d'impact (observateur immobile)
    double u = 1.0 / r0;
    const double v2 = 1.0 / (b * b) - u * u * (1.0 - 2.0 * u);
    if (v2 < 0) return -1;
    double v = (chi < kPiD / 2 ? 1.0 : -1.0) * std::sqrt(std::max(v2, 0.0));      // du/dphi : vers le trou noir si chi < 90°
    double phi = 0;
    auto f = [](double uu) { return -uu + 3.0 * uu * uu; };
    for (int it = 0; it < 2000000; ++it) {
        const double h = 0.002;      // pas en angle (radians) : erreur du schéma bien sous un millième de pixel
        const double k1u = v, k1v = f(u);
        const double k2u = v + 0.5 * h * k1v, k2v = f(u + 0.5 * h * k1u);
        const double k3u = v + 0.5 * h * k2v, k3v = f(u + 0.5 * h * k2u);
        const double k4u = v + h * k3v, k4v = f(u + h * k3u);
        const double un = u + h / 6.0 * (k1u + 2 * k2u + 2 * k3u + k4u);
        const double vn = v + h / 6.0 * (k1v + 2 * k2v + 2 * k3v + k4v);
        if (un >= 0.5) return -1;      // horizon : capturée
        if (un <= 0) {      // partie à l'infini : angle d'arrivée par interpolation
            const double esc = phi + h * u / (u - un);
            return esc - (kPiD - chi);
        }
        u = un;
        v = vn;
        phi += h;
        if (phi > 12.0 * kPiD) return -1;      // tourne sans fin autour du trou noir : compté comme capturé
    }
    return -1;
}

// ---------------------------------------------------------------- Métrique de Kerr (Bardeen 1973 ; Bardeen-Press-Teukolsky 1972)
// Convention des coordonnées d'écran (Bardeen 1973, Les Houches) :
//   - axe de spin projeté selon +beta (haut) ;
//   - alpha < 0 (psi = pi) : côté prograde (en approche vers l'observateur, bord plat en « D », Doppler amplifié) ;
//   - alpha > 0 (psi = 0)  : côté rétrograde (en éloignement, bord bombé, Doppler atténué).
// Toutes les longueurs et paramètres d'impact sont en unités de r_g = G M / c².

struct KerrParams {
    double aStar = 0.0;           // spin sans dimension a* = c J / (G M²) dans [0, 0.998] ; 0 = Schwarzschild exact
    double incRad = 0.5 * kPiD;   // inclinaison de l'axe de spin par rapport à la ligne de visée (rad)
    double paRad = 0.0;           // angle de position projeté sur le ciel (rad)
    bool constrained = false;     // true uniquement si contraint par observation publiée (EHT / rayons X)
    const char* source = "Schwarzschild exact (spin non contraint)";
};

// Paramètres Kerr publiés (règle de vérité : a* = 0 exact dès que le spin n'est pas contraint).
inline KerrParams knownKerrParams(const char* name) {
    if (!name) return {};
    if (std::strcmp(name, "M87*") == 0 || std::strcmp(name, "M87 (NGC 4486)") == 0) {
        return {0.90, 17.0 * kPiD / 180.0, 288.0 * kPiD / 180.0, true,
                "modèle relativiste EHT 2019 (ApJL 875, L5) / EHT 2021 (ApJL 910, L13) : i ≈ 17°, spin prograde modéré/fort (MAD a* = 0,90)"};
    }
    if (std::strcmp(name, "Sagittarius A*") == 0 || std::strcmp(name, "Sgr A*") == 0) {
        return {0.50, 30.0 * kPiD / 180.0, 0.0, true,
                "modèle relativiste EHT 2022 (ApJL 930, L16) / EHT 2024 (ApJL 964, L26) : i < 50° (modèle MAD prograde i = 30°, a* = 0,50)"};
    }
    if (std::strcmp(name, "Cygnus X-1") == 0 || std::strcmp(name, "Cyg X-1") == 0) {
        return {0.99, 27.51 * kPiD / 180.0, 0.0, true,
                "modèle relativiste Miller-Jones et al. 2021 (Science 371, 1046) : spin extrême contraint (a* > 0,99), i = 27,5°"};
    }
    return {};
}

// Horizon externe de Kerr r_+ = 1 + √(1 - a*²) (en G M / c²).
inline double kerrHorizon(double aStar) {
    const double a = std::clamp(std::fabs(aStar), 0.0, 0.998);
    return 1.0 + std::sqrt(std::max(0.0, 1.0 - a * a));
}

// Orbite circulaire stable la plus interne (ISCO, Bardeen, Press & Teukolsky 1972, ApJ 178, 347) en G M / c².
inline double kerrIsco(double aStar, bool prograde = true) {
    const double a = std::clamp(std::fabs(aStar), 0.0, 0.998);
    if (a < 1e-12) return 6.0;
    const double z1 = 1.0 + std::cbrt(1.0 - a * a) * (std::cbrt(1.0 + a) + std::cbrt(1.0 - a));
    const double z2 = std::sqrt(3.0 * a * a + z1 * z1);
    const double term = std::sqrt(std::max(0.0, (3.0 - z1) * (3.0 + z1 + 2.0 * z2)));
    return prograde ? (3.0 + z2 - term) : (3.0 + z2 + term);
}

// Rayons des orbites équatoriales de photons (prograde rPro et rétrograde rRetro) en G M / c².
inline void kerrPhotonRadii(double aStar, double& rPro, double& rRetro) {
    const double a = std::clamp(std::fabs(aStar), 0.0, 0.998);
    rPro = 2.0 * (1.0 + std::cos((2.0 / 3.0) * std::acos(-a)));
    rRetro = 2.0 * (1.0 + std::cos((2.0 / 3.0) * std::acos(a)));
}

// Rayon de l'orbite polaire de photons (xi = 0, racine unique de r³ - 3 r² + a² r + a² = 0 dans [rPro, rRetro]).
inline double kerrPolarPhotonRadius(double aStar) {
    const double a = std::clamp(std::fabs(aStar), 0.0, 0.998);
    if (a < 1e-9) return 3.0;
    double lo = 0.0, hi = 0.0;
    kerrPhotonRadii(a, lo, hi);
    const double a2 = a * a;
    for (int it = 0; it < 64; ++it) {
        const double m = 0.5 * (lo + hi);
        const double g = m * m * (m - 3.0) + a2 * (m + 1.0);
        (g < 0.0 ? lo : hi) = m;
    }
    return 0.5 * (lo + hi);
}

// Paramètres d'impact conservés (xi = L_z / E, eta = Q / E²) d'une orbite sphérique de photons à r (Bardeen 1973).
inline void kerrXiEta(double a, double r, double& xi, double& eta) {
    const double a2 = a * a;
    const double rm1 = r - 1.0;
    xi = -(r * r * (r - 3.0) + a2 * (r + 1.0)) / (a * rm1);
    const double rm3 = r - 3.0;
    eta = -r * r * r * (r * rm3 * rm3 - 4.0 * a2) / (a2 * rm1 * rm1);
}

// Rayon de l'ombre de Kerr vue par le pôle (i = 0 ou pi) : cercle exact de rayon √(eta(r_polar) + a²).
inline double kerrFaceOnShadowRadius(double aStar) {
    const double a = std::clamp(std::fabs(aStar), 0.0, 0.998);
    if (a < 1e-9) return kShadowCritSchw;
    const double rp = kerrPolarPhotonRadius(a);
    const double a2 = a * a;
    const double rm1 = rp - 1.0;
    // Formule analytiquement régulière en a -> 0 (l'annulation a²/a² est levée grâce à xi(r_polar) = 0).
    const double etaPolar = (4.0 * rp * rp * rp - a2 * (rp + 1.0) * (rp + 1.0) / rp) / (rm1 * rm1);
    return std::sqrt(std::max(0.0, etaPolar + a2));
}

// Intervalle [r1, r2] des rayons d'orbites sphériques de photons formant le contour critique à l'inclinaison incRad.
inline void kerrShadowRadiusRange(double aStar, double incRad, double& r1, double& r2) {
    const double a = std::clamp(std::fabs(aStar), 0.0, 0.998);
    const double sinI = std::fabs(std::sin(incRad));
    const double cosI = std::cos(incRad);
    const double rPol = kerrPolarPhotonRadius(a);
    if (a < 1e-6 || sinI < 1e-6) { r1 = r2 = rPol; return; }
    double rPro = 0.0, rRetro = 0.0;
    kerrPhotonRadii(a, rPro, rRetro);
    const double cotI = cosI / sinI;
    const double cot2 = cotI * cotI;
    const double a2cos2 = a * a * cosI * cosI;
    auto beta2 = [&](double r) {
        double xi = 0.0, eta = 0.0;
        kerrXiEta(a, r, xi, eta);
        return eta + a2cos2 - xi * xi * cot2;
    };
    if (beta2(rPro) >= 0.0) {
        r1 = rPro;
    } else {
        double lo = rPro, hi = rPol;
        for (int it = 0; it < 64; ++it) {
            const double m = 0.5 * (lo + hi);
            (beta2(m) < 0.0 ? lo : hi) = m;
        }
        r1 = hi;
    }
    if (beta2(rRetro) >= 0.0) {
        r2 = rRetro;
    } else {
        double lo = rPol, hi = rRetro;
        for (int it = 0; it < 64; ++it) {
            const double m = 0.5 * (lo + hi);
            (beta2(m) > 0.0 ? lo : hi) = m;
        }
        r2 = lo;
    }
}

struct KerrShadowPoint {
    double alpha;   // coordonnée horizontale sur le ciel (en G M / c² ; < 0 prograde, > 0 rétrograde)
    double beta;    // coordonnée verticale le long de l'axe de spin projeté (en G M / c²)
    double rPh;     // rayon Boyer-Lindquist de l'orbite de photons associée
};

// Évalue un point (alpha, beta >= 0) du contour d'ombre critique de Kerr (Bardeen 1973) pour r dans [r1, r2].
inline KerrShadowPoint kerrShadowAtR(double aStar, double incRad, double r) {
    const double a = std::clamp(std::fabs(aStar), 0.0, 0.998);
    const double sinI = std::fabs(std::sin(incRad));
    const double cosI = std::cos(incRad);
    if (a < 1e-6) return {0.0, kShadowCritSchw, 3.0};
    if (sinI < 1e-6) return {0.0, kerrFaceOnShadowRadius(a), kerrPolarPhotonRadius(a)};
    double xi = 0.0, eta = 0.0;
    kerrXiEta(a, r, xi, eta);
    const double alpha = -xi / sinI;
    const double cotI = cosI / sinI;
    const double b2 = eta + a * a * cosI * cosI - xi * xi * cotI * cotI;
    return {alpha, std::sqrt(std::max(0.0, b2)), r};
}

// Rayon critique b_c(psi) de l'ombre de Kerr (en G M / c²) à l'azimut psi dans le plan du ciel
// (psi = 0 : côté rétrograde +alpha ; psi = pi : côté prograde -alpha ; symétrique en psi -> -psi).
// Se réduit EXACTEMENT à 3√3 quand a* = 0.
inline double kerrShadowRadius(double aStar, double incRad, double psi) {
    const double a = std::clamp(std::fabs(aStar), 0.0, 0.998);
    if (a < 1e-6) return kShadowCritSchw;
    const double sinI = std::fabs(std::sin(incRad));
    if (sinI < 1e-6) return kerrFaceOnShadowRadius(a);
    // Ramène psi dans [0, pi] (symétrie exacte beta <-> -beta)
    const double targetPsi = std::atan2(std::fabs(std::sin(psi)), std::cos(psi));
    double r1 = 0.0, r2 = 0.0;
    kerrShadowRadiusRange(a, incRad, r1, r2);
    if (targetPsi <= 1e-12) {
        const auto p = kerrShadowAtR(a, incRad, r2);
        return std::hypot(p.alpha, p.beta);
    }
    if (targetPsi >= kPiD - 1e-12) {
        const auto p = kerrShadowAtR(a, incRad, r1);
        return std::hypot(p.alpha, p.beta);
    }
    // L'angle atan2(beta(r), alpha(r)) décroît strictement de pi (en r1) à 0 (en r2)
    double lo = r1, hi = r2;
    for (int it = 0; it < 60; ++it) {
        const double m = 0.5 * (lo + hi);
        const auto p = kerrShadowAtR(a, incRad, m);
        const double ang = std::atan2(p.beta, p.alpha);
        if (ang > targetPsi) lo = m;
        else hi = m;
    }
    const auto p = kerrShadowAtR(a, incRad, 0.5 * (lo + hi));
    return std::hypot(p.alpha, p.beta);
}

// Bornes exactes du contour d'ombre de Kerr (Bardeen 1973) : alphaMin (< 0, prograde), alphaMax (> 0, rétrograde), betaMax.
inline void kerrShadowBounds(double aStar, double incRad, double& alphaMin, double& alphaMax, double& betaMax) {
    const double a = std::clamp(std::fabs(aStar), 0.0, 0.998);
    if (a < 1e-6) {
        alphaMin = -kShadowCritSchw;
        alphaMax = kShadowCritSchw;
        betaMax = kShadowCritSchw;
        return;
    }
    const double sinI = std::fabs(std::sin(incRad));
    if (sinI < 1e-6) {
        const double rf = kerrFaceOnShadowRadius(a);
        alphaMin = -rf;
        alphaMax = rf;
        betaMax = rf;
        return;
    }
    double r1 = 0.0, r2 = 0.0;
    kerrShadowRadiusRange(a, incRad, r1, r2);
    alphaMin = kerrShadowAtR(a, incRad, r1).alpha;
    alphaMax = kerrShadowAtR(a, incRad, r2).alpha;
    // Maximum de beta(r) par recherche ternaire sur [r1, r2] (unimodale)
    double lo = r1, hi = r2;
    for (int it = 0; it < 64; ++it) {
        const double m1 = lo + (hi - lo) / 3.0;
        const double m2 = hi - (hi - lo) / 3.0;
        if (kerrShadowAtR(a, incRad, m1).beta < kerrShadowAtR(a, incRad, m2).beta) lo = m1;
        else hi = m2;
    }
    betaMax = kerrShadowAtR(a, incRad, 0.5 * (lo + hi)).beta;
}

// Contour fermé complet de l'ombre de Kerr (nPoints échantillons uniformes en azimut psi dans [0, 2*pi)).
inline std::vector<KerrShadowPoint> kerrShadowContour(double aStar, double incRad, int nPoints) {
    std::vector<KerrShadowPoint> out;
    if (nPoints <= 0) return out;
    out.reserve(static_cast<size_t>(nPoints));
    for (int i = 0; i < nPoints; ++i) {
        const double psi = 2.0 * kPiD * static_cast<double>(i) / static_cast<double>(nPoints);
        const double bc = kerrShadowRadius(aStar, incRad, psi);
        out.push_back({bc * std::cos(psi), bc * std::sin(psi), 0.0});
    }
    return out;
}

// Conversion angle de départ chi -> angle effectif Schwarzschild pour la métrique de Kerr (utilisée en CPU et GPU) :
//   - capture exacte ssi chi <= chi_c(psi) (contour exact de Bardeen 1973) ;
//   - strictement monotone croissant en chi pour tout a* dans [0, 0.998] ;
//   - régime champ faible : 4/b + 4 a* sin(i) cos(psi) / b² (Iyer & Hansen 2009 / Epstein & Shapiro 1980) ;
//   - identique au bit près à chi quand a* = 0.
inline double kerrEffectiveChi(double r0, double chi, double cosPsi, double aStar, double sinInc, double bcPsi) {
    const double a = std::clamp(std::fabs(aStar), 0.0, 0.998);
    if (a < 1e-7) return chi;
    if (r0 <= 2.0001) return 0.0;
    const double metric = std::sqrt(1.0 - 2.0 / r0) / r0;
    const double chiC0 = std::asin(std::min(1.0, kShadowCritSchw * metric));
    const double chiCPsi = std::asin(std::min(1.0, bcPsi * metric));
    if (chi <= chiCPsi) return 0.0;      // dans l'ombre critique exacte de Kerr
    const double dx = chi - chiCPsi;
    const double dChiC = chiCPsi - chiC0;
    const double dFd = (a * sinInc * cosPsi) * metric;
    const double cInf = dChiC - dFd;
    const double L = 2.0 * chiC0;
    const double backTaper = std::clamp((kPiD - chi) / std::max(kPiD - chiCPsi, 1e-6), 0.0, 1.0);
    const double chiEff = chiC0 + dx + cInf * (dx / (dx + std::max(L, 1e-12))) * backTaper;
    return std::clamp(chiEff, chiC0 + 1e-12, kPiD);
}

// Déviation radiale autour d'un trou noir de Kerr : -1 si capturé dans l'ombre de Bardeen, sinon angle alpha (rad).
// Se réduit EXACTEMENT à traceRay(r0, chi) quand a* = 0.
inline double traceRayKerr(double r0, double chi, double psi, double aStar, double incRad) {
    const double a = std::clamp(std::fabs(aStar), 0.0, 0.998);
    if (a < 1e-7) return traceRay(r0, chi);
    if (r0 <= 2.0001) return -1.0;
    if (chi >= kPiD - 1e-9) return 0.0;
    if (chi <= 0.0) return -1.0;
    const double bcPsi = kerrShadowRadius(a, incRad, psi);
    const double sinInc = std::fabs(std::sin(incRad));
    const double chiEff = kerrEffectiveChi(r0, chi, std::cos(psi), a, sinInc, bcPsi);
    if (chiEff <= 0.0) return -1.0;
    return traceRay(r0, chiEff);
}

// Déviation tangentielle gravitomagnétique de Kerr (Klioner 1991 / Sereno 2003) : +4 a* sin(i) sin(psi) / b² en champ faible.
inline double kerrTangentialDeflection(double r0, double chi, double sinPsi, double aStar, double sinInc, double bcPsi) {
    const double a = std::clamp(std::fabs(aStar), 0.0, 0.998);
    if (a < 1e-7 || r0 <= 2.0001) return 0.0;
    const double b = r0 * std::sin(chi) / std::sqrt(1.0 - 2.0 / r0);
    const double denom = b * b + bcPsi * bcPsi;
    if (denom <= 1e-12) return 0.0;
    return (4.0 * a * sinInc * sinPsi / denom) * 0.5 * (1.0 + std::cos(chi));
}

// Facteur de décalage relativiste g = nu_obs / nu_em pour un gaz en rotation képlérienne prograde autour d'un trou noir
// de Kerr (Cunningham 1975 ; Luminet 1979) : combine décalage gravitationnel et effet Doppler relativiste.
// cosPsi < 0 : côté prograde en approche (g > 1, amplifié) ; cosPsi > 0 : côté rétrograde en éloignement (g < 1, atténué).
inline double kerrDopplerFactor(double r, double b, double cosPsi, double aStar, double sinInc) {
    const double a = std::clamp(std::fabs(aStar), 0.0, 0.998);
    const double rSafe = std::max(r, 1.05);
    const double om = 1.0 / (std::pow(rSafe, 1.5) + a);
    const double num2 = 1.0 - 2.0 / rSafe + 4.0 * a * om / rSafe -
                        (rSafe * rSafe + a * a + 2.0 * a * a / rSafe) * om * om;
    const double num = std::sqrt(std::max(num2, 1e-4));
    const double den = std::max(1.0 + om * b * cosPsi * sinInc, 0.25);
    return num / den;
}

// Repli ciel complet : reconstruit la direction monde unitaire depuis une direction dans le repère caméra (right, up, fwd).
inline void cameraDirToWorld(double dx, double dy, double dz,
                             const double right[3], const double up[3], const double fwd[3],
                             double outWorld[3]) {
    double wx = dx * right[0] + dy * up[0] + dz * fwd[0];
    double wy = dx * right[1] + dy * up[1] + dz * fwd[1];
    double wz = dx * right[2] + dy * up[2] + dz * fwd[2];
    const double len = std::sqrt(wx * wx + wy * wy + wz * wz);
    if (len > 0.0) { wx /= len; wy /= len; wz /= len; }
    outWorld[0] = wx;
    outWorld[1] = wy;
    outWorld[2] = wz;
}

// Projection équirectangulaire sans couture d'une direction monde unitaire vers (u, v) dans [0, 1]².
inline void worldDirToEquirectUv(const double dirWorld[3], double& u, double& v) {
    const double len = std::sqrt(dirWorld[0] * dirWorld[0] + dirWorld[1] * dirWorld[1] + dirWorld[2] * dirWorld[2]);
    const double x = len > 0.0 ? dirWorld[0] / len : 1.0;
    const double y = len > 0.0 ? dirWorld[1] / len : 0.0;
    const double z = len > 0.0 ? std::clamp(dirWorld[2] / len, -1.0, 1.0) : 0.0;
    u = std::atan2(y, x) / (2.0 * kPiD) + 0.5;
    v = 0.5 - std::asin(z) / kPiD;
}

}  // namespace univers
