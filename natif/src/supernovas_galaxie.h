// Appli PC « Univers » : supernovas programmées dans la Voie lactée (flux de Poisson déterministe,
// courbes de lumière Type Ia / II, rémanents en expansion Sedov-Taylor) et bilan de masse/gaz/métallicité
// galactique (modèle évolutif Kennicutt-Schmidt + pic starburst lors de la rencontre Voie lactée–Andromède).
//
// Sources publiées :
//   - Masse stellaire et gaz Voie lactée : Bland-Hawthorn & Gerhard 2016 (ARA&A 54, 529) :
//     M_*,0 = 5,5 × 10^10 M☉, M_gaz,0 = 8,0 × 10^9 M☉.
//   - Taux de formation stellaire : Licquia & Newman 2015 (ApJ 806, 96) : SFR_0 = 1,65–2,0 M☉/an (retenu 1,8).
//   - Fraction de recyclage stellaire (IMF Kroupa) : Madau & Dickinson 2014 (ARA&A 52, 415) : R ≈ 0,42.
//   - Taux de supernovas galactique : Rozwadowska, Vissani & Cappellaro 2021 (New Astron. 83, 101498) :
//     R_SN,0 = 1,63 ± 0,46 SN/siècle (~78 % effondrement de cœur Type II/Ib/Ic, ~22 % Type Ia ; Li et al. 2011).
//   - Courbes de lumière : Riess et al. 2022 (Type Ia, M_V ≈ -19,3) ; Anderson et al. 2014 (Type II, M_V ≈ -17,2).
//   - Rémanents : Sedov-Taylor R = 1,15 (E0 t^2 / rho)^0,2 puis phase radiative snowplow (Cioffi et al. 1988).
//   - Bras spiraux : Reid et al. 2019 (ApJ 885, 131, table 2).
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#ifndef UNIVERS_SANS_VULKAN
#include "commun.h"
#endif

namespace univers {

#ifdef UNIVERS_SANS_VULKAN
struct Vec3 { double x, y, z; };
#endif

namespace sn_detail {

constexpr double kPi = 3.14159265358979323846;
constexpr double kKpcToLy = 3261.5637769;
constexpr double kPcToLy = 3.2615637769;
constexpr double kPcToCm = 3.0856775814913673e18;
constexpr double kYearSec = 31557600.0;
constexpr double kMsunG = 1.98847e33;
constexpr double kMhG = 1.6735e-24;
constexpr double kKmsKpcToRadGa = 1.0227121650456;
constexpr double kR0Kpc = 8.2;
constexpr double kV0Kms = 232.8;

// Matrice galactocentrique -> écliptique J2000 (identique à orbite_galactique.h / DATA.M_GAL2ECL).
constexpr double kGal2Ecl[3][3] = {
    {-0.0548756577,  0.4941094372, -0.8676661376},
    {-0.9938213670, -0.1109908412, -0.0003515418},
    {-0.0964766946,  0.8622858559,  0.4971472117},
};

inline Vec3 galToEclHelioLy(double gxKpc, double gyKpc, double gzKpc) {
    // Soleil en (-R0, 0, 0) kpc dans le repère galactocentrique
    const double dx = gxKpc + kR0Kpc;
    const double dy = gyKpc;
    const double dz = gzKpc;
    return {
        (kGal2Ecl[0][0] * dx + kGal2Ecl[0][1] * dy + kGal2Ecl[0][2] * dz) * kKpcToLy,
        (kGal2Ecl[1][0] * dx + kGal2Ecl[1][1] * dy + kGal2Ecl[1][2] * dz) * kKpcToLy,
        (kGal2Ecl[2][0] * dx + kGal2Ecl[2][1] * dy + kGal2Ecl[2][2] * dz) * kKpcToLy,
    };
}

inline uint64_t splitmix64(uint64_t x) {
    x += 0x9e3779b97f4a7c15ull;
    x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ull;
    x = (x ^ (x >> 27)) * 0x94d049bb133111ebull;
    return x ^ (x >> 31);
}

inline double rand01(uint64_t& state) {
    state = splitmix64(state);
    return static_cast<double>(state >> 11) * (1.0 / 9007199254740992.0);
}

inline double randNormal(uint64_t& state) {
    const double u1 = std::max(rand01(state), 1e-12);
    const double u2 = rand01(state);
    return std::sqrt(-2.0 * std::log(u1)) * std::cos(2.0 * kPi * u2);
}

inline int randPoisson(double lambda, uint64_t& state) {
    if (!(lambda > 0.0)) return 0;
    if (lambda > 25.0) {
        // Approximation normale pour taux starburst extrêmes
        const double z = randNormal(state);
        return std::max(0, static_cast<int>(std::lround(lambda + std::sqrt(lambda) * z)));
    }
    const double L = std::exp(-lambda);
    int k = 0;
    double p = 1.0;
    do {
        ++k;
        p *= std::max(rand01(state), 1e-15);
    } while (p > L && k < 200);
    return k - 1;
}

// 5 bras spiraux principaux de Reid et al. 2019 (table 2) : betaKink (deg), rKink (kpc), pitch (deg), poids relatif
struct SpiralArmRef {
    double betaKinkDeg;
    double rKinkKpc;
    double pitchDeg;
    double widthKpc;
    double weight;
};

constexpr SpiralArmRef kArms[5] = {
    {18.0,  4.46, 12.0, 0.22, 0.16},  // Norma
    {23.0,  4.91, 13.0, 0.28, 0.25},  // Scutum-Centaurus
    {24.0,  6.04, 11.5, 0.30, 0.23},  // Sagittarius-Carina
    { 9.0,  8.26, 11.4, 0.32, 0.10},  // Local (Orion spur)
    {40.0,  8.87, 10.0, 0.36, 0.26},  // Perseus
};

}  // namespace sn_detail

// ---------------------------------------------------------------- Bilan galactique évolutif
struct GalacticBudgetState {
    double tGa = 0.0;                 // milliards d'années depuis J2000 ([-13,2 ; +15,0])
    double mStarSun = 5.5e10;         // masse stellaire vivante (M☉)
    double mGasSun = 8.0e9;           // masse de gaz interstellaire (M☉)
    double mRemnantsSun = 5.0e9;      // résidus compacts totaux : WD + NS + BH (M☉)
    double mCompactSun = 6.5e8;       // étoiles à neutrons + trous noirs stellaires issus de SN CC (M☉)
    double mBaryonTotalSun = 6.8e10;  // M_* + M_gaz + M_remnants (M☉, conservé pour t >= 0 en boîte fermée)
    double sfrSunYr = 1.8;            // taux de formation stellaire (M☉/an)
    double starburstFactor = 1.0;     // amplification due à la rencontre Voie lactée–Andromède
    double zOverZsun = 1.0;           // métallicité du gaz Z / Z☉
    double snRateCentury = 1.63;      // taux total SN / siècle
    double snRateCcCentury = 1.2714;  // taux SN effondrement de cœur (Type II/Ib/Ic) / siècle
    double snRateIaCentury = 0.3586;  // taux SN Type Ia / siècle
    double snCumulSinceNow = 0.0;     // supernovas cumulées depuis t = 0 (signé)
};

class BilanGalactique {
public:
    static constexpr double kTMinGa = -13.2;
    static constexpr double kTMaxGa = 15.0;
    static constexpr double kDtGa = 0.01;      // pas de 10 Ma

    // Constantes publiées à t = 0 (aujourd'hui)
    static constexpr double kMStar0 = 5.5e10;       // Bland-Hawthorn & Gerhard 2016 (ARA&A 54, 529)
    static constexpr double kMGas0 = 8.0e9;         // Bland-Hawthorn & Gerhard 2016
    static constexpr double kMRem0 = 5.0e9;         // résidus accumulés sur 13 Ga (WD + NS + BH)
    static constexpr double kMCompact0 = 6.5e8;     // NS + BH stellaires accumulés
    static constexpr double kSfr0 = 1.8;            // Licquia & Newman 2015 (ApJ 806, 96 : 1,65–2,0 M☉/an)
    static constexpr double kRecycleR = 0.42;       // Madau & Dickinson 2014 (IMF Kroupa)
    static constexpr double kSnRate0 = 1.63;        // Rozwadowska et al. 2021 (New Astron. 83, 101498)
    static constexpr double kCcShare0 = 0.78;       // Li et al. 2011 (MNRAS 412, 1473)
    static constexpr double kIaShare0 = 0.22;
    static constexpr double kYieldZsun = 1.05;      // rendement métallique effectif y_Z / Z☉ (Tinsley 1980)

    BilanGalactique() { buildTable(); }

    // Amplification starburst de la rencontre Voie lactée–Andromède (péricentre ~+4,05 Ga, fusion ~+4,65 Ga ; Cox et al. 2008).
    static double starburstAt(double tGa) {
        const double b1 = 1.7 * std::exp(-0.5 * std::pow((tGa - 4.05) / 0.24, 2.0));
        const double b2 = 3.1 * std::exp(-0.5 * std::pow((tGa - 4.65) / 0.34, 2.0));
        return 1.0 + b1 + b2;
    }

    GalacticBudgetState evaluate(double yearsFromJ2000) const {
        const double tGa = std::clamp(yearsFromJ2000 * 1e-9, kTMinGa, kTMaxGa);
        const double x = (tGa - kTMinGa) / kDtGa;
        const size_t i = std::min(static_cast<size_t>(std::max(0.0, std::floor(x))), table_.size() - 2);
        const double f = std::clamp(x - static_cast<double>(i), 0.0, 1.0);
        const GalacticBudgetState& a = table_[i];
        const GalacticBudgetState& b = table_[i + 1];
        auto mix = [f](double u, double v) { return u + (v - u) * f; };
        GalacticBudgetState s;
        s.tGa = tGa;
        s.mStarSun = mix(a.mStarSun, b.mStarSun);
        s.mGasSun = mix(a.mGasSun, b.mGasSun);
        s.mRemnantsSun = mix(a.mRemnantsSun, b.mRemnantsSun);
        s.mCompactSun = mix(a.mCompactSun, b.mCompactSun);
        s.mBaryonTotalSun = s.mStarSun + s.mGasSun + s.mRemnantsSun;
        s.sfrSunYr = mix(a.sfrSunYr, b.sfrSunYr);
        s.starburstFactor = starburstAt(tGa);
        s.zOverZsun = mix(a.zOverZsun, b.zOverZsun);
        s.snRateCcCentury = mix(a.snRateCcCentury, b.snRateCcCentury);
        s.snRateIaCentury = mix(a.snRateIaCentury, b.snRateIaCentury);
        s.snRateCentury = s.snRateCcCentury + s.snRateIaCentury;
        s.snCumulSinceNow = mix(a.snCumulSinceNow, b.snCumulSinceNow);
        return s;
    }

    // Lignes prêtes à afficher dans le panneau Univers (règle de vérité : statut « modèle » + sources publiées).
    std::vector<std::string> summaryLines(double yearsFromJ2000) const {
        const GalacticBudgetState s = evaluate(yearsFromJ2000);
        auto fmt = [](const char* pattern, auto... args) {
            char buf[256];
            std::snprintf(buf, sizeof(buf), pattern, args...);
            return std::string(buf);
        };
        std::vector<std::string> lines;
        lines.push_back("Bilan galactique Voie lactee (modele evolutif, BHG 2016 / Licquia & Newman 2015) :");
        lines.push_back(fmt("  Etoiles : %.2f x 10^10 Msol | Gaz : %.2f x 10^9 Msol | Residus compacts : %.2f x 10^9 Msol",
                            s.mStarSun / 1e10, s.mGasSun / 1e9, s.mRemnantsSun / 1e9));
        lines.push_back(fmt("  Formation stellaire (SFR) : %.2f Msol/an%s | Metallicite : %.2f Zsol",
                            s.sfrSunYr, s.starburstFactor > 1.3 ? " (pic starburst VL-M31)" : "", s.zOverZsun));
        lines.push_back(fmt("  Supernovas (modele, Rozwadowska 2021) : %.2f / siecle (II/Ib/Ic %.2f, Ia %.2f)",
                            s.snRateCentury, s.snRateCcCentury, s.snRateIaCentury));
        if (std::fabs(s.snCumulSinceNow) >= 1.0) {
            lines.push_back(fmt("  Cumul SN depuis J2000 : %+.2e supernovas | NS+BH stellaires : %.2f x 10^8 Msol",
                                s.snCumulSinceNow, s.mCompactSun / 1e8));
        }
        return lines;
    }

private:
    std::vector<GalacticBudgetState> table_;

    static void updateRates(GalacticBudgetState& s) {
        s.mBaryonTotalSun = s.mStarSun + s.mGasSun + s.mRemnantsSun;
        s.starburstFactor = starburstAt(s.tGa);
        const double gRatio = std::max(s.mGasSun / kMGas0, 0.0);
        s.sfrSunYr = kSfr0 * std::pow(gRatio, 1.4) * s.starburstFactor;
        s.snRateCcCentury = kSnRate0 * kCcShare0 * (s.sfrSunYr / kSfr0);
        s.snRateIaCentury = kSnRate0 * kIaShare0 * (s.mStarSun / kMStar0);
        s.snRateCentury = s.snRateCcCentury + s.snRateIaCentury;
    }

    void buildTable() {
        const size_t n = static_cast<size_t>(std::lround((kTMaxGa - kTMinGa) / kDtGa)) + 1;
        const size_t idx0 = static_cast<size_t>(std::lround((0.0 - kTMinGa) / kDtGa));
        table_.resize(n);

        // État exact à t = 0
        GalacticBudgetState s0{};
        s0.tGa = 0.0;
        s0.mStarSun = kMStar0;
        s0.mGasSun = kMGas0;
        s0.mRemnantsSun = kMRem0;
        s0.mCompactSun = kMCompact0;
        s0.zOverZsun = 1.0;
        s0.snCumulSinceNow = 0.0;
        updateRates(s0);
        table_[idx0] = s0;

        // 1) Intégration vers le futur (t >= 0) : boîte fermée exacte (M_* + M_gaz + M_remnants = constante)
        const double dtYr = kDtGa * 1.0e9;
        for (size_t i = idx0 + 1; i < n; ++i) {
            GalacticBudgetState prev = table_[i - 1];
            GalacticBudgetState cur = prev;
            cur.tGa = kTMinGa + static_cast<double>(i) * kDtGa;

            const double sf = starburstAt(0.5 * (prev.tGa + cur.tGa));
            const double sfr = kSfr0 * std::pow(std::max(prev.mGasSun / kMGas0, 0.0), 1.4) * sf;
            // Limite de stabilité : on ne consomme pas plus de 35 % du gaz restant par pas de 10 Ma
            const double dmForm = std::min(sfr * dtYr, prev.mGasSun * 0.35 / (1.0 - kRecycleR));
            const double dmNet = (1.0 - kRecycleR) * dmForm;           // retiré du gaz
            const double dmRemNew = 0.14 * dmNet;                      // WD + NS + BH issus de cette génération
            const double dmCompactNew = 0.025 * dmNet;                 // part NS + BH (étoiles > 8 M☉)
            const double dmStarNew = dmNet - dmRemNew;

            // Mort passive lente de la population existante (étoiles de masse intermédiaire -> WD + gaz)
            const double dmDie = prev.mStarSun * 0.004 * kDtGa;
            const double dmDieRem = 0.45 * dmDie;
            const double dmDieGas = dmDie - dmDieRem;

            cur.mGasSun = std::max(prev.mGasSun - dmNet + dmDieGas, 1.0e7);
            cur.mStarSun = std::max(prev.mStarSun + dmStarNew - dmDie, 0.0);
            cur.mRemnantsSun = prev.mRemnantsSun + dmRemNew + dmDieRem;
            cur.mCompactSun = prev.mCompactSun + dmCompactNew;

            // Conservation stricte des baryons au bit près
            const double err = (cur.mStarSun + cur.mGasSun + cur.mRemnantsSun) - s0.mBaryonTotalSun;
            cur.mGasSun = std::max(cur.mGasSun - err, 1.0e6);

            // Enrichissement chimique (Tinsley 1980 : dZ = y_Z * dmNet / M_gaz)
            const double dZ = kYieldZsun * dmNet / std::max(prev.mGasSun, 2.0e8);
            cur.zOverZsun = std::min(prev.zOverZsun + dZ, 4.5);

            updateRates(cur);
            cur.snCumulSinceNow = prev.snCumulSinceNow + 0.5 * (prev.snRateCentury + cur.snRateCentury) * (dtYr / 100.0);
            table_[i] = cur;
        }

        // 2) Reconstruction du passé (t < 0, de 0 à -13,2 Ga) : histoire de formation stellaire cosmique
        //    (pic de formation vers z ~ 1,5 / t ≈ -9 Ga, Snaith et al. 2015 / Madau & Dickinson 2014).
        for (size_t i = idx0; i > 0; --i) {
            const GalacticBudgetState& nxt = table_[i];
            GalacticBudgetState cur = nxt;
            cur.tGa = kTMinGa + static_cast<double>(i - 1) * kDtGa;
            const double ageUniv = std::clamp(cur.tGa + 13.8, 0.4, 13.8);
            const double fracForm = std::clamp(std::pow(ageUniv / 13.8, 1.35), 0.01, 1.0);
            cur.mStarSun = kMStar0 * fracForm;
            cur.mRemnantsSun = kMRem0 * std::pow(fracForm, 1.15);
            cur.mCompactSun = kMCompact0 * std::pow(fracForm, 1.05);
            // Gaz plus abondant dans le passé (pic vers t ≈ -9 Ga : ~2,4x le réservoir actuel)
            const double gasPeak = 1.0 + 1.45 * std::exp(-0.5 * std::pow((cur.tGa + 8.8) / 4.2, 2.0));
            const double earlyRise = std::clamp(ageUniv / 1.5, 0.15, 1.0);
            cur.mGasSun = kMGas0 * gasPeak * earlyRise;
            cur.zOverZsun = std::clamp(0.08 + 0.92 * std::pow(fracForm, 0.85), 0.05, 1.0);
            updateRates(cur);
            cur.snCumulSinceNow = nxt.snCumulSinceNow - 0.5 * (cur.snRateCentury + nxt.snRateCentury) * (dtYr / 100.0);
            table_[i - 1] = cur;
        }
    }
};

// ---------------------------------------------------------------- Physique d'une supernova & rémanent
struct SupernovaEvent {
    Vec3 posLy{0.0, 0.0, 0.0};   // position héliocentrique écliptique J2000 (al)
    double tExplosionYears = 0.0;
    double ageYears = 0.0;
    double absMagV = 99.0;       // magnitude absolue V (99 si éteinte en flash)
    double radiusPc = 0.0;       // rayon du rémanent en parsecs
    bool isIa = false;           // false = effondrement de cœur (II/Ib/Ic), true = Type Ia
    uint32_t seed = 0;
};

// Courbe de lumière physique M_V(ageYears) :
// - Type Ia : montée 18 j -> pic M_V = -19,3 -> déclin Phillips (+0,068 mag/j) -> queue 56Co (+0,0145 mag/j).
// - Type II : montée 6 j -> plateau M_V = -17,2 (100 j) -> chute 2,0 mag (20 j) -> queue 56Co (+0,0098 mag/j).
inline double supernovaAbsMagV(bool isIa, double ageYears) {
    if (ageYears < 0.0) return 99.0;
    const double days = ageYears * 365.25;
    if (isIa) {
        if (days < 18.0) {
            const double u = std::clamp(days / 18.0, 0.0, 1.0);
            const double s = u * u * (3.0 - 2.0 * u);
            return -15.5 + (-19.3 - (-15.5)) * s;
        }
        if (days < 55.0) return -19.3 + 0.068 * (days - 18.0);
        const double mv = -19.3 + 0.068 * 37.0 + 0.0145 * (days - 55.0);
        return mv < 25.0 ? mv : 99.0;
    }
    // Type II / Ib / Ic (plateau Anderson et al. 2014)
    if (days < 6.0) {
        const double u = std::clamp(days / 6.0, 0.0, 1.0);
        return -13.0 + (-17.2 - (-13.0)) * (u * (2.0 - u));
    }
    if (days < 100.0) return -17.2 + 0.004 * (days - 6.0);
    if (days < 120.0) return -16.824 + 2.0 * (days - 100.0) / 20.0;
    const double mv = -14.824 + 0.0098 * (days - 120.0);
    return mv < 25.0 ? mv : 99.0;
}

// Rayon du rémanent (pc) : phase libre -> Sedov-Taylor R = 1,15 (E0 t^2 / rho)^0,2 -> snowplow radiatif (Cioffi et al. 1988).
inline double supernovaRemnantRadiusPc(double ageYears, bool isIa = false, double nIsmCm3 = 1.0, double e51 = 1.0) {
    if (!(ageYears > 0.0)) return 0.0;
    const double tSec = ageYears * sn_detail::kYearSec;
    const double eErg = e51 * 1.0e51;
    const double mEjSun = isIa ? 1.4 : 8.0;
    const double vEjCms = std::sqrt(10.0 * eErg / (3.0 * mEjSun * sn_detail::kMsunG));
    const double rho = std::max(nIsmCm3, 0.05) * 1.4 * sn_detail::kMhG;
    const double rFreePc = (vEjCms * tSec) / sn_detail::kPcToCm;
    const double rSedovPc = 1.15 * std::pow(eErg * tSec * tSec / rho, 0.2) / sn_detail::kPcToCm;
    // Temps de transition radiative (Pressure-Driven Snowplow, Cioffi et al. 1988)
    const double tPdsYr = 1.33e4 * std::pow(e51, 3.0 / 14.0) * std::pow(std::max(nIsmCm3, 0.05), -4.0 / 7.0);
    double rPc = std::min(rFreePc, rSedovPc);
    if (ageYears > tPdsYr) {
        const double tPdsSec = tPdsYr * sn_detail::kYearSec;
        const double rPdsPc = 1.15 * std::pow(eErg * tPdsSec * tPdsSec / rho, 0.2) / sn_detail::kPcToCm;
        rPc = rPdsPc * std::pow(ageYears / tPdsYr, 0.30);
    }
    return rPc;
}

// Générateur déterministe (100 % CPU) du flux de Poisson de supernovas actives autour de `years`.
class SupernovaModel {
public:
    static constexpr double kSliceYears = 100.0;        // tranches de 1 siècle
    static constexpr double kMaxAgeYears = 30000.0;     // 30 ka : durée de visibilité du rémanent
    static constexpr uint64_t kBaseSeed = 0x534E32303236ull;

    BilanGalactique budget;

    // Remplit `out` avec toutes les supernovas actives (age ∈ [0, kMaxAgeYears]) à la date `years` depuis J2000.
    void activeAt(double years, std::vector<SupernovaEvent>& out, size_t maxCount = 2048) const {
        out.clear();
        const int64_t sEnd = static_cast<int64_t>(std::floor(years / kSliceYears));
        const int64_t sStart = static_cast<int64_t>(std::floor((years - kMaxAgeYears) / kSliceYears));
        const double tGa = years * 1e-9;

        for (int64_t s = sEnd; s >= sStart; --s) {
            const double tSlice = static_cast<double>(s) * kSliceYears;
            const GalacticBudgetState st = budget.evaluate(tSlice);
            const double lambda = st.snRateCentury;
            if (!(lambda > 1e-5)) continue;

            uint64_t rng = sn_detail::splitmix64(kBaseSeed ^ static_cast<uint64_t>(s) * 0x9e3779b97f4a7c15ull);
            const int count = sn_detail::randPoisson(lambda, rng);
            const double pIa = st.snRateCentury > 0.0 ? (st.snRateIaCentury / st.snRateCentury) : 0.22;

            for (int j = 0; j < count; ++j) {
                const double tExp = tSlice + sn_detail::rand01(rng) * kSliceYears;
                const double age = years - tExp;
                // Tirer tous les paramètres même si hors fenêtre pour garder un flux strictement déterministe par événement
                const bool isIa = sn_detail::rand01(rng) < pIa;
                const double uArm = sn_detail::rand01(rng);
                const double uR = sn_detail::rand01(rng);
                const double uR2 = sn_detail::rand01(rng);
                const double uAz = sn_detail::rand01(rng);
                const double nOff = sn_detail::randNormal(rng);
                const double uZ = sn_detail::rand01(rng);
                const uint32_t evSeed = static_cast<uint32_t>(sn_detail::splitmix64(rng));

                if (age < 0.0 || age > kMaxAgeYears) continue;
                if (out.size() >= maxCount) return;

                double gx = 0.0, gy = 0.0, gz = 0.0;
                if (!isIa) {
                    // Effondrement de cœur : bras spiraux Reid 2019 + éperons + disque mince jeune (hz = 70 pc)
                    int armIdx = 0;
                    double accW = 0.0;
                    for (int a = 0; a < 5; ++a) {
                        accW += sn_detail::kArms[a].weight;
                        if (uArm <= accW) { armIdx = a; break; }
                    }
                    const sn_detail::SpiralArmRef& arm = sn_detail::kArms[armIdx];
                    const double betaDeg = -80.0 + uAz * 320.0;
                    const double dBetaRad = (betaDeg - arm.betaKinkDeg) * sn_detail::kPi / 180.0;
                    const double tanP = std::tan(arm.pitchDeg * sn_detail::kPi / 180.0);
                    double rKpc = arm.rKinkKpc * std::exp(-dBetaRad * tanP);
                    rKpc = std::clamp(rKpc, 2.2, 13.5);
                    // Modulation éperon / largeur de bras
                    const double rFinal = std::max(0.4, rKpc + nOff * arm.widthKpc * 1.4);
                    const double theta = (180.0 - betaDeg) * sn_detail::kPi / 180.0;
                    // Rotation différentielle douce si tGa != 0 (courbe plate ~232 km/s)
                    const double omega = (sn_detail::kV0Kms / std::max(rFinal, 1.5)) * sn_detail::kKmsKpcToRadGa;
                    const double phi = theta - omega * tGa;
                    gx = rFinal * std::cos(phi);
                    gy = rFinal * std::sin(phi);
                    const double sgn = uZ < 0.5 ? -1.0 : 1.0;
                    gz = sgn * (-0.07 * std::log(std::max(2.0 * std::fabs(uZ - 0.5), 1e-6)));
                } else {
                    // Type Ia : 25 % bulbe central, 75 % disque exponentiel (Rd = 2,6 kpc, hz = 300 pc)
                    if (uArm < 0.25) {
                        const double rB = std::min(0.7 * std::sqrt(uR) / std::max(1.0 - std::sqrt(uR), 0.12), 2.5);
                        const double cz = 2.0 * uZ - 1.0;
                        const double sz = std::sqrt(std::max(0.0, 1.0 - cz * cz));
                        const double ph = 2.0 * sn_detail::kPi * uAz;
                        gx = rB * sz * std::cos(ph);
                        gy = rB * sz * std::sin(ph);
                        gz = 0.65 * rB * cz;
                    } else {
                        const double rD = std::clamp(-2.6 * std::log(std::max(uR * uR2, 1e-8)), 0.3, 14.5);
                        const double omega = (sn_detail::kV0Kms / std::max(rD, 1.5)) * sn_detail::kKmsKpcToRadGa;
                        const double ph = 2.0 * sn_detail::kPi * uAz - omega * tGa;
                        gx = rD * std::cos(ph);
                        gy = rD * std::sin(ph);
                        const double sgn = uZ < 0.5 ? -1.0 : 1.0;
                        gz = sgn * (-0.30 * std::log(std::max(2.0 * std::fabs(uZ - 0.5), 1e-6)));
                    }
                }

                SupernovaEvent ev;
                ev.posLy = sn_detail::galToEclHelioLy(gx, gy, gz);
                ev.tExplosionYears = tExp;
                ev.ageYears = age;
                ev.absMagV = supernovaAbsMagV(isIa, age);
                ev.radiusPc = supernovaRemnantRadiusPc(age, isIa);
                ev.isIa = isIa;
                ev.seed = evSeed;
                out.push_back(ev);
            }
        }
    }
};

#ifndef UNIVERS_SANS_VULKAN

// Sommet partagé entre SupernovaGalaxyRenderer (kind 0/1) et NurseryRenderer (kind 2/3).
struct SupernovaGpuVertex {
    float x, y, z, radiusLy;
    float absMagV, ageParam, kind, seed;
};
static_assert(sizeof(SupernovaGpuVertex) == 32, "SupernovaGpuVertex : 32 octets");

class SupernovaGalaxyRenderer {
public:
    static constexpr uint32_t kMaxVerts = 2048;
    bool ready = false;
    uint32_t activeCount = 0;
    SupernovaModel model;

    bool create(const Gpu& g, VkFormat hdrFormat) {
        for (int r = 0; r < kRing; ++r) {
            vb_[r] = createBuffer(g, static_cast<VkDeviceSize>(kMaxVerts) * sizeof(SupernovaGpuVertex),
                                  VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
                                  VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
            check(vkMapMemory(g.dev, vb_[r].mem, 0, VK_WHOLE_SIZE, 0, &mapped_[r]), "supernovas : tampon");
        }
        const VkPushConstantRange pcr{VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(Push)};
        VkPipelineLayoutCreateInfo li{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        li.pushConstantRangeCount = 1;
        li.pPushConstantRanges = &pcr;
        check(vkCreatePipelineLayout(g.dev, &li, nullptr, &layout_), "supernovas : agencement");

        vs_ = shader(g, "supernovas.vert.spv");
        fs_ = shader(g, "supernovas.frag.spv");
        VkPipelineShaderStageCreateInfo stages[2] = {
            {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO},
            {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO},
        };
        stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;   stages[0].module = vs_; stages[0].pName = "main";
        stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT; stages[1].module = fs_; stages[1].pName = "main";

        const VkVertexInputBindingDescription bind{0, sizeof(SupernovaGpuVertex), VK_VERTEX_INPUT_RATE_VERTEX};
        const VkVertexInputAttributeDescription attrs[2] = {
            {0, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 0},
            {1, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 16},
        };
        VkPipelineVertexInputStateCreateInfo vin{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
        vin.vertexBindingDescriptionCount = 1; vin.pVertexBindingDescriptions = &bind;
        vin.vertexAttributeDescriptionCount = 2; vin.pVertexAttributeDescriptions = attrs;

        VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
        ia.topology = VK_PRIMITIVE_TOPOLOGY_POINT_LIST;
        VkPipelineViewportStateCreateInfo vps{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
        vps.viewportCount = 1; vps.scissorCount = 1;
        const VkDynamicState dyn[2] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
        VkPipelineDynamicStateCreateInfo ds{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
        ds.dynamicStateCount = 2; ds.pDynamicStates = dyn;

        VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
        rs.polygonMode = VK_POLYGON_MODE_FILL; rs.cullMode = VK_CULL_MODE_NONE; rs.lineWidth = 1.0f;
        VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
        ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;

        VkPipelineColorBlendAttachmentState att{};
        att.blendEnable = VK_TRUE;
        att.srcColorBlendFactor = VK_BLEND_FACTOR_ONE;
        att.dstColorBlendFactor = VK_BLEND_FACTOR_ONE;
        att.colorBlendOp = VK_BLEND_OP_ADD;
        att.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
        att.dstAlphaBlendFactor = VK_BLEND_FACTOR_ZERO;
        att.alphaBlendOp = VK_BLEND_OP_ADD;
        att.colorWriteMask = 0xF;
        VkPipelineColorBlendStateCreateInfo cb{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
        cb.attachmentCount = 1; cb.pAttachments = &att;

        VkPipelineRenderingCreateInfo rci{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
        rci.colorAttachmentCount = 1; rci.pColorAttachmentFormats = &hdrFormat;
        VkGraphicsPipelineCreateInfo pci{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO, &rci};
        pci.stageCount = 2; pci.pStages = stages;
        pci.pVertexInputState = &vin; pci.pInputAssemblyState = &ia;
        pci.pViewportState = &vps; pci.pRasterizationState = &rs;
        pci.pMultisampleState = &ms; pci.pColorBlendState = &cb;
        pci.pDynamicState = &ds; pci.layout = layout_;
        check(vkCreateGraphicsPipelines(g.dev, VK_NULL_HANDLE, 1, &pci, nullptr, &pipeline_), "supernovas : pipeline");
        ready = true;
        return true;
    }

    void update(double years) {
        if (!ready) return;
        if (hasLast_ && std::fabs(years - lastYears_) < 1e-4) return;
        ring_ = (ring_ + 1) % kRing;
        model.activeAt(years, events_, kMaxVerts);
        auto* dst = static_cast<SupernovaGpuVertex*>(mapped_[ring_]);
        uint32_t n = 0;
        for (const SupernovaEvent& ev : events_) {
            if (n >= kMaxVerts) break;
            dst[n++] = {
                static_cast<float>(ev.posLy.x),
                static_cast<float>(ev.posLy.y),
                static_cast<float>(ev.posLy.z),
                static_cast<float>(ev.radiusPc * sn_detail::kPcToLy),
                static_cast<float>(ev.absMagV),
                static_cast<float>(ev.ageYears),
                ev.isIa ? 1.0f : 0.0f,
                static_cast<float>(ev.seed & 0xFFFFu),
            };
        }
        activeCount = n;
        lastYears_ = years;
        hasLast_ = true;
    }

    void draw(VkCommandBuffer cmd, const Camera& cam, uint32_t width, uint32_t height, float exposure, float fade = 1.0f) const {
        if (!ready || activeCount == 0 || exposure <= 0.0f || fade <= 0.002f) return;
        const VkViewport vp{0, 0, static_cast<float>(width), static_cast<float>(height), 0, 1};
        const VkRect2D sc{{0, 0}, {width, height}};
        vkCmdSetViewport(cmd, 0, 1, &vp);
        vkCmdSetScissor(cmd, 0, 1, &sc);
        Push pc{};
        const auto m = cam.viewProj();
        std::memcpy(pc.viewProj, m.data(), sizeof(pc.viewProj));
        pc.cam[0] = static_cast<float>(cam.pos.x);
        pc.cam[1] = static_cast<float>(cam.pos.y);
        pc.cam[2] = static_cast<float>(cam.pos.z);
        pc.cam[3] = fade;
        pc.par[0] = exposure;
        pc.par[1] = static_cast<float>(height);
        pc.par[2] = static_cast<float>(height / (2.0 * cam.tanHalf));
        pc.par[3] = 0.0f;
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline_);
        vkCmdPushConstants(cmd, layout_, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(pc), &pc);
        const VkDeviceSize off = 0;
        vkCmdBindVertexBuffers(cmd, 0, 1, &vb_[ring_].buf, &off);
        vkCmdDraw(cmd, activeCount, 1, 0, 0);
    }

    void release(const Gpu& g) {
        if (!ready) return;
        for (int r = 0; r < kRing; ++r) {
            vkUnmapMemory(g.dev, vb_[r].mem);
            destroy(g, vb_[r]);
        }
        vkDestroyPipeline(g.dev, pipeline_, nullptr);
        vkDestroyPipelineLayout(g.dev, layout_, nullptr);
        vkDestroyShaderModule(g.dev, vs_, nullptr);
        vkDestroyShaderModule(g.dev, fs_, nullptr);
        ready = false;
    }

private:
    static constexpr int kRing = 3;
    struct Push { float viewProj[16]; float cam[4]; float par[4]; };
    Buffer vb_[kRing];
    void* mapped_[kRing] = {};
    int ring_ = 0;
    double lastYears_ = 0.0;
    bool hasLast_ = false;
    std::vector<SupernovaEvent> events_;
    VkPipelineLayout layout_{};
    VkPipeline pipeline_{};
    VkShaderModule vs_{}, fs_{};
};

#endif  // UNIVERS_SANS_VULKAN

}  // namespace univers
