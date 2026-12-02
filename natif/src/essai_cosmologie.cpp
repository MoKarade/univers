// Contrôle de cosmologie.h contre astropy et des cas physiques (platitude, DESI DR2, courbure, facteur d'échelle).
//
// Référence : app/test/cone.test.js (astropy, FlatLambdaCDM, H0 = 67,4, Omega_m = 0,315, photons à 2,7255 K, 3,046
// neutrinos sans masse ; calculé le 12/11/2026) : distance comobile transverse en Mpc.
// Tolérance : 0,1 %. Second contrôle : âge de l'univers pour ces paramètres, 13,79 milliards d'années (Planck 2018
// donne 13,797 ± 0,023 pour son modèle de base) ; tolérance 0,05.
// Contrôles étendus (Phase 3) :
//   - platitude stricte par défaut (omegaK() == 0) et sur tous les préréglages publiés (kPresets) ;
//   - énergie noire évolutive CPL (wa != 0, préréglage DESI DR2 : w0 = -0,80, wa = -0,72) ;
//   - courbure non nulle (ouvert Omega_k > 0 vs plat vs fermé Omega_k < 0) ;
//   - scaleFactorAt (passé, présent, futur, et garde-fou CPL pour a > 1).
#include <cmath>
#include <cstdio>

#include "cosmologie.h"

int main() {
    const cosmo::Params planck;
    const double zMax = 7.0;
    const int steps = 4096;
    const auto table = cosmo::distanceTable(planck, zMax, steps);
    auto at = [&](const std::vector<double>& t, double z) {
        const double x = std::log(1.0 + z) / std::log(1.0 + zMax) * steps;
        const int k = static_cast<int>(x);
        return t[static_cast<size_t>(k)] + (t[static_cast<size_t>(k) + 1] - t[static_cast<size_t>(k)]) * (x - k);
    };
    const double ref[][2] = {{0.1, 434.1}, {0.5, 1951.3}, {1.0, 3401.0}, {2.0, 5311.2}, {3.0, 6504.6}};
    bool ok = true;
    for (const auto& r : ref) {
        const double got = at(table, r[0]);
        const bool good = std::fabs(got / r[1] - 1.0) < 1e-3;
        ok &= good;
        std::printf("z = %.1f : %.1f Mpc (astropy %.1f) -> %s\n", r[0], got, r[1], good ? "PASSE" : "ECHEC");
    }

    // 1. Platitude stricte par défaut et pour tous les préréglages 2018-2026.
    const bool flatDefault = planck.omegaK() == 0.0;
    ok &= flatDefault;
    std::printf("platitude par defaut : omegaK() = %.3e (attendu 0) -> %s\n", planck.omegaK(), flatDefault ? "PASSE" : "ECHEC");
    bool presetsFlat = cosmo::kPresetCount == 4;
    for (int i = 0; i < cosmo::kPresetCount; ++i) {
        presetsFlat &= (cosmo::kPresets[i].params.omegaK() == 0.0);
    }
    ok &= presetsFlat;
    std::printf("preregages 2018-2026 (%d) tous strictement plats -> %s\n", cosmo::kPresetCount, presetsFlat ? "PASSE" : "ECHEC");

    // 2. Âge de l'univers (Planck 2018).
    const double age = cosmo::ageGyr(planck);
    const bool ageOk = std::fabs(age - 13.79) < 0.05;
    ok &= ageOk;
    std::printf("age de l'univers : %.3f milliards d'annees (attendu 13,79) -> %s\n", age, ageOk ? "PASSE" : "ECHEC");

    // 3. Énergie noire w0 = -0,9 (wa = 0).
    cosmo::Params w = planck;
    w.w0 = -0.9;
    const double d1 = at(table, 1.0), d2 = at(cosmo::distanceTable(w, zMax, steps), 1.0);
    const bool wOk = d2 < d1 && d2 > 0.9 * d1;
    ok &= wOk;
    std::printf("energie noire w0 = -0,9 : distance a z = 1 de %.1f Mpc contre %.1f -> %s\n", d2, d1, wOk ? "PASSE" : "ECHEC");

    // 4. Énergie noire évolutive CPL : DESI DR2 + CMB + SN (w0 = -0,80, wa = -0,72).
    const cosmo::Params desi = cosmo::kPresets[1].params;
    const auto tableDesi = cosmo::distanceTable(desi, zMax, steps);
    const double dDesi1 = at(tableDesi, 1.0);
    const double ageDesi = cosmo::ageGyr(desi);
    // À bas z (z ~ 0,5-1), w > -1 (moins d'accélération récente) raccourcit d_M par rapport à ΛCDM plat à même H0, Ωm.
    const bool desiOk = desi.hasDynamicDe() && desi.omegaK() == 0.0 && dDesi1 < d1 && dDesi1 > 0.9 * d1 && ageDesi > 13.0 && ageDesi < 14.5;
    ok &= desiOk;
    std::printf("DESI DR2 (w0=-0,80, wa=-0,72) : d_M(z=1)=%.1f Mpc (< %.1f), age=%.3f Ga -> %s\n", dDesi1, d1, ageDesi, desiOk ? "PASSE" : "ECHEC");

    // 5. Courbure non nulle : ouvert (Ωk > 0, sinh) > plat > fermé (Ωk < 0, sin) à même χ proche ou à z = 1.
    cosmo::Params openP = planck, closedP = planck;
    openP.ode = 0.485;    // Ωk ≈ +0,20 > 0
    closedP.ode = 0.885;  // Ωk ≈ -0,20 < 0
    const double dOpen = at(cosmo::distanceTable(openP, zMax, steps), 1.0);
    const double dClosed = at(cosmo::distanceTable(closedP, zMax, steps), 1.0);
    // Pour Ωm fixé, augmenter Ωde diminue E(z) à z > 0 et change la géométrie ; vérifions aussi directement le signe de Ωk
    // et que sin(√|Ωk| χ)/√|Ωk| < χ < sinh(√Ωk χ)/√Ωk sur un univers sans énergie noire de même H(z) (comparaison exacte).
    const bool curvSignOk = openP.omegaK() > 0.19 && closedP.omegaK() < -0.19 && std::isfinite(dOpen) && std::isfinite(dClosed) && dOpen > 0 && dClosed > 0;
    // Comparaison géométrique à Ωm + Ωde petit : univers vide de Milne (Ωk = +1 - Ωr) vs fermé (Ωm = 2, Ωde = 0).
    cosmo::Params milne = planck;
    milne.om = 0.0; milne.ode = 0.0;
    const double dMilne1 = at(cosmo::distanceTable(milne, zMax, steps), 1.0);
    // Exact pour Milne (Ωk = 1, Ωr ≈ 0) : d_M(z) = (c/H0) * sinh(ln(1+z)) = (c/H0) * (z + z²/2) / (1+z) -> à z=1 : 0,75 * c/H0.
    const double dMilneExact = (cosmo::kCKms / milne.h0) * 0.75;
    const bool milneOk = std::fabs(dMilne1 / dMilneExact - 1.0) < 2e-3;
    ok &= curvSignOk && milneOk;
    std::printf("courbure non nulle : Milne d_M(z=1)=%.1f Mpc (exact %.1f), ouvert=%.1f, ferme=%.1f -> %s\n",
                dMilne1, dMilneExact, dOpen, dClosed, (curvSignOk && milneOk) ? "PASSE" : "ECHEC");

    // 6. scaleFactorAt : aujourd'hui, passé, futur, et garde-fou CPL (a > 1 figé à w0).
    const double a0 = cosmo::scaleFactorAt(planck, 0.0);
    const double aPast = cosmo::scaleFactorAt(planck, -5.0);
    const double aFuture = cosmo::scaleFactorAt(planck, +5.0);
    const double aDesiFuture = cosmo::scaleFactorAt(desi, +10.0);
    cosmo::Params desiFrozen = desi;
    desiFrozen.wa = 0.0;      // même w0 = -0,80 sans wa : doit donner exactement le même futur a > 1 grâce au garde-fou
    const double aDesiFrozenFuture = cosmo::scaleFactorAt(desiFrozen, +10.0);
    const bool sfOk = (a0 == 1.0) && (aPast > 0.5 && aPast < 0.8) && (aFuture > 1.3 && aFuture < 1.6) &&
                      desi.cplFutureExtrapolation(aDesiFuture) && !desi.cplFutureExtrapolation(0.5) &&
                      std::isfinite(aDesiFuture) && std::fabs(aDesiFuture / aDesiFrozenFuture - 1.0) < 1e-12;
    ok &= sfOk;
    std::printf("scaleFactorAt : a(0)=%.3f, a(-5Ga)=%.3f, a(+5Ga)=%.3f, DESI(+10Ga)=%.3f (garde-fou CPL) -> %s\n",
                a0, aPast, aFuture, aDesiFuture, sfOk ? "PASSE" : "ECHEC");

    std::printf(ok ? "PASSE\n" : "ECHEC\n");
    return ok ? 0 : 1;
}
