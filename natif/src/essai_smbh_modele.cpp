// Contrôle CPU (100 % sans GPU) du modèle astrophysique SMBH (trous_noirs_modele.h), de l'appariement
// trous_noirs.tsv / HyperLEDA et de la cosmologie adaptative (cosmologie.h).
//
// Vérifie :
//   1. Clés de catalogue robustes (NGC4486A/B, Centaurus A, Sombrero, Holmberg 15A, Abell 1201 BCG).
//   2. Estimateurs calibrés : M-sigma (Kormendy & Ho 2013 / Greene et al. 2020), 2MASS K, SGA (r, g-r) et
//      HyperLEDA-only via rayon physique R_25 (sans biais -1,6 dex).
//   3. Politique stricte de fraction d'occupation : M_* < 10^9 M_sun et naines irrégulières -> BhOrigin::None ;
//      AGN confirmé dans une naine -> Estimated ; 10^9..10^9.5 M_sun -> occupation partielle explicite.
//   4. Formatage français sourcé (formatSmbhText) pour Mesuré / Estimé / Borne supérieure / Aucun.
//   5. Données réelles (si donnees/pc/ présent) : lecture trous_noirs.tsv (Holmberg 15A, Abell 1201 BCG, 0 doublon
//      prefere=1, bornes supérieures M33/M110) et LedaSmbhIndex sur fiches/galaxies_1_leda.tsv (M83, NGC 6946, etc.).
//   6. cosmologie.h : scaleFactorAt adaptatif (précision près du Big Bang z > 150, cohérence ageGyr, univers fermé Big Crunch).
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <set>
#include <sstream>
#include <string>
#include <unordered_map>

#include "cosmologie.h"
#include "trous_noirs_modele.h"

namespace {

int gFail = 0;

void check(bool cond, const char* msg) {
    if (!cond) {
        std::fprintf(stderr, "ECHEC : %s\n", msg);
        ++gFail;
    }
}

bool fileExists(const std::string& path) {
    std::ifstream f(path);
    return f.good();
}

}  // namespace

int main(int argc, char** argv) {
    using namespace univers;

    // 1. Clés de catalogue et alias célèbres
    {
        const auto k4486a = smbhCatalogueKeys("NGC 4486A");
        check(k4486a.count("NGC4486A") == 1, "smbhCatalogueKeys conserve le suffixe lettre NGC4486A");
        const auto k4486b = smbhCatalogueKeys("NGC 4486B");
        check(k4486b.count("NGC4486B") == 1, "smbhCatalogueKeys conserve le suffixe lettre NGC4486B");
        const auto kCenA = smbhCatalogueKeys("Centaurus A");
        check(kCenA.count("NGC5128") == 1, "alias Centaurus A -> NGC5128");
        const auto kSomb = smbhCatalogueKeys("Galaxie du Sombrero");
        check(kSomb.count("M104") == 1 && kSomb.count("NGC4594") == 1, "alias Sombrero -> M104 & NGC4594");
        const auto kHolm = smbhCatalogueKeys("Holmberg 15A (Abell 85 BCG)");
        check(kHolm.count("HOLMBERG15A") == 1, "alias Holmberg 15A");
        const auto kEso = smbhCatalogueKeys("ESO558-009");
        check(kEso.count("ESO558-9") == 1, "clé ESO558-009 normalisée");
    }

    // 2. Estimateur M-sigma (Niveau 2) : E/S0 Kormendy & Ho 2013 et spirale Greene et al. 2020
    {
        const SmbhEstimate eEll = estimateSmbhFromSigma(200.0, -5.0, false);
        check(eEll.origin == BhOrigin::Estimated, "M-sigma elliptique -> Estimated");
        check(std::fabs(eEll.logMass - 8.490) < 0.01, "Kormendy & Ho 2013 à sigma=200 km/s = 8.490");
        check(eEll.occupation >= 0.90, "occupation elliptique massive >= 90 %");

        const SmbhEstimate eSpi = estimateSmbhFromSigma(150.0, 3.0, false);
        check(eSpi.origin == BhOrigin::Estimated, "M-sigma spirale 150 km/s -> Estimated");
        check(eSpi.logMass > 7.1 && eSpi.logMass < 7.8, "M-sigma spirale 150 km/s ~ 10^7.46 M_sun");

        // Petite naine / galaxie sans bulbe type M33 (sigma = 24 km/s, T = 6, sans AGN) -> None
        const SmbhEstimate eM33Like = estimateSmbhFromSigma(24.0, 6.0, false);
        check(eM33Like.origin == BhOrigin::None, "sigma=24 km/s sans AGN -> BhOrigin::None (pas de faux SMBH)");

        // Galaxie naine avec AGN confirmé (type NGC 4395, sigma = 30 km/s, isAgn = true) -> Estimated
        const SmbhEstimate eAgnDwarf = estimateSmbhFromSigma(30.0, 8.0, true);
        check(eAgnDwarf.origin == BhOrigin::Estimated && eAgnDwarf.occupation >= 0.99, "AGN confirmé dans naine -> Estimated");
    }

    // 3. Estimateur 2MASS K (Niveau 3) et politique d'occupation
    {
        // Elliptique massive type M60 (K ~ 5.7 à 16.5 Mpc -> M_K ~ -25.4 -> L_K ~ 2.9e11 -> logM_BH ~ 9.3)
        const SmbhEstimate eK = estimateSmbhFromK(5.7, 16.5, -5.0, false);
        check(eK.origin == BhOrigin::Estimated, "2MASS K elliptique -> Estimated");
        check(eK.logMass > 8.8 && eK.logMass < 9.8, "2MASS K elliptique massive cohérente (10^9-10^9.6 M_sun)");

        // Spirale intermédiaire type M83 (K ~ 4.6 à 4.66 Mpc -> M_K ~ -23.7 -> M* ~ 3.7e10 -> logM_BH ~ 6.8)
        const SmbhEstimate eM83 = estimateSmbhFromK(4.6, 4.66, 5.0, false);
        check(eM83.origin == BhOrigin::Estimated, "2MASS K M83 -> Estimated");
        check(eM83.logMass > 6.2 && eM83.logMass < 7.5, "2MASS K M83 cohérente (~10^6.8 M_sun)");

        // Galaxie naine irrégulière < 10^9 M_sun (M_K ~ -17.5 -> L_K ~ 2e8 -> M* ~ 1.2e8) -> None
        const SmbhEstimate eDwarf = estimateSmbhFromK(11.0, 0.5, 9.0, false);
        check(eDwarf.origin == BhOrigin::None, "naine irrégulière M* < 10^9 M_sun -> BhOrigin::None");

        // Occupation partielle 10^9 <= M* < 10^9.5 M_sun (M_K ~ -20.5 -> logLk=9.51 -> logM*=9.29)
        const SmbhEstimate ePart = estimateSmbhFromK(10.5, 16.0, 5.0, false);
        check(ePart.origin == BhOrigin::Estimated && ePart.occupation < 0.85, "10^9..10^9.5 M_sun -> occupation partielle");
        const std::string txtPart = formatSmbhText(ePart, ePart.rsLy());
        check(txtPart.find("occupation incertaine") != std::string::npos, "texte indique l'occupation incertaine");
    }

    // 4. Estimateur SGA-2020 (r, g-r) & HyperLEDA-only (R_25 physique, sans biais -1,6 dex)
    {
        // Elliptique SGA typique à 100 Mpc (z=0.023, r=12.5, g-r=0.82, T=-5)
        const SmbhEstimate eSgaE = estimateSmbhFromSga(12.5, 0.82, 100.0, 0.023, -5.0, 1.8, true);
        check(eSgaE.origin == BhOrigin::Estimated, "SGA elliptique -> Estimated");
        check(eSgaE.logMass > 8.1 && eSgaE.logMass < 9.2, "SGA elliptique massive cohérente");

        // Spirale SGA typique à 50 Mpc (z=0.011, r=12.0, g-r=0.55, T=4)
        const SmbhEstimate eSgaS = estimateSmbhFromSga(12.0, 0.55, 50.0, 0.011, 4.0, 2.5, true);
        check(eSgaS.origin == BhOrigin::Estimated, "SGA spirale -> Estimated");
        check(eSgaS.logMass > 6.0 && eSgaS.logMass < 7.6, "SGA spirale cohérente");

        // HyperLEDA-only (hasSgaPhot = false) pour grande elliptique (ex. NGC 4889 : D25=2.9', d=102 Mpc -> R25=42 kpc)
        // Même si rec.r vaut 15.84 (biaisé), la voie R_25 physique doit donner logM_BH ~ 9.5-10.3 (pas 8.0 !)
        const SmbhEstimate eLedaGiant = estimateSmbhFromSga(15.84, 99.0, 102.0, 0.022, -4.0, 2.9, false);
        check(eLedaGiant.origin == BhOrigin::Estimated, "HyperLEDA-only géante -> Estimated");
        check(eLedaGiant.logMass >= 9.0 && eLedaGiant.logMass <= 10.6, "HyperLEDA-only via R_25 évite le biais -1.6 dex");

        // Petite naine HyperLEDA (R25 = 0.5 kpc, T = 10) -> None
        const SmbhEstimate eLedaDwarf = estimateSmbhFromSga(18.0, 99.0, 5.0, 0.0, 10.0, 0.7, false);
        check(eLedaDwarf.origin == BhOrigin::None, "HyperLEDA-only petite naine -> BhOrigin::None");
    }

    // 5. Contrôle sur les vrais fichiers donnees/pc/ s'ils sont présents
    std::string dataDir = argc >= 2 ? std::string(argv[1]) : std::string("donnees/pc");
    if (!fileExists(dataDir + "/trous_noirs.tsv") && fileExists("../donnees/pc/trous_noirs.tsv")) dataDir = "../donnees/pc";
    if (fileExists(dataDir + "/trous_noirs.tsv")) {
        std::ifstream f(dataDir + "/trous_noirs.tsv");
        std::string line;
        std::getline(f, line);
        std::unordered_map<std::string, int> prefCount;
        bool hasSgr = false, hasM87 = false, hasCenA = false, has4889 = false, hasHolm = false, hasA1201 = false;
        bool m33IsUl = false, m110IsUl = false;
        while (std::getline(f, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            std::vector<std::string> c;
            std::stringstream ss(line);
            for (std::string x; std::getline(ss, x, '\t');) c.push_back(x);
            if (c.size() < 18 || c[14] != "1") continue;
            prefCount[c[0]]++;
            if (c[0] == "Sagittarius A*") hasSgr = true;
            if (c[0] == "M87*") hasM87 = true;
            if (c[0].find("Centaurus A") != std::string::npos) hasCenA = true;
            if (c[0] == "NGC 4889") has4889 = true;
            if (c[0] == "Holmberg 15A") hasHolm = true;
            if (c[0] == "Abell 1201 BCG") hasA1201 = true;
            if (c[0] == "M33*" && c[9] == "1") m33IsUl = true;
            if (c[0] == "M110*" && c[9] == "1") m110IsUl = true;
        }
        int dups = 0;
        for (const auto& [nom, cnt] : prefCount)
            if (cnt > 1) ++dups;
        check(dups == 0, "trous_noirs.tsv : zéro doublon prefere=1");
        check(hasSgr && hasM87 && hasCenA && has4889 && hasHolm && hasA1201,
              "trous_noirs.tsv contient Sgr A*, M87*, Centaurus A, NGC 4889, Holmberg 15A, Abell 1201 BCG");
        check(m33IsUl && m110IsUl, "trous_noirs.tsv marque M33* et M110* en borne supérieure");
        std::printf("OK trous_noirs.tsv : %zu entrées prefere=1, 0 doublon.\n", prefCount.size());
    }

    const std::string ledaPath = dataDir + "/fiches/galaxies_1_leda.tsv";
    if (fileExists(ledaPath)) {
        LedaSmbhIndex leda;
        check(leda.load(ledaPath), "chargement LedaSmbhIndex (galaxies_1_leda.tsv)");
        check(leda.size() > 50000, "LedaSmbhIndex contient > 50 000 galaxies");
        const SmbhEstimate eM83 = leda.estimateFor("M83", 4.66);
        const SmbhEstimate e6946 = leda.estimateFor("NGC 6946", 7.72);
        const SmbhEstimate eM74 = leda.estimateFor("M74 (NGC 628)", 9.77);
        check(eM83.origin == BhOrigin::Estimated && eM83.logMass > 6.0 && eM83.logMass < 8.5, "HyperLEDA M83 estimée");
        check(e6946.origin == BhOrigin::Estimated && e6946.logMass > 5.5 && e6946.logMass < 8.0, "HyperLEDA NGC 6946 estimée");
        check(eM74.origin == BhOrigin::Estimated && eM74.logMass > 5.5 && eM74.logMass < 8.0, "HyperLEDA M74 estimée");
        std::printf("OK LedaSmbhIndex : %zu entrées (M83 logM=%.2f, NGC 6946 logM=%.2f, M74 logM=%.2f).\n",
                    leda.size(), eM83.logMass, e6946.logMass, eM74.logMass);
    }

    // 6. Cosmologie adaptative (cosmologie.h : précision près du Big Bang + univers fermé Big Crunch)
    {
        const cosmo::Params planck;
        const double age = cosmo::ageGyr(planck);
        check(age > 13.7 && age < 13.9, "âge Planck 2018 dans [13.7, 13.9] Ga");
        const double aNow = cosmo::scaleFactorAt(planck, 0.0);
        check(std::fabs(aNow - 1.0) < 1e-12, "scaleFactorAt(0) == 1");
        // Près du Big Bang (t = -(age - 0.00038) Ga, recombinaison z ~ 1090 -> a ~ 9.2e-4)
        const double aEarly = cosmo::scaleFactorAt(planck, -(age - 0.00038));
        check(aEarly > 4e-4 && aEarly < 2e-3, "scaleFactorAt adaptatif précis près de la recombinaison (z ~ 1090)");
        // Modèle fermé sans énergie noire (Om = 3.0, Ode = 0.0) : a_max = 1.50 vers +15.4 Ga puis contraction (Big Crunch ~+40 Ga)
        cosmo::Params closed;
        closed.h0 = 67.4;
        closed.om = 3.0;
        closed.ode = 0.0;
        const double aPeak = cosmo::scaleFactorAt(closed, 15.4);
        const double aLate = cosmo::scaleFactorAt(closed, 36.0);
        check(aPeak > 1.48 && aPeak <= 1.505, "univers fermé atteint a_max = Om/(Om-1) = 1.50");
        check(aLate < 0.65 * aPeak, "scaleFactorAt gère le retournement et la contraction d'un univers fermé");
        std::printf("OK cosmologie adaptative : age=%.3f Ga, a(recomb)=%.5f, ferme a(15.4Ga)=%.3f -> a(36Ga)=%.3f.\n",
                    age, aEarly, aPeak, aLate);
    }

    if (gFail > 0) {
        std::fprintf(stderr, "TOTAL ECHECS : %d\n", gFail);
        return 1;
    }
    std::printf("essai_smbh_modele : TOUS LES CONTROLES PASSENT.\n");
    return 0;
}
