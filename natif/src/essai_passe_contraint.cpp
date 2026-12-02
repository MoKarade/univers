// Contrôle du passé cosmologique contraint HESTIA/CLUES (−13,2 Ga → −1,0 Ga, passe_contraint.h), sans carte graphique.
//   1. Lecture JSON de histoire_paire_fin_v17.json (30 instantanés de a = 0,10 à 1,00).
//   2. Bornes −13,2 Ga et −1,0 Ga, plus contrôle z = 0 (1 028 kpc, −61 km/s, 2,10 + 1,74 × 10¹² M☉).
//   3. Continuité d'interpolation sur [−13,2, −1,0] Ga et exactitude du raccord à −1,0 Ga (sans saut).
//   4. Croissance monotone des halos sur les grandes ères cosmiques (−13,2 → −1,0 Ga, > 400×).
//   5. Règle de vérité : mention explicite « modèle » et « matière noire » (jamais une mesure).
//   6. Robustesse si le fichier est absent ou malformé (jamais bloquant).
// Usage : essai_passe_contraint [chemin/vers/histoire_paire_fin_v17.json]
#include <cmath>
#include <cstdio>
#include <string>

#include "passe_contraint.h"

using namespace univers;

namespace {
int echecs = 0;
void controle(const char* nom, bool ok, const char* detail) {
    std::printf("%s  %s : %s\n", ok ? "PASSE" : "ECHEC", nom, detail);
    if (!ok) ++echecs;
}
}  // namespace

int main(int argc, char** argv) {
    char buf[320];

    // 1. Robustesse si fichier absent
    {
        PasseContraint vide;
        const bool okAbsent = !vide.charger("chemin/inexistant/histoire_paire_fin_v17.json") &&
                              !vide.pret() && vide.taille() == 0 && !vide.evaluer(-5.0).valide;
        controle("Robustesse fichier absent", okAbsent, "charger() rend false, pret() == false, evaluer() invalide sans crash");
    }

    // 2. Lecture JSON réelle
    PasseContraint pc;
    const bool loaded = (argc > 1 && argv[1][0] != '\0') ? pc.charger(argv[1]) : pc.chargerAuto("");
    std::snprintf(buf, sizeof buf, "chargé=%d, %zu instantanés, plage [%.4f, %.4f] Ga (%s)",
                  loaded ? 1 : 0, pc.taille(), pc.tMinGa(), pc.tMaxGa(), pc.sourceChemin().c_str());
    controle("Lecture JSON v17", loaded && pc.pret() && pc.taille() >= 25, buf);
    if (!loaded) {
        std::printf("ECHEC\n");
        return 1;
    }

    // 3. Bornes −13,2 Ga, −1,0 Ga et contrôle z = 0
    {
        const PasseEtat eMin = pc.evaluer(pc.tMinGa());
        const PasseEtat eJoin = pc.evaluer(-1.0);
        const PasseInstant& z0 = pc.aujourdhui();
        const bool bornesOk =
            eMin.valide && eJoin.valide &&
            pc.tMinGa() < -13.2 && pc.tMinGa() > -13.4 &&
            std::fabs(eMin.a - 0.10) < 0.01 &&
            eMin.sepKpc > 250.0 && eMin.sepKpc < 300.0 &&
            eJoin.sepKpc > 1050.0 && eJoin.sepKpc < 1200.0 &&
            eJoin.vRadKms < 0.0 &&
            std::fabs(z0.tGa) < 1e-6 &&
            std::fabs(z0.sepKpc - 1028.36) < 1.0 &&
            std::fabs(z0.vRadKms - (-60.51)) < 1.0 &&
            std::fabs(z0.m1Sun / 2.0955e12 - 1.0) < 0.01 &&
            std::fabs(z0.m2Sun / 1.7421e12 - 1.0) < 0.01;
        std::snprintf(buf, sizeof buf, "tMin=%.4f Ga (a=%.2f, sep=%.1f kpc) ; −1 Ga (sep=%.1f kpc, vr=%.1f km/s) ; z=0 (%.1f kpc, %.1f km/s)",
                      pc.tMinGa(), eMin.a, eMin.sepKpc, eJoin.sepKpc, eJoin.vRadKms, z0.sepKpc, z0.vRadKms);
        controle("Bornes −13,2 / −1,0 / 0 Ga", bornesOk, buf);
    }

    // 4. Continuité d'interpolation et raccord exact à −1,0 Ga
    {
        const double sepRefJoin = 885.0;      // séparation typique VL–M31 à −1 Ga dans centres_reference.bin
        const PasseEtat atJoin = pc.evaluer(-1.0, sepRefJoin);
        double maxJumpSep = 0.0;
        double maxJumpA = 0.0;
        bool allFinite = true;
        PasseEtat prev = pc.evaluer(pc.tMinGa(), sepRefJoin);
        for (double t = pc.tMinGa() + 0.02; t <= -1.0; t += 0.02) {
            const PasseEtat cur = pc.evaluer(t, sepRefJoin);
            allFinite &= cur.valide && std::isfinite(cur.sepRaccordKpc) && std::isfinite(cur.mTotSun) && std::isfinite(cur.vRadKms);
            maxJumpSep = std::max(maxJumpSep, std::fabs(cur.sepRaccordKpc - prev.sepRaccordKpc));
            maxJumpA = std::max(maxJumpA, std::fabs(cur.a - prev.a));
            prev = cur;
        }
        const double joinErr = std::fabs(atJoin.sepRaccordKpc - sepRefJoin);
        const bool contOk = allFinite && joinErr < 1e-9 && maxJumpSep < 15.0 && maxJumpA < 0.02 &&
                            atJoin.decalageRaccordKpc > 200.0 && atJoin.decalageRaccordKpc < 280.0;
        std::snprintf(buf, sizeof buf, "écart au raccord −1 Ga = %.2e kpc, décalage = +%.1f kpc, pas max = %.2f kpc / 0,02 Ga",
                      joinErr, atJoin.decalageRaccordKpc, maxJumpSep);
        controle("Continuité & raccord −1,0 Ga", contOk, buf);
    }

    // 5. Croissance monotone des halos sur les grandes ères cosmiques (−13,2 → −1,0 Ga)
    {
        const double eras[] = {pc.tMinGa(), -11.5, -10.0, -7.5, -4.0, -1.0};
        double prevM = 0.0;
        bool mono = true;
        for (double t : eras) {
            const PasseEtat e = pc.evaluer(t);
            if (!(e.mTotSun > prevM)) mono = false;
            prevM = e.mTotSun;
        }
        const double mStart = pc.evaluer(pc.tMinGa()).mTotSun;
        const double mJoin = pc.evaluer(-1.0).mTotSun;
        const double ratio = mJoin / std::max(mStart, 1.0);
        std::snprintf(buf, sizeof buf, "M_tot(%.2f Ga) = %.2e M☉ -> M_tot(−1 Ga) = %.2e M☉ (×%.0f)", pc.tMinGa(), mStart, mJoin, ratio);
        controle("Croissance monotone des halos", mono && ratio > 400.0, buf);
    }

    // 6. Règle de vérité : mention modèle + matière noire + HESTIA/CLUES (jamais présentée comme mesure)
    {
        const std::string st = kPasseStatut;
        const std::string sc = kPasseStatutCourt;
        const std::string sj = pc.statutJson();
        const bool truthOk =
            st.find("modèle") != std::string::npos &&
            st.find("matière noire") != std::string::npos &&
            st.find("HESTIA/CLUES") != std::string::npos &&
            sc.find("Modèle contraint") != std::string::npos &&
            sc.find("matière noire") != std::string::npos &&
            sj.find("modèle") != std::string::npos &&
            sj.find("pas une mesure") != std::string::npos;
        controle("Étiquette vérité (modèle / matière noire)", truthOk, kPasseStatutCourt);
    }

    std::printf(echecs ? "ECHEC\n" : "PASSE\n");
    return echecs ? 1 : 0;
}
