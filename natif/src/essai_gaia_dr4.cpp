// Contrôle unitaire de gaia_dr4_donnees.h et de l'intégration Gaia DR4 dans simulation.h / completude.h.
// Usage : essai_gaia_dr4 [<dossier donnees/pc>]
#include <cstdio>
#include <cstring>
#include <fstream>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

#include "gaia_dr4_donnees.h"
#include "completude.h"

namespace {

int gEchecs = 0;

void verifie(bool ok, const char* quoi) {
    std::printf("%s  %s\n", ok ? "PASSE" : "ECHEC", quoi);
    if (!ok) ++gEchecs;
}

}  // namespace

int main(int argc, char** argv) {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
#endif
    using namespace univers;

    // 1. Chargement non bloquant sur dossier absent.
    {
        GaiaDr4Catalogue vide;
        verifie(!vide.charge("C:/dossier_inexistant_gaia_dr4_xyz"), "dossier absent : retourne false sans erreur");
        verifie(!vide.pret(), "dossier absent : pret() vaut false");
    }

    if (argc < 2) {
        std::printf("Sans dossier de données : contrôles synthétiques OK.\n");
        return gEchecs == 0 ? 0 : 1;
    }

    const std::string dir = argv[1];
    GaiaDr4Catalogue cat;
    verifie(cat.charge(dir), "charge(donnees/pc) : réussi");
    verifie(cat.pret(), "pret() vaut true");
    verifie(cat.summary.exoplanetsConfirmed == 925 && cat.summary.exoplanetsCandidates == 8667,
            "manifeste : 925 exoplanètes confirmées et 8 667 candidates");
    verifie(cat.summary.exoplanetsSpuriousDropped == 3, "manifeste : 3 entrées SPURIOUS écartées");
    verifie(cat.exoplanets.size() == 9592, "gaia_dr4_exoplanetes.tsv : 9 592 lignes valides (0 SPURIOUS)");

    size_t conf = 0, cand = 0;
    for (const Dr4Exoplanet& e : cat.exoplanets) {
        if (e.confirmed()) ++conf;
        else ++cand;
    }
    verifie(conf == 925 && cand == 8667, "exoplanètes : séparation exacte confirmées vs candidates");
    verifie(cat.nearbyStars.size() == 1126, "gaia_dr4_etoiles_proches.tsv : 1 126 étoiles (1 077 proches + 49 brillantes)");
    const Dr4NearbyStar* proxima = cat.trouverEtoileProche("Proxima Cen");
    verifie(proxima != nullptr && std::fabs(proxima->distPc - 1.3019) < 0.05 && std::fabs(proxima->rvKms + 22.285) < 1.0,
            "trouverEtoileProche(\"Proxima Cen\") : distance et vitesse radiale mesurées");
    verifie(cat.gravLenses.size() == 3000, "gaia_dr4_lentilles_fortes.tsv : 3 000 candidats exportés");
    verifie(cat.compactCompanions.size() == 1500, "gaia_dr4_compagnons_compacts.tsv : 1 500 compagnons exportés");
    verifie(cat.notableBinaries.size() == 2000, "gaia_dr4_binaires_remarquables.tsv : 2 000 binaires exportées");
    verifie(cat.summary.m31Members == 46026 && cat.summary.m33Members == 27577,
            "M31/M33 : 46 026 et 27 577 membres (p > 0,5)");
    verifie(cat.summary.lmcMembers == 12735921 && cat.summary.smcMembers == 2224767,
            "LMC/SMC : 12 735 921 et 2 224 767 membres (p > 0,5)");
    verifie(cat.summary.gaiaBinRvAfter > 50000000ULL, "gaia.bin enrichi : > 50 M vitesses radiales mesurées (DR4)");

    // Vérification cohérente avec gaia.bin s'il est présent.
    std::ifstream gf(dir + "/gaia.bin", std::ios::binary);
    if (gf) {
        char h[16] = {};
        gf.read(h, 16);
        uint64_t nGaia = 0;
        if (gf && std::memcmp(h, "UNIVGAI1", 8) == 0) std::memcpy(&nGaia, h + 8, 8);
        verifie(nGaia == 98278350ULL, "gaia.bin : 98 278 350 étoiles conservées après enrichissement DR4");
    }

    return gEchecs == 0 ? 0 : 1;
}
