// Contrôle CPU autonome (sans Vulkan ni Windows) de supernovas_galaxie.h et nurseries.h :
//   1. Flux de Poisson des supernovas (taux ~1,63 ± 0,3 / siècle sur 10 000 ans, ratio CC/Ia ~78/22, zéro paquet synchronisé).
//   2. Courbes de lumière Type Ia (pic M_V ≈ -19,3) et Type II (plateau M_V ≈ -17,2) + rayon Sedov-Taylor (1000 ans ∈ [2, 8] pc).
//   3. BilanGalactique : décroissance du gaz, enrichissement en métaux Z, pic starburst vers +4,5 Ga, conservation baryonique.
//   4. NurseryModel : cycle complet protoétoile (0..0,5 Ma) -> étoiles O/B + bulle HII (0,5..3 Ma) -> dispersion (3..8 Ma).
#define UNIVERS_SANS_VULKAN
#include "supernovas_galaxie.h"
#include "nurseries.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <set>
#include <vector>

namespace {

int gFails = 0;

void check(bool ok, const char* msg) {
    std::printf("%s  %s\n", ok ? "PASSE" : "ECHEC", msg);
    if (!ok) ++gFails;
}

}  // namespace

int main() {
    using namespace univers;

    // 1. Taux de Poisson des supernovas sur 10 000 ans (100 siècles autour d'aujourd'hui)
    SupernovaModel snModel;
    std::vector<SupernovaEvent> evs;
    snModel.activeAt(10000.0, evs, 4096);
    int in10ka = 0, nCc = 0, nIa = 0;
    std::vector<double> times;
    for (const SupernovaEvent& e : evs) {
        if (e.tExplosionYears >= 0.0 && e.tExplosionYears < 10000.0) {
            ++in10ka;
            if (e.isIa) ++nIa; else ++nCc;
            times.push_back(e.tExplosionYears);
        }
    }
    const double ratePerCentury = static_cast<double>(in10ka) / 100.0;
    const double iaShare = in10ka > 0 ? static_cast<double>(nIa) / static_cast<double>(in10ka) : 0.0;
    std::printf("  SN sur 10 000 ans : %d (%.2f / siecle ; CC=%d, Ia=%d, part Ia=%.1f %%)\n",
                in10ka, ratePerCentury, nCc, nIa, 100.0 * iaShare);
    check(ratePerCentury >= 1.33 && ratePerCentury <= 1.93,
          "taux de Poisson SN sur 10 000 ans dans 1,63 +/- 0,3 / siecle");
    check(iaShare >= 0.14 && iaShare <= 0.30 && nCc > nIa,
          "repartition CC (~78 %) / Type Ia (~22 %) conforme a Li et al. 2011");

    // Absence de paquets synchronises : verifier que les ecarts entre explosions consecutives ne sont pas tous nuls
    std::sort(times.begin(), times.end());
    int distinctTimes = 0;
    for (size_t i = 1; i < times.size(); ++i)
        if (times[i] - times[i - 1] > 1e-3) ++distinctTimes;
    check(times.size() > 100 && distinctTimes == static_cast<int>(times.size()) - 1,
          "distribution temporelle poissonienne continue (zero explosion synchronisee)");

    // Reproductibilite stricte en avancant/reculant le temps
    std::vector<SupernovaEvent> evs2;
    snModel.activeAt(10000.0, evs2, 4096);
    check(evs.size() == evs2.size() && !evs.empty() && evs[0].seed == evs2[0].seed &&
          std::fabs(evs[0].tExplosionYears - evs2[0].tExplosionYears) < 1e-12,
          "flux de supernovas strictement deterministe et reproductible");

    // 2. Courbes de lumiere Ia & II + rayon Sedov-Taylor
    const double mvIaPeak = supernovaAbsMagV(true, 18.0 / 365.25);
    const double mvIaTail = supernovaAbsMagV(true, 150.0 / 365.25);
    const double mvIiPeak = supernovaAbsMagV(false, 20.0 / 365.25);
    const double mvIiTail = supernovaAbsMagV(false, 200.0 / 365.25);
    std::printf("  Courbes M_V : Ia pic=%.2f (+150j=%.2f) | II plateau=%.2f (+200j=%.2f)\n",
                mvIaPeak, mvIaTail, mvIiPeak, mvIiTail);
    check(std::fabs(mvIaPeak - (-19.3)) < 0.05 && mvIaTail > mvIaPeak + 2.0,
          "courbe de lumiere Type Ia : pic M_V = -19,3 puis declin radioactif");
    check(mvIiPeak < -17.0 && mvIiPeak > -17.3 && mvIiTail > mvIiPeak + 2.5,
          "courbe de lumiere Type II : plateau M_V ~ -17,2 puis queue 56Co");

    const double r10 = supernovaRemnantRadiusPc(10.0, false);
    const double r1000 = supernovaRemnantRadiusPc(1000.0, false);
    const double r20000 = supernovaRemnantRadiusPc(20000.0, false);
    std::printf("  Rayon remanent SN II : 10 ans=%.3f pc | 1000 ans=%.2f pc | 20000 ans=%.2f pc\n",
                r10, r1000, r20000);
    check(r10 > 0.02 && r1000 >= 2.0 && r1000 <= 8.0 && r20000 > r1000 && r20000 < 35.0,
          "expansion physique remanent : libre -> Sedov-Taylor (1000 ans dans [2, 8] pc) -> snowplow");

    // 3. BilanGalactique : gaz decroit, Z croit, starburst ~+4,5 Ga, conservation baryonique exacte (t >= 0)
    const BilanGalactique& bg = snModel.budget;
    const GalacticBudgetState sPast = bg.evaluate(-8.0e9);
    const GalacticBudgetState sNow = bg.evaluate(0.0);
    const GalacticBudgetState sPeak = bg.evaluate(4.6e9);
    const GalacticBudgetState sFut = bg.evaluate(12.0e9);
    std::printf("  Bilan : t=0 M*=%.2e Mgaz=%.2e SFR=%.2f Z=%.2f | +4.6Ga SFR=%.2f (x%.2f) | +12Ga Mgaz=%.2e Z=%.2f\n",
                sNow.mStarSun, sNow.mGasSun, sNow.sfrSunYr, sNow.zOverZsun,
                sPeak.sfrSunYr, sPeak.starburstFactor, sFut.mGasSun, sFut.zOverZsun);
    check(std::fabs(sNow.mStarSun - 5.5e10) < 1e7 && std::fabs(sNow.mGasSun - 8.0e9) < 1e6 &&
          std::fabs(sNow.sfrSunYr - 1.8) < 0.02 && std::fabs(sNow.snRateCentury - 1.63) < 0.02,
          "BilanGalactique t=0 : valeurs publiees exactes (BHG 2016, Licquia 2015, Rozwadowska 2021)");
    check(sFut.mGasSun < sNow.mGasSun && sPeak.mGasSun < sNow.mGasSun,
          "BilanGalactique : reservoir de gaz decroit dans le futur");
    check(sPast.zOverZsun < sNow.zOverZsun && sNow.zOverZsun < sFut.zOverZsun,
          "BilanGalactique : enrichissement metallique Z(t) croissant (-8 -> 0 -> +12 Ga)");
    check(sPeak.starburstFactor >= 3.0 && sPeak.starburstFactor <= 5.5 && sPeak.sfrSunYr > sNow.sfrSunYr,
          "BilanGalactique : pic starburst VL-M31 present vers +4,5 Ga (x3 a x5)");
    const double relBarPeak = std::fabs(sPeak.mBaryonTotalSun - sNow.mBaryonTotalSun) / sNow.mBaryonTotalSun;
    const double relBarFut = std::fabs(sFut.mBaryonTotalSun - sNow.mBaryonTotalSun) / sNow.mBaryonTotalSun;
    check(relBarPeak < 1e-6 && relBarFut < 1e-6,
          "BilanGalactique : conservation exacte de la masse baryonique M* + Mgaz + Mrem pour t >= 0");
    const auto lines = bg.summaryLines(4.6e9);
    check(lines.size() >= 4 && lines[0].find("modele") != std::string::npos,
          "BilanGalactique::summaryLines : etiquette modele + lignes panneau pretes");

    // 4. NurseryModel : cycle complet 0 -> 8 Ma sur un nuage mesure de reference (ex. Orion a ~1340 al)
    NurseryModel nm;
    nm.init({{{1200.0, -450.0, -350.0}, 25.0f}});
    check(nm.sites.size() == 25 && nm.sites[0].measuredCloud,
          "NurseryModel : 1 nuage mesure + 24 complexes de bras spiraux initialises");

    // Caler la phase du site 0 a 0 pour inspecter les 3 etapes exactes du cycle
    nm.sites[0].phaseOffsetMyr = 0.0;
    nm.sites.resize(1);

    std::vector<NurseryParticle> pProto, pOB, pDisp;
    nm.sampleAt(0.25e6, pProto, 1.0, 256);   // 0,25 Ma : protoetoiles enfouies
    nm.sampleAt(1.50e6, pOB, 1.0, 256);      // 1,50 Ma : etoiles O/B + bulle HII
    nm.sampleAt(6.00e6, pDisp, 1.0, 256);    // 6,00 Ma : dispersion en amas ouvert

    auto stats = [&](const std::vector<NurseryParticle>& ps, int& nStars, int& nHii, double& meanTeff, double& meanDist, double& hiiRad) {
        nStars = 0; nHii = 0; meanTeff = 0.0; meanDist = 0.0; hiiRad = 0.0;
        const Vec3 c = nm.sites[0].posLy;
        for (const NurseryParticle& x : ps) {
            if (x.kind == 3) { ++nHii; hiiRad = x.radiusLy; }
            else {
                ++nStars;
                meanTeff += x.teffOrPhase;
                const double dx = x.posLy.x - c.x, dy = x.posLy.y - c.y, dz = x.posLy.z - c.z;
                meanDist += std::sqrt(dx * dx + dy * dy + dz * dz);
            }
        }
        if (nStars > 0) { meanTeff /= nStars; meanDist /= nStars; }
    };

    int ns0, nh0, ns1, nh1, ns2, nh2;
    double t0, d0, h0, t1, d1, h1, t2, d2, h2;
    stats(pProto, ns0, nh0, t0, d0, h0);
    stats(pOB, ns1, nh1, t1, d1, h1);
    stats(pDisp, ns2, nh2, t2, d2, h2);
    std::printf("  Nurserie : 0.25Ma Teff=%.0fK d=%.1fal HII=%d | 1.5Ma Teff=%.0fK d=%.1fal rHII=%.1fal | 6.0Ma Teff=%.0fK d=%.1fal rHII=%.1fal\n",
                t0, d0, nh0, t1, d1, h1, t2, d2, h2);
    check(ns0 >= 10 && nh0 == 0 && t0 > 2000.0 && t0 < 4000.0,
          "Nurserie 0,25 Ma : protoetoiles enfouies rouge-ambre (Teff 2000-4000 K), pas encore de bulle HII");
    check(ns1 == ns0 && nh1 == 1 && t1 > 15000.0 && h1 > 2.0,
          "Nurserie 1,50 Ma : allumage jeunes etoiles O/B (> 15 000 K) + bulle HII Stromgren");
    check(ns2 == ns0 && d2 > d1 + 15.0 && h2 > h1,
          "Nurserie 6,00 Ma : dispersion progressive de l'amas ouvert (distance moyenne croissante) et expansion HII");

    if (gFails > 0) {
        std::printf("\nECHEC : %d controle(s) en erreur\n", gFails);
        return 1;
    }
    std::printf("\ntout passe\n");
    return 0;
}
