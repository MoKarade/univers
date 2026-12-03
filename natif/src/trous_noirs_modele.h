// Appli PC « Univers » : estimation astrophysique des trous noirs supermassifs (SMBH) par relations d'échelle publiées
// pour les galaxies sans mesure dynamique directe, avec politique stricte de fraction d'occupation.
//
// Règle de vérité :
//   - Niveau 1 (BhOrigin::Measured)   : masses dynamiques publiées (trous_noirs.tsv : GRAVITY 2022, EHT 2019,
//                                       van den Bosch 2016, Mehrgan et al. 2019, Nightingale et al. 2023).
//   - Bornes supérieures (UpperLimit) : aucun SMBH détecté (M33 < 1 500 M☉ Gebhardt 2001 ; M110 < 2,2×10⁴ M☉
//                                       Valluri 2005 ; NGC 4244, NGC 4435, NGC 1428, Henize 2-10) -> jamais d'anneau ni de lentille.
//   - Niveau 2 (BhOrigin::Estimated)  : relation M_BH-sigma depuis la dispersion centrale HyperLEDA (Makarov et al. 2014) :
//       * E/S0 (T <= -0,5)   : Kormendy & Ho 2013 (ARA&A 51, 511, éq. 7), log M = 8,490 + 4,377 log(sigma/200), +-0,30 dex.
//       * Spirales (T > -0,5): Greene, Strader & Ho 2020 (ARA&A 58, 257, Table 9), log M = 7,97 + 4,06 log(sigma/200), +-0,50 dex.
//   - Niveau 3 (BhOrigin::Estimated)  : magnitude totale 2MASS K (HyperLEDA) -> M_* (Willmer 2018 M_K,sun = 3,27 ;
//                                       McGaugh & Schombert 2014 M/L_K = 0,60) + Kormendy & Ho 2013 (L_K,bulbe) / Greene et al. 2020 (M_*).
//   - Niveau 4 (BhOrigin::Estimated)  : à la volée sur les 532 427 galaxies de galaxies_formes.bin :
//       * SGA-2020 (r, g-r mesurés) : Bell et al. 2003 / Zibetti et al. 2009 (Chabrier) + Greene, Strader & Ho 2020.
//       * HyperLEDA seul (sans mag r mesurée) : rayon physique R_25 = 0,5 D_25 d_A(z) (relation taille-masse calibrée sur
//         274 755 galaxies SGA, cohérente Shen et al. 2003 / Lange et al. 2015, évitant le biais -1,6 dex de r apparente).
//   - Politique d'occupation (Greene, Strader & Ho 2020 Fig. 5 ; Gallo & Sesana 2019) :
//       * M_* >= 10^9.5 M_sun (ou AGN confirmé S/L/Q) : occupation ~90-100 % -> Estimated.
//       * 10^9 <= M_* < 10^9.5 M_sun : Estimated avec avertissement d'occupation partielle (~50-80 %).
//       * M_* < 10^9 M_sun ou naine/irrégulière sans bulbe (T >= 8 hors AGN) : BhOrigin::None (aucun SMBH inventé).
//
// Pur C++20 sans dépendance Vulkan (testable directement sur CPU par essai_smbh_modele.cpp).
#pragma once
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <set>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "deviation.h"

namespace univers {

enum class BhOrigin : uint8_t {
    None = 0,
    Measured = 1,
    UpperLimit = 2,
    Estimated = 3,
};

struct SmbhEstimate {
    BhOrigin origin = BhOrigin::None;
    double logMass = 0.0;        // log10(M_BH / M_sun)
    double errDex = 0.5;         // incertitude 1-sigma typique (dex)
    double occupation = 0.0;     // fraction d'occupation estimée dans [0, 1]
    std::string method;
    std::string source;
    std::string label;

    bool hasActiveHole() const {
        return (origin == BhOrigin::Measured || origin == BhOrigin::Estimated) && logMass > 2.0;
    }
    double massSun() const { return hasActiveHole() ? std::pow(10.0, logMass) : 0.0; }
    double rsLy() const { return hasActiveHole() ? schwarzschildRadiusLy(massSun()) : 0.0; }
};

namespace smbh_detail {

inline std::string fmtFr(double val, int decimals = 1) {
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%.*f", decimals, val);
    std::string s(buf);
    for (char& ch : s)
        if (ch == '.') ch = ',';
    return s;
}

inline std::string formatMassFr(double massSun) {
    if (!(massSun > 0.0)) return "0";
    if (massSun >= 1.0e9) return fmtFr(massSun / 1.0e9, massSun >= 1.0e10 ? 1 : 2) + " milliards de";
    if (massSun >= 1.0e6) return fmtFr(massSun / 1.0e6, massSun >= 1.0e7 ? 1 : 2) + " millions de";
    if (massSun >= 1.0e3) return fmtFr(massSun / 1.0e3, 1) + " mille";
    return fmtFr(massSun, 0);
}

inline std::string formatDistShortFr(double ly) {
    constexpr double kAuInLy = 1.495978707e11 / 9.4607304725808e15;
    constexpr double kKmInLy = 9.4607304725808e12;
    if (ly >= 1.0) return fmtFr(ly, 2) + " al";
    const double au = ly / kAuInLy;
    if (au >= 0.05) return fmtFr(au, au >= 10.0 ? 1 : 2) + " UA";
    const double km = ly * kKmInLy;
    if (km >= 1.0e6) return fmtFr(km / 1.0e6, 2) + " millions de km";
    return fmtFr(km, 0) + " km";
}

inline std::string asciiLower(std::string_view in) {
    std::string out;
    out.reserve(in.size());
    for (size_t i = 0; i < in.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(in[i]);
        if (c < 0x80) {
            out.push_back(static_cast<char>(std::tolower(c)));
        } else if (c == 0xC3 && i + 1 < in.size()) {
            const unsigned char c2 = static_cast<unsigned char>(in[i + 1]);
            // Accents français courants UTF-8 (è, é, ê, ë, à, â, ô, û, ù, ç, î, ï)
            if (c2 == 0xA8 || c2 == 0xA9 || c2 == 0xAA || c2 == 0xAB || c2 == 0x88 || c2 == 0x89) out.push_back('e');
            else if (c2 == 0xA0 || c2 == 0xA2 || c2 == 0x80) out.push_back('a');
            else if (c2 == 0xB4 || c2 == 0x94) out.push_back('o');
            else if (c2 == 0xB9 || c2 == 0xBB) out.push_back('u');
            else if (c2 == 0xAE || c2 == 0xAF) out.push_back('i');
            else if (c2 == 0xA7) out.push_back('c');
            ++i;
        }
    }
    return out;
}

inline void fillLabel(SmbhEstimate& e) {
    if (!e.hasActiveHole()) {
        e.label.clear();
        return;
    }
    const std::string mTxt = formatMassFr(std::pow(10.0, e.logMass));
    if (e.origin == BhOrigin::Estimated) {
        e.label = "~" + mTxt + " M☉ (±" + fmtFr(e.errDex, 2) + " dex)";
    } else {
        e.label = mTxt + " M☉";
    }
}

// Applique la fraction d'occupation réelle (Greene, Strader & Ho 2020 Fig. 5 ; Gallo & Sesana 2019).
inline bool applyOccupationPolicy(SmbhEstimate& e, double logMstar, double morphT, bool isAgn) {
    if (isAgn) {
        e.origin = BhOrigin::Estimated;
        e.occupation = 1.0;
        return true;
    }
    const bool knownT = (morphT > -90.0 && morphT < 90.0);
    // Naines irrégulières / magellaniques sans bulbe (T >= 8 : Sdm/Sm/Irr) : aucun SMBH garanti
    if (knownT && morphT >= 8.0 && logMstar < 9.8) {
        e.origin = BhOrigin::None;
        e.occupation = 0.25;
        return false;
    }
    if (logMstar < 9.0) {
        e.origin = BhOrigin::None;
        e.occupation = 0.20;
        return false;
    }
    if (logMstar < 9.5) {
        e.origin = BhOrigin::Estimated;
        e.occupation = 0.65;
        return true;
    }
    e.origin = BhOrigin::Estimated;
    e.occupation = (logMstar >= 10.0) ? 0.98 : 0.90;
    return true;
}

}  // namespace smbh_detail

// Clés de catalogue robustes :
// - conserve les suffixes lettre (NGC4486A, NGC4486B, IC1101, UGC1234, PGC42407, M87, Mrk1216, ESO558-009, 3C120) ;
// - supprime les zéros de tête sur les numéros (NGC0224 -> NGC224, PGC000004 -> PGC4) ;
// - ajoute les alias célèbres (Centaurus A <-> NGC5128, Sombrero <-> M104/NGC4594, Andromède <-> M31/NGC224,
//   Triangle <-> M33/NGC598, Tourbillon <-> M51/NGC5194, Moulinet <-> M101/NGC5457, Cigare <-> M82/NGC3034,
//   Sculpteur <-> NGC253, Holmberg 15A <-> HOLM15A, Abell 1201 <-> ABELL1201, Circinus, Cygnus A).
inline std::set<std::string> smbhCatalogueKeys(const std::string& name) {
    std::set<std::string> out;
    const std::string pre[] = {"NGC", "IC", "UGC", "PGC", "MRK", "Mrk", "ESO", "ARP", "Arp", "M"};
    for (size_t i = 0; i < name.size(); ++i) {
        if (i > 0 && std::isalpha(static_cast<unsigned char>(name[i - 1]))) continue;
        for (const std::string& p : pre) {
            if (name.compare(i, p.size(), p) != 0) continue;
            size_t j = i + p.size();
            while (j < name.size() && name[j] == ' ') ++j;
            size_t k = j;
            while (k < name.size() && std::isdigit(static_cast<unsigned char>(name[k]))) ++k;
            if (k == j) continue;
            // Suffixe optionnel : lettre unique (NGC 4486A, NGC 4486B) ou tiret + chiffres (ESO 558-009)
            size_t end = k;
            std::string suffix;
            if (end < name.size() && std::isalpha(static_cast<unsigned char>(name[end]))) {
                // Ne pas absorber un mot complet (ex. « M87star »), accepter une seule lettre isolée (A..Z)
                if (end + 1 == name.size() || !std::isalnum(static_cast<unsigned char>(name[end + 1]))) {
                    suffix.push_back(static_cast<char>(std::toupper(static_cast<unsigned char>(name[end]))));
                    ++end;
                }
            } else if (p == "ESO" && end < name.size() && name[end] == '-') {
                size_t d2 = end + 1;
                while (d2 < name.size() && std::isdigit(static_cast<unsigned char>(name[d2]))) ++d2;
                if (d2 > end + 1) {
                    std::string part2 = name.substr(end + 1, d2 - (end + 1));
                    size_t z2 = 0;
                    while (z2 + 1 < part2.size() && part2[z2] == '0') ++z2;
                    suffix = "-" + part2.substr(z2);
                    end = d2;
                }
            }
            if (end == name.size() || !std::isalnum(static_cast<unsigned char>(name[end]))) {
                std::string upP = p;
                for (char& ch : upP) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
                std::string digits = name.substr(j, k - j);
                size_t z0 = 0;
                while (z0 + 1 < digits.size() && digits[z0] == '0') ++z0;
                const std::string key = upP + digits.substr(z0) + suffix;
                out.insert(key);
            }
            break;
        }
    }
    const std::string low = smbh_detail::asciiLower(name);
    if (low.find("centaurus a") != std::string::npos || out.count("NGC5128")) {
        out.insert("NGC5128");
        out.insert("CENTAURUSA");
    }
    if (low.find("sombrero") != std::string::npos || out.count("M104") || out.count("NGC4594")) {
        out.insert("M104");
        out.insert("NGC4594");
    }
    if (low.find("andromede") != std::string::npos || out.count("M31") || out.count("NGC224")) {
        out.insert("M31");
        out.insert("NGC224");
    }
    if (low.find("triangle") != std::string::npos || out.count("M33") || out.count("NGC598")) {
        out.insert("M33");
        out.insert("NGC598");
    }
    if (low.find("tourbillon") != std::string::npos || out.count("M51") || out.count("NGC5194")) {
        out.insert("M51");
        out.insert("NGC5194");
    }
    if (low.find("moulinet") != std::string::npos || low.find("moulins") != std::string::npos || out.count("M101") || out.count("NGC5457")) {
        out.insert("M101");
        out.insert("NGC5457");
    }
    if (low.find("cigare") != std::string::npos || out.count("M82") || out.count("NGC3034")) {
        out.insert("M82");
        out.insert("NGC3034");
    }
    if (low.find("galaxie du sculpteur") != std::string::npos || out.count("NGC253")) {
        out.insert("NGC253");
    }
    if (low.find("holmberg 15a") != std::string::npos || low.find("holm15a") != std::string::npos) {
        out.insert("HOLMBERG15A");
    }
    if (low.find("abell 1201") != std::string::npos || low.find("a1201") != std::string::npos) {
        out.insert("ABELL1201BCG");
    }
    if (low.find("circinus") != std::string::npos) out.insert("CIRCINUS");
    if (low.find("cygnus a") != std::string::npos || low.find("cygnusa") != std::string::npos) out.insert("CYGNUSA");
    if (low.find("henize") != std::string::npos) out.insert("HENIZE2-10");
    return out;
}

// ---------------------------------------------------------------- Niveau 2 : relation M_BH - sigma
// E/S0 (T <= -0,5)     : Kormendy & Ho 2013 (ARA&A 51, 511, éq. 7) : log(M/M_sun) = 8,490 + 4,377 log10(sigma / 200)
// Spirales (T > -0,5)  : Greene, Strader & Ho 2020 (ARA&A 58, 257, Table 9) : log(M/M_sun) = 7,97 + 4,06 log10(sigma / 200)
inline SmbhEstimate estimateSmbhFromSigma(double sigmaKms, double morphT, bool isAgn) {
    SmbhEstimate e;
    if (!(std::isfinite(sigmaKms) && sigmaKms >= 20.0 && sigmaKms <= 650.0)) return e;
    const bool knownT = (morphT > -90.0 && morphT < 90.0);
    // Faible dispersion (< 45 km/s) sans noyau actif -> naine / sans bulbe (ex. M33 ~24 km/s) : aucun SMBH garanti
    if (!isAgn && (sigmaKms < 45.0 || (knownT && morphT >= 8.0 && sigmaKms < 60.0))) {
        e.origin = BhOrigin::None;
        e.occupation = 0.25;
        return e;
    }
    const bool isEarly = knownT && morphT <= -0.5;
    const double lsig = std::log10(sigmaKms / 200.0);
    if (isEarly) {
        e.logMass = std::clamp(8.490 + 4.377 * lsig, 4.5, 10.8);
        e.errDex = 0.30;
        e.method = "estimation M–σ (dispersion centrale " + smbh_detail::fmtFr(sigmaKms, 0) + " km/s)";
        e.source = "Kormendy & Ho 2013 (ARA&A 51, 511, éq. 7) ; σ HyperLEDA (Makarov et al. 2014)";
    } else {
        e.logMass = std::clamp(7.97 + 4.06 * lsig, 4.5, 10.6);
        e.errDex = 0.50;
        e.method = "estimation M–σ spirale (dispersion centrale " + smbh_detail::fmtFr(sigmaKms, 0) + " km/s)";
        e.source = "Greene, Strader & Ho 2020 (ARA&A 58, 257) ; σ HyperLEDA (Makarov et al. 2014)";
    }
    e.origin = BhOrigin::Estimated;
    e.occupation = isAgn ? 1.0 : (sigmaKms >= 70.0 ? 0.96 : 0.70);
    smbh_detail::fillLabel(e);
    return e;
}

// ---------------------------------------------------------------- Niveau 3 : magnitude totale 2MASS K (HyperLEDA)
// M_K,sun = 3,27 (Vega, Willmer 2018 ApJS 236, 47) ; M/L_K = 0,60 (McGaugh & Schombert 2014 AJ 148, 77).
// E/S0     : Kormendy & Ho 2013 (éq. 2, L_K,bulbe) : log M = 8,735 + 1,21 * (log L_K,bulbe - 11)
// Spirales : Greene, Strader & Ho 2020 (Table 9, spirales) : log M = 6,70 + 1,61 * log(M_* / 3e10)
inline SmbhEstimate estimateSmbhFromK(double magK, double distMpc, double morphT, bool isAgn) {
    SmbhEstimate e;
    if (!(std::isfinite(magK) && magK > 0.0 && magK < 25.0 && std::isfinite(distMpc) && distMpc > 0.01)) return e;
    const double dPc = distMpc * 1.0e6;
    const double absK = magK - 5.0 * (std::log10(dPc) - 1.0);
    const double logLk = 0.4 * (3.27 - absK);
    const double logMstar = logLk + std::log10(0.60);
    if (!smbh_detail::applyOccupationPolicy(e, logMstar, morphT, isAgn)) return e;

    const bool knownT = (morphT > -90.0 && morphT < 90.0);
    const bool isEarly = knownT && morphT <= -0.5;
    if (isEarly) {
        const double bt = (morphT <= -3.5) ? 1.0 : 0.60;
        const double logLkBulge = logLk + std::log10(bt);
        e.logMass = std::clamp(8.735 + 1.21 * (logLkBulge - 11.0), 4.5, 10.7);
        e.errDex = 0.50;
        e.method = "estimation M–L_K,bulbe (2MASS K)";
        e.source = "Kormendy & Ho 2013 (ARA&A 51, 511, éq. 2) ; K HyperLEDA/2MASS";
    } else {
        e.logMass = std::clamp(6.70 + 1.61 * (logMstar - std::log10(3.0e10)), 4.5, 10.4);
        e.errDex = 0.65;
        e.method = "estimation M–M* (2MASS K)";
        e.source = "Greene, Strader & Ho 2020 (ARA&A 58, 257) ; M/L_K McGaugh & Schombert 2014";
    }
    smbh_detail::fillLabel(e);
    return e;
}

// ---------------------------------------------------------------- Niveau 4 : à la volée sur galaxies_formes.bin (SGA / HyperLEDA)
// - hasSgaPhot == true  : photométrie r, g-r mesurée SGA-2020 -> Bell 2003 / Zibetti 2009 (Chabrier) + Greene et al. 2020
//                         (vérifié sur n=93 E/S0 de vdB16 : biais +0,01 dex, MAD = 0,62 dex).
// - hasSgaPhot == false : HyperLEDA sans mag r mesurée -> rayon physique R_25 = 0,5 D_25 d_A(z) -> relation taille-masse
//                         calibrée sur 274 755 galaxies SGA (rms 0,22-0,32 dex ; Shen 2003 / Lange 2015) + Greene et al. 2020,
//                         éliminant le biais de -1,6 dex de la magnitude apparente estimée par la taille angulaire.
inline SmbhEstimate estimateSmbhFromSga(double rMag, double gr, double distMpc, double z,
                                        double morphT, double diamArcmin, bool hasSgaPhot) {
    SmbhEstimate e;
    if (!(std::isfinite(distMpc) && distMpc > 0.01)) return e;
    const double zEff = (std::isfinite(z) && z > 0.0) ? z : 0.0;
    const double dL = distMpc * (1.0 + zEff);
    const double dA = distMpc / (1.0 + zEff);

    const bool knownT = (morphT > -90.0 && morphT < 90.0);
    const bool hasGr = (std::isfinite(gr) && gr > -1.0 && gr < 4.0);
    const double grEff = std::clamp(hasGr ? gr : (knownT && morphT <= -0.5 ? 0.78 : (knownT && morphT <= 3.0 ? 0.62 : 0.48)),
                                    0.15, 1.05);
    const bool isEarly = (knownT && morphT <= -0.5) || (!knownT && hasGr && grEff >= 0.72);

    double logMstar = 0.0;
    if (hasSgaPhot && std::isfinite(rMag) && rMag > 0.0 && rMag < 30.0) {
        const double kCorr = std::min(0.9 * zEff + 0.35 * zEff * zEff, 3.5);
        const double absR = rMag - 5.0 * (std::log10(dL * 1.0e6) - 1.0) - kCorr;
        const double logMl = -0.456 + 1.097 * grEff;
        logMstar = 0.4 * (4.65 - absR) + logMl;
    } else {
        if (!(std::isfinite(diamArcmin) && diamArcmin > 0.0)) return e;
        constexpr double kArcminRad = 2.908882086657216e-4;
        const double rKpc = 0.5 * diamArcmin * kArcminRad * (dA * 1000.0);
        if (!(rKpc > 0.05)) return e;
        const double lR = std::log10(rKpc / 10.0);
        if (knownT && morphT <= -0.5) logMstar = 10.01 + 2.12 * lR;
        else if (knownT) logMstar = 9.62 + 2.49 * lR;
        else logMstar = 9.71 + 2.40 * lR;
    }

    if (!smbh_detail::applyOccupationPolicy(e, logMstar, morphT, false)) return e;

    if (isEarly) {
        e.logMass = std::clamp(7.89 + 1.33 * (logMstar - std::log10(3.0e10)), 4.5, 10.6);
        e.errDex = hasSgaPhot ? 0.65 : 0.70;
    } else {
        e.logMass = std::clamp(6.70 + 1.61 * (logMstar - std::log10(3.0e10)), 4.5, 10.4);
        e.errDex = hasSgaPhot ? 0.75 : 0.80;
    }
    e.method = hasSgaPhot ? "estimation M–M* (photométrie r, g−r SGA-2020)" : "estimation M–M*(R_25 physique, HyperLEDA)";
    e.source = hasSgaPhot
        ? "Greene, Strader & Ho 2020 (ARA&A 58, 257) ; M/L Bell 2003 / Zibetti 2009"
        : "Greene, Strader & Ho 2020 (ARA&A 58, 257) ; taille-masse Shen 2003 / Lange 2015";
    smbh_detail::fillLabel(e);
    return e;
}

// Formate un texte français clair, sourcé et honnête pour la fiche et le panneau.
inline std::string formatSmbhText(const SmbhEstimate& e, double rsLy) {
    if (e.origin == BhOrigin::None) {
        return "Aucun trou noir supermassif garanti (galaxie naine ou sans bulbe ; occupation < 50 %, Greene et al. 2020)";
    }
    const double m = std::pow(10.0, e.logMass);
    const std::string mTxt = smbh_detail::formatMassFr(m);
    if (e.origin == BhOrigin::UpperLimit) {
        return "borne supérieure : moins de " + mTxt + " masses solaires — aucun trou noir supermassif détecté (" +
               e.method + " ; " + e.source + ")";
    }
    const double rPhoton = 0.5 * kShadowCritSchw * (rsLy > 0.0 ? rsLy : e.rsLy());
    if (e.origin == BhOrigin::Estimated) {
        std::string s = "~" + mTxt + " masses solaires (±" + smbh_detail::fmtFr(e.errDex, 2) + " dex ; " + e.method +
                        " ; " + e.source + " — modèle)";
        if (e.occupation > 0.0 && e.occupation < 0.85) {
            s += " ; occupation incertaine (~" + smbh_detail::fmtFr(e.occupation * 100.0, 0) + " %)";
        }
        s += " ; anneau de photons estimé à ~2,6 r_s (" + smbh_detail::formatDistShortFr(rPhoton) +
             "), Schwarzschild (spin non contraint)";
        return s;
    }
    return mTxt + " masses solaires (" + e.method + " ; " + e.source + ") ; anneau de photons à ~2,6 r_s (" +
           smbh_detail::formatDistShortFr(rPhoton) + ")";
}

// ---------------------------------------------------------------- Index rapide HyperLEDA (donnees/pc/fiches/galaxies_1_leda.tsv)
struct LedaSmbhEntry {
    float morphT = 99.0f;       // indice morphologique T (-5..10 ; 99 inconnu)
    float sigmaKms = -1.0f;     // dispersion centrale des vitesses (km/s)
    float magK = 99.0f;         // magnitude totale K (2MASS)
    float raDeg = 999.0f;
    float decDeg = 999.0f;
    bool isAgn = false;         // noyau actif S / L / Q
};

class LedaSmbhIndex {
public:
    bool load(const std::string& path) {
        entries_.clear();
        byName_.clear();
        byKey_.clear();
        std::ifstream f(path, std::ios::binary);
        if (!f) return false;
        f.seekg(0, std::ios::end);
        const std::streamoff sz = f.tellg();
        if (sz <= 0) return false;
        std::string buf(static_cast<size_t>(sz), '\0');
        f.seekg(0, std::ios::beg);
        f.read(buf.data(), sz);

        // Indices de champs par défaut (format fiches/galaxies_1_leda.tsv : clé puis 2 colonnes val/err par entête '@')
        int colT = 3, colAgn = 8, colRa = 9, colDec = 10, colSigma = 24, colK = 37;
        int headerIdx = 0;
        entries_.reserve(60000);

        const char* p = buf.data();
        const char* const end = p + buf.size();
        auto parseDouble = [](const char* a, const char* b, double& out) -> bool {
            while (a < b && (*a == ' ' || *a == '\t')) ++a;
            while (b > a && (b[-1] == ' ' || b[-1] == '\r')) --b;
            if (a >= b) return false;
            char tmp[64];
            const size_t n = std::min<size_t>(static_cast<size_t>(b - a), sizeof(tmp) - 1);
            for (size_t i = 0; i < n; ++i) tmp[i] = (a[i] == ',') ? '.' : a[i];
            tmp[n] = '\0';
            char* ep = nullptr;
            const double v = std::strtod(tmp, &ep);
            if (ep == tmp || !std::isfinite(v)) return false;
            out = v;
            return true;
        };

        while (p < end) {
            const char* nl = static_cast<const char*>(std::memchr(p, '\n', static_cast<size_t>(end - p)));
            const char* lineEnd = nl ? nl : end;
            const char* curEnd = (lineEnd > p && lineEnd[-1] == '\r') ? (lineEnd - 1) : lineEnd;
            if (p < curEnd) {
                if (*p == '#') {
                    // commentaire
                } else if (*p == '@' && p + 1 < curEnd && p[1] == '\t') {
                    const std::string_view sv(p, static_cast<size_t>(curEnd - p));
                    if (sv.find("Indice de type morphologique T") != std::string_view::npos) colT = headerIdx;
                    else if (sv.find("Noyau actif") != std::string_view::npos) colAgn = headerIdx;
                    else if (sv.find("Ascension droite") != std::string_view::npos) colRa = headerIdx;
                    else if (sv.find("clinaison") != std::string_view::npos) colDec = headerIdx;
                    else if (sv.find("Dispersion centrale des vitesses") != std::string_view::npos) colSigma = headerIdx;
                    else if (sv.find("Magnitude totale K") != std::string_view::npos) colK = headerIdx;
                    ++headerIdx;
                } else {
                    // Balayage rapide des champs tabulés : col 0 = nom, puis val(k) à l'index 1 + 2*k
                    const int maxField = std::max({colT, colAgn, colRa, colDec, colSigma, colK});
                    const int needCol = 1 + 2 * maxField;
                    const char* fldStart[128];
                    const char* fldEnd[128];
                    int nf = 0;
                    const char* q = p;
                    while (nf <= needCol && nf < 128) {
                        const char* tab = static_cast<const char*>(std::memchr(q, '\t', static_cast<size_t>(curEnd - q)));
                        fldStart[nf] = q;
                        fldEnd[nf] = tab ? tab : curEnd;
                        ++nf;
                        if (!tab) break;
                        q = tab + 1;
                    }
                    if (nf > 1 && fldEnd[0] > fldStart[0]) {
                        LedaSmbhEntry e;
                        double v = 0.0;
                        const int iT = 1 + 2 * colT;
                        const int iAgn = 1 + 2 * colAgn;
                        const int iRa = 1 + 2 * colRa;
                        const int iDec = 1 + 2 * colDec;
                        const int iSig = 1 + 2 * colSigma;
                        const int iK = 1 + 2 * colK;
                        if (iT < nf && parseDouble(fldStart[iT], fldEnd[iT], v)) e.morphT = static_cast<float>(v);
                        if (iSig < nf && parseDouble(fldStart[iSig], fldEnd[iSig], v)) e.sigmaKms = static_cast<float>(v);
                        if (iK < nf && parseDouble(fldStart[iK], fldEnd[iK], v)) e.magK = static_cast<float>(v);
                        if (iRa < nf && parseDouble(fldStart[iRa], fldEnd[iRa], v)) e.raDeg = static_cast<float>(v);
                        if (iDec < nf && parseDouble(fldStart[iDec], fldEnd[iDec], v)) e.decDeg = static_cast<float>(v);
                        if (iAgn < nf && fldEnd[iAgn] > fldStart[iAgn]) {
                            for (const char* c = fldStart[iAgn]; c < fldEnd[iAgn]; ++c) {
                                if (*c == 'S' || *c == 'L' || *c == 'Q') { e.isAgn = true; break; }
                            }
                        }
                        if (e.sigmaKms > 0.0f || e.magK < 50.0f) {
                            const uint32_t idx = static_cast<uint32_t>(entries_.size());
                            entries_.push_back(e);
                            std::string name(fldStart[0], static_cast<size_t>(fldEnd[0] - fldStart[0]));
                            byName_.try_emplace(name, idx);
                            for (const std::string& k : smbhCatalogueKeys(name)) byKey_.try_emplace(k, idx);
                        }
                    }
                }
            }
            p = nl ? (nl + 1) : end;
        }
        return !entries_.empty();
    }

    size_t size() const { return entries_.size(); }

    const LedaSmbhEntry* find(const std::string& name) const {
        if (const auto it = byName_.find(name); it != byName_.end()) return &entries_[it->second];
        for (const std::string& k : smbhCatalogueKeys(name)) {
            if (const auto it = byKey_.find(k); it != byKey_.end()) return &entries_[it->second];
        }
        return nullptr;
    }

    // Estime le SMBH d'une galaxie nommée à partir de HyperLEDA (priorité Niveau 2 M-sigma, puis Niveau 3 2MASS K).
    SmbhEstimate estimateFor(const std::string& name, double distMpc) const {
        const LedaSmbhEntry* r = find(name);
        if (!r) return {};
        if (r->sigmaKms >= 20.0f) {
            SmbhEstimate e = estimateSmbhFromSigma(r->sigmaKms, r->morphT, r->isAgn);
            if (e.origin != BhOrigin::None) return e;
            // Si sigma < 45 km/s sans AGN, ne pas outrepasser par K-band pour une petite naine
            if (r->sigmaKms < 45.0f && !r->isAgn) return e;
        }
        if (r->magK < 50.0f && distMpc > 0.01) {
            return estimateSmbhFromK(r->magK, distMpc, r->morphT, r->isAgn);
        }
        return {};
    }

private:
    std::vector<LedaSmbhEntry> entries_;
    std::unordered_map<std::string, uint32_t> byName_;
    std::unordered_map<std::string, uint32_t> byKey_;
};

}  // namespace univers
