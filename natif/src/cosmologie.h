// Appli PC « Univers » : distances dans l'univers en expansion (équations de Friedmann).
//
// Mêmes hypothèses que la page (20_physics.js, buildCosmo) : matière, rayonnement (photons à 2,7255 K et 3,046
// neutrinos sans masse : Omega_r h² = 4,1837e-5), courbure Omega_k = 1 - Omega_m - Omega_de - Omega_r, et énergie
// noire. En plus de la page : énergie noire qui varie, w(a) = w0 + wa (1 - a) (Chevallier et Polarski 2001 ;
// Linder 2003), dont la densité vaut rho(a) / rho(1) = a^(-3 (1 + w0 + wa)) exp(-3 wa (1 - a)) pour a <= 1.
// Garde-fou futur (a > 1) : la paramétrisation CPL n'est ajustée que sur le passé (a <= 1) et diverge physiquement
// pour a > 1 ; au-delà d'aujourd'hui (a > 1), w est figé à w0 (raccord C¹ en a = 1) et un avertissement est exposé.
// Par défaut, l'univers est strictement plat (Omega_k = 0 : ode = 1 - om - omegaR()).
// Distance à cet instant d'un objet de décalage vers le rouge z (distance comobile transverse) :
//   chi = (c / H0) * intégrale de 0 à z de dz' / E(z'),  puis sinus ou sinus hyperbolique si l'espace est courbe.
#pragma once
#include <algorithm>
#include <cmath>
#include <vector>

#include "../physique/constantes_univers.h"

namespace cosmo {

constexpr double kCKms = 299792.458;
constexpr double kOmegaRH2 = 4.1837e-5;
constexpr double kMpcInLy = 3.0856775814913673e22 / 9.4607304725808e15;
constexpr const char* kCplFutureWarning =
    "Extrapolation CPL (a > 1) : w(a) = w0 + wa(1 − a) n'est contrainte que dans le passé (a <= 1) ; "
    "au-delà d'aujourd'hui, w est figé à w0 pour éviter une divergence non physique.";

constexpr double omegaRFor(double h0KmsMpc) {
    const double h = h0KmsMpc / 100.0;
    return kOmegaRH2 / (h * h);
}

constexpr double flatOde(double omVal, double h0KmsMpc) {
    return 1.0 - omVal - omegaRFor(h0KmsMpc);
}

struct Params {
    double h0 = univers::constantes::kH0;                                           // km/s/Mpc (Planck 2018 VI, A&A 641, A6)
    double om = univers::constantes::kOmegaM;                                       // 0,315 (Planck 2018 VI)
    double ode = flatOde(univers::constantes::kOmegaM, univers::constantes::kH0);   // strictement plat : 1 - om - omegaR()
    double w0 = univers::constantes::kW0;                                           // -1,0 (modèle ΛCDM)
    double wa = univers::constantes::kWa;                                           //  0,0 (modèle ΛCDM)

    static constexpr Params flat(double h0Val, double omVal, double w0Val = -1.0, double waVal = 0.0) {
        return Params{h0Val, omVal, flatOde(omVal, h0Val), w0Val, waVal};
    }

    double omegaR() const { return omegaRFor(h0); }
    double omegaK() const {
        const double ok = 1.0 - om - ode - omegaR();
        return std::fabs(ok) < 1e-14 ? 0.0 : ok;
    }

    // Vrai si le modèle utilise CPL (wa != 0) et qu'on évalue le futur (a > 1), où w est figé à w0.
    bool cplFutureExtrapolation(double a) const { return a > 1.0 && std::fabs(wa) > 1e-6; }
    bool hasDynamicDe() const { return std::fabs(wa) > 1e-6; }

    // Densité d'énergie noire normalisée Ω_de(a) = Ω_de * rho_de(a)/rho_de(1).
    // Pour a <= 1 : CPL exact w(a) = w0 + wa (1 - a).
    // Pour a > 1  : w figé à w0 (raccord C¹ en a = 1) afin d'éviter la divergence non physique de CPL dans le futur.
    double darkEnergyDensity(double a) const {
        if (ode == 0.0) return 0.0;
        const double ac = std::max(a, 1e-15);
        double exponent = 0.0;
        if (ac > 1.0 && std::fabs(wa) > 1e-6) {
            exponent = -3.0 * (1.0 + w0) * std::log(ac);
        } else {
            exponent = -3.0 * (1.0 + w0 + wa) * std::log(ac) - 3.0 * wa * (1.0 - ac);
        }
        return ode * std::exp(std::clamp(exponent, -700.0, 700.0));
    }

    // E²(a) = (H(a) / H0)²
    double e2AtScale(double a) const {
        const double ac = std::max(a, 1e-15);
        const double invA = 1.0 / ac;
        const double invA2 = invA * invA;
        return omegaR() * invA2 * invA2 + om * invA2 * invA + omegaK() * invA2 + darkEnergyDensity(ac);
    }

    // E(z) = H(z) / H0
    double e(double z) const {
        const double a = 1.0 / std::max(1.0 + z, 1e-15);
        return std::sqrt(std::max(e2AtScale(a), 1e-30));
    }
};

// Préréglages cosmologiques publiés (2018–2026), tous strictement plats (Ω_k = 0), avec source et statut.
struct Preset {
    const char* label;
    const char* shortLabel;
    Params params;
    const char* status;
    const char* source;
};

inline constexpr Preset kPresets[] = {
    {"Valeurs mesurées (Planck 2018)", "Planck 2018",
     Params::flat(67.4, 0.315, -1.0, 0.0),
     "mesuré (H0, Ωm) ; modèle ΛCDM plat (w0 = −1, wa = 0)",
     "Planck Collaboration 2018 VI (A&A 641, A6) : H0 = 67,4 ± 0,5 km/s/Mpc, Ωm = 0,315 ± 0,007."},
    {"DESI DR2 + CMB + SN", "DESI DR2 (~3σ)",
     Params::flat(67.4, 0.315, -0.80, -0.72),
     "ajustement DESI DR2 ~3σ (indication, pas découverte)",
     "DESI Collaboration 2025 (DR2 BAO, arXiv:2503.14738) + CMB + SN Ia (DES-Dovekie) : w0 = −0,80, wa = −0,72."},
    {"SH0ES (H0 = 73,04)", "SH0ES (73,04)",
     Params::flat(73.04, 0.315, -1.0, 0.0),
     "mesuré localement (tension de Hubble ~5σ avec Planck)",
     "Riess et al. 2022 (ApJL 934, L7 ; céphéides + SN Ia) : H0 = 73,04 ± 1,04 km/s/Mpc."},
    {"ACT DR6 + Planck + DESI", "ACT DR6 + Planck + DESI",
     Params::flat(68.43, 0.315, -1.0, 0.0),
     "mesuré (CMB haute résolution + BAO DESI DR2)",
     "Louis et al. 2025 (ACT DR6, arXiv:2503.14452 ; P-ACT + DESI DR2) : H0 = 68,43 ± 0,27 km/s/Mpc."},
};
constexpr int kPresetCount = static_cast<int>(sizeof(kPresets) / sizeof(kPresets[0]));

// Table de la distance comobile transverse (Mpc) pour z = exp(u * ln(1 + zMax)) - 1, u de 0 à 1 en `steps` pas égaux.
// Intégration par la règle de Simpson, variable ln(1 + z) (l'intégrande y est lisse), 8 sous-pas par pas de table.
inline std::vector<double> distanceTable(const Params& p, double zMax, int steps) {
    std::vector<double> out(static_cast<size_t>(steps) + 1, 0.0);
    const double lz = std::log(1.0 + zMax), dh = kCKms / p.h0;
    auto f = [&](double s) { const double x = std::exp(s); return x / p.e(x - 1.0); };      // dz = (1 + z) ds
    double chi = 0.0;
    const int sub = 8;
    for (int k = 1; k <= steps; ++k) {
        const double s0 = lz * (k - 1) / steps, h = lz / steps / sub;
        for (int j = 0; j < sub; j += 2) chi += h / 3.0 * (f(s0 + j * h) + 4.0 * f(s0 + (j + 1) * h) + f(s0 + (j + 2) * h));
        const double ok = p.omegaK(), c = chi * dh;
        double dm = c;
        if (ok > 1e-9) dm = dh / std::sqrt(ok) * std::sinh(std::sqrt(ok) * chi);
        else if (ok < -1e-9) dm = dh / std::sqrt(-ok) * std::sin(std::sqrt(-ok) * chi);
        out[static_cast<size_t>(k)] = dm;
    }
    return out;
}

// Facteur d'échelle a (1 aujourd'hui) à tGyr milliards d'années d'aujourd'hui (positif : avenir), en suivant
// da/dt = a H0 E(a) par la méthode de Runge-Kutta d'ordre 4, pas de 2 millions d'années.
inline double scaleFactorAt(const Params& p, double tGyr) {
    const double h = p.h0 / 977.7922216807891;      // H0 en milliards d'années^-1
    auto f = [&](double a) { return a * h * p.e(1.0 / a - 1.0); };
    const int steps = static_cast<int>(std::ceil(std::fabs(tGyr) / 0.002));
    if (steps == 0) return 1.0;
    const double dt = tGyr / steps;
    double a = 1.0;
    for (int i = 0; i < steps; ++i) {
        const double k1 = f(a), k2 = f(a + 0.5 * dt * k1), k3 = f(a + 0.5 * dt * k2), k4 = f(a + dt * k3);
        a = std::max(a + dt / 6.0 * (k1 + 2 * k2 + 2 * k3 + k4), 1e-6);
    }
    return a;
}

// Âge de l'univers aujourd'hui, en milliards d'années : intégrale de da / (a H(a)) de 0 à 1.
inline double ageGyr(const Params& p) {
    const int n = 20000;
    double sum = 0.0;
    auto f = [&](double a) { return a <= 0 ? 0.0 : 1.0 / (a * p.e(1.0 / a - 1.0)); };
    for (int i = 0; i < n; i += 2) {
        const double h = 1.0 / n;
        sum += h / 3.0 * (f(i * h) + 4.0 * f((i + 1) * h) + f((i + 2) * h));
    }
    return sum * 977.7922216807891 / p.h0;      // 1 / (1 km/s/Mpc) = 977,79 milliards d'années
}

}  // namespace cosmo
