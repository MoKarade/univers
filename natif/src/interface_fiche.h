// Appli PC « Univers » : la fiche complète de l'astre choisi, dans l'onglet Astre du panneau (interface_panneau.h).
// Demande de Marc (20/11/2026) : toutes les données disponibles, valeurs mesurées avec incertitudes, catalogue et
// référence, modèles et hypothèses dits comme tels, grandeurs dérivées.
//   - Les données publiées viennent de fiches/*.tsv (fiches.h, docs/fiches-format.md) ;
//   - quelques grandeurs sont calculées ici, à la date montrée (coordonnées sur le ciel, temps de trajet de la lumière),
//     et marquées « calculé ».
// Rendu : un titre repliable par groupe (ImGui::CollapsingHeader), une ligne par grandeur (row() de interface_base.h,
// restylé par le fil de l'interface : le premier mot du statut devient une pastille).
#pragma once
#include "etoiles_froleuses.h"
#include "fiches.h"
// row(), frDistance… : déjà inclus par interface_panneau.h, qui inclut ce fichier.

namespace univers {

inline fiches::Index gFiches;      // démarré par fenetre.cpp dès que le dossier des données est connu

// Remarque en gris qui revient à la ligne (même allure que note() du panneau).
inline void noteFiche(const char* texte) {
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
    ImGui::TextWrapped("%s", texte);
    ImGui::PopStyleColor();
}

// ---------------------------------------------------------------- grandeurs calculées ici

// Coordonnées sur le ciel d'une direction (repère écliptique J2000 de l'appli) : ascension droite, déclinaison
// (équatorial J2000) et longitude, latitude galactiques (matrice ICRS -> galactique, Hipparcos 1997, vol. 1, § 1.5.3).
inline void ciel(Vec3 d, double& ad, double& dec, double& l, double& b) {
    const double eps = 84381.448 / 3600.0 * kPi / 180.0;
    const Vec3 q{d.x, d.y * std::cos(eps) - d.z * std::sin(eps), d.y * std::sin(eps) + d.z * std::cos(eps)};
    const double r = std::sqrt(dot(q, q));
    ad = std::atan2(q.y, q.x);
    if (ad < 0) ad += 2 * kPi;
    dec = std::asin(std::clamp(q.z / r, -1.0, 1.0));
    static const double T[3][3] = {{-0.0548755604162154, -0.8734370902348850, -0.4838350155487132},
                                   {0.4941094278755837, -0.4448296299600112, 0.7469822444972189},
                                   {-0.8676661490190047, -0.1980763734312015, 0.4559837761750669}};
    const double g[3] = {T[0][0] * q.x + T[0][1] * q.y + T[0][2] * q.z, T[1][0] * q.x + T[1][1] * q.y + T[1][2] * q.z,
                         T[2][0] * q.x + T[2][1] * q.y + T[2][2] * q.z};
    l = std::atan2(g[1], g[0]);
    if (l < 0) l += 2 * kPi;
    b = std::asin(std::clamp(g[2] / r, -1.0, 1.0));
}

inline std::string heuresFr(double rad) {
    const double h = rad * 12.0 / kPi;
    const int hh = static_cast<int>(h), mm = static_cast<int>((h - hh) * 60.0);
    const double ss = ((h - hh) * 60.0 - mm) * 60.0;
    char buf[64];
    std::snprintf(buf, sizeof buf, "%d h %02d min %04.1f s", hh, mm, ss);
    std::string s = buf;
    std::replace(s.begin(), s.end(), '.', ',');
    return s;
}

inline std::string degresFr(double rad) { return frNum(rad * 180.0 / kPi, 6) + "°"; }

// Durée écrite dans l'unité qui parle.
inline std::string dureeFr(double secondes) {
    if (secondes < 120) return frNum(secondes, 3) + " secondes";
    if (secondes < 7200) return frNum(secondes / 60.0, 3) + " minutes";
    if (secondes < 172800) return frNum(secondes / 3600.0, 3) + " heures";
    const double ans = secondes / kYearSeconds;
    if (ans < 2) return frNum(secondes / 86400.0, 3) + " jours";
    if (ans < 1e6) return frNum(ans, 3) + " ans";
    if (ans < 1e9) return frNum(ans / 1e6, 3) + " millions d'années";
    return frNum(ans / 1e9, 3) + " milliards d'années";
}

inline void groupeCalcule(const Sim& sim, const UiState& ui, int f) {
    const Body& b = sim.bodies[static_cast<size_t>(f)];
    if (b.structure && (b.name == "Univers observable" || b.name == "Fond diffus cosmologique")) return;      // sphère centrée sur nous : pas de direction
    const bool proche = b.kind == Kind::Planet || b.kind == Kind::Asteroid || b.kind == Kind::Probe;
    int terre = -1;
    for (int i = 0; i < static_cast<int>(sim.bodies.size()); ++i)
        if (sim.bodies[static_cast<size_t>(i)].naif == eph::kEarth && sim.bodies[static_cast<size_t>(i)].kind == Kind::Planet) terre = i;
    if (terre == f) return;
    const bool depuisTerre = (proche || b.kind == Kind::Sun) && terre >= 0 && sim.visible(terre);
    const Vec3 d = depuisTerre ? sim.position(f) - sim.position(terre) : sim.position(f);
    const double r = std::sqrt(dot(d, d));
    if (r <= 0) return;
    if (!ImGui::CollapsingHeader("Sur le ciel, à la date montrée##fiche-calc")) return;
    double ad, dec, l, bb;
    ciel(d, ad, dec, l, bb);
    const char* st = depuisTerre ? "calculé — vu du centre de la Terre, position de l'appli, repère J2000" : "calculé — vu du Soleil, position de l'appli, repère J2000";
    row("Ascension droite", heuresFr(ad), st, ui.s);
    row("Déclinaison", degresFr(dec), st, ui.s);
    row("Longitude galactique", degresFr(l), st, ui.s);
    row("Latitude galactique", degresFr(bb), st, ui.s);
    row(depuisTerre ? "Distance à la Terre" : "Distance au Soleil", frDistance(r), "calculé — position de l'appli", ui.s);
    row("Temps mis par sa lumière", dureeFr(r * kYearSeconds), "calculé — distance / vitesse de la lumière", ui.s);
    if (b.kind == Kind::Galaxy) noteFiche("Les grandes distances (galaxies) sont celles du catalogue ; ici, elles ne tiennent pas compte de l'expansion de l'univers pendant le trajet de la lumière.");
}

// ---------------------------------------------------------------- la fiche

struct FicheCache {
    std::string cle;
    bool pret = false;
    std::vector<fiches::Ligne> lignes;
};
inline FicheCache gFicheCache;

// Les groupes de la fiche, chacun repliable, dans l'ordre des fichiers.
// Contrôle sans fenêtre : UNIVERS_FICHE=tout ouvre tous les groupes et fait défiler le panneau jusqu'à la fiche (captures).
inline bool ficheTout() {
    static const bool tout = std::getenv("UNIVERS_FICHE") != nullptr;
    return tout;
}

inline void drawFicheRows(const std::vector<fiches::Ligne>& lignes, const UiState& ui) {
    std::vector<std::string> groupes;
    for (const auto& l : lignes)
        if (std::find(groupes.begin(), groupes.end(), l.groupe) == groupes.end()) groupes.push_back(l.groupe);
    for (size_t g = 0; g < groupes.size(); ++g) {
        const std::string titre = (groupes[g].empty() ? std::string("Autres données") : groupes[g]) + "##fiche-" + std::to_string(g);
        if (ficheTout()) ImGui::SetNextItemOpen(true, ImGuiCond_Always);
        if (!ImGui::CollapsingHeader(titre.c_str(), g == 0 ? ImGuiTreeNodeFlags_DefaultOpen : 0)) continue;
        ImGui::PushID(static_cast<int>(g));
        for (const auto& l : lignes)
            if (l.groupe == groupes[g]) row(l.libelle.c_str(), fiches::valeurFr(l), fiches::statutFr(l).c_str(), ui.s);
        ImGui::PopID();
    }
}

// Détecte si une étoile n'a pas de vitesse radiale mesurée (mise à 0 dans le mouvement).
inline bool etoileSansVitesseRadiale(const Sim& sim, const Body& b, const std::vector<fiches::Ligne>& lignes) {
    if (b.kind != Kind::Star) return false;
    if (b.gaiaStar) return b.natureText.find("sans vitesse radiale") != std::string::npos;
    for (const auto& l : lignes)
        if (l.libelle.find("Vitesse radiale") != std::string::npos && !l.valeur.empty()) return false;
    if (b.star < 0 || !sim.stars) return false;
    const double x = sim.stars->x()[b.star], y = sim.stars->y()[b.star], z = sim.stars->z()[b.star];
    const double vx = sim.stars->vel(0)[b.star], vy = sim.stars->vel(1)[b.star], vz = sim.stars->vel(2)[b.star];
    const double d = std::sqrt(x * x + y * y + z * z);
    if (d <= 0.0) return false;
    const double vr = (x * vx + y * vy + z * vz) / d;
    return std::fabs(vr) < 0.05;
}

// Formate une masse de halo en masses solaires (M☉), en notation lisible.
inline std::string formatHaloMassFr(double mSun) {
    if (mSun >= 1.0e12) return frNum(mSun / 1.0e12, 3) + " × 10¹² masses solaires";
    if (mSun >= 1.0e9) return frNum(mSun / 1.0e9, 3) + " milliards de masses solaires";
    return frNum(mSun, 3) + " masses solaires";
}

// Bloc d'état du passé cosmologique contraint (−13,2 → −1,0 Ga) partagé entre fiche et panneau.
inline void drawPasseContraintRows(const Sim& sim, const UiState& ui, bool forcePreview) {
    if (!sim.passeContraint.pret()) return;
    const bool active = sim.inConstrainedPast();
    const double tShow = active ? sim.replayGa() : sim.passeContraint.tRaccordGa();
    const PasseEtat pe = sim.passeContraint.evaluer(tShow, sim.constrainedJoinRefSepKpc());
    if (!pe.valide) return;
    if (active || forcePreview) {
        row("Statut", kPasseStatutCourt, "modèle — HESTIA/CLUES, matière noire seule", ui.s);
        row(active ? "Date montrée" : "Date de raccord",
            frNum(pe.tGa, 3) + " Ga (facteur d'échelle a = " + frNum(pe.a, 3) + ")",
            "modèle — un passé possible", ui.s);
        row("Halo 1 (Voie lactée / M31)", formatHaloMassFr(pe.m1Sun), "modèle — GADGET-4 zoom fin v17 (M200)", ui.s);
        row("Halo 2 (Voie lactée / M31)", formatHaloMassFr(pe.m2Sun), "modèle — GADGET-4 zoom fin v17 (M200)", ui.s);
        std::string sepTxt = frNum(pe.sepKpc, 4) + " kpc (v17)";
        if (std::fabs(pe.decalageRaccordKpc) > 0.5)
            sepTxt += " ; raccordée à −1 Ga : " + frNum(pe.sepRaccordKpc, 4) + " kpc";
        row("Séparation VL–M31", sepTxt, "modèle — matière noire seule", ui.s);
        row("Vitesse radiale VL–M31", (pe.vRadKms >= 0 ? "+" : "") + frNum(pe.vRadKms, 3) + " km/s",
            "modèle — HESTIA/CLUES v17", ui.s);
    }
    noteFiche(kPasseEcartZ0);
}

// Notes scientifiques 2025–2026 intégrées aux fiches :
//   - Sawala et al. (2025, Nature Astronomy) sur la probabilité de fusion M31–Voie lactée ;
//   - passé cosmologique contraint HESTIA/CLUES (−13,2 → −1,0 Ga, histoire_paire_fin_v17.json) ;
//   - vitesse radiale manquante explicitement signalée pour les étoiles sans v_r mesurée ;
//   - rencontres stellaires proches (Bailer-Jones 2022, ApJL 935, L9 ; Dupuy et al. 2019).
inline void groupeScienceRecente(const Sim& sim, const UiState& ui, int f, const std::vector<fiches::Ligne>& lignes) {
    const Body& b = sim.bodies[static_cast<size_t>(f)];
    if (b.kind == Kind::Galaxy && (b.name == "Andromède (M31)" || b.name == "Centre de la Voie lactée")) {
        if (sim.passeContraint.pret()) {
            if (ficheTout() || sim.inConstrainedPast()) ImGui::SetNextItemOpen(true, ImGuiCond_Always);
            const ImGuiTreeNodeFlags pFlags = sim.inConstrainedPast() ? ImGuiTreeNodeFlags_DefaultOpen : 0;
            if (ImGui::CollapsingHeader("Passé contraint (−13,2 → −1 Ga)##fiche-passe", pFlags)) {
                drawPasseContraintRows(sim, ui, true);
            }
        }
        if (ficheTout()) ImGui::SetNextItemOpen(true, ImGuiCond_Always);
        if (ImGui::CollapsingHeader("Avenir du Groupe local (Sawala et al. 2025)##fiche-sawala", ImGuiTreeNodeFlags_DefaultOpen)) {
            row("Probabilité de fusion sur 10 Ga", "~50 % (environ une chance sur deux)",
                "modèle — Sawala et al. 2025 (Nature Astronomy)", ui.s);
            row("Probabilité de fusion sous 5 Ga", "< 2 %",
                "modèle — Sawala et al. 2025 (Nature Astronomy)", ui.s);
            row("Rôle du Grand Nuage et de M33",
                "le Grand Nuage dévie la Voie lactée et réduit le risque de fusion ; M33 tend à l'augmenter",
                "modèle — Sawala et al. 2025 (Nature Astronomy)", ui.s);
            noteFiche("Sensibilité aux mesures : avec les mouvements propres Gaia DR3 révisés de Wu et al. (2025/2026), "
                      "la probabilité de fusion atteint ~90 %. Le film de l'appli montre un scénario, pas une certitude.");
        }
    }
    if (b.kind == Kind::Galaxy && sim.gaiaDr4.pret()) {
        const Dr4Summary& s = sim.gaiaDr4.summary;
        if (b.name == "Andromède (M31)" && s.m31Members > 0) {
            row("Membres identifiés (Gaia DR4)",
                completude::entier(double(s.m31Members)) + " étoiles (p > 0,5)",
                "mesuré — Gaia DR4 M31M33Members (ESA, 2 déc. 2026)", ui.s);
            if (std::isfinite(s.m31VrMedianKms))
                row("Vitesse radiale médiane (DR4)", frNum(s.m31VrMedianKms, 3) + " km/s", "mesuré — Gaia DR4", ui.s);
        } else if (b.name == "Galaxie du Triangle (M33)" && s.m33Members > 0) {
            row("Membres identifiés (Gaia DR4)",
                completude::entier(double(s.m33Members)) + " étoiles (p > 0,5)",
                "mesuré — Gaia DR4 M31M33Members (ESA, 2 déc. 2026)", ui.s);
            if (std::isfinite(s.m33VrMedianKms))
                row("Vitesse radiale médiane (DR4)", frNum(s.m33VrMedianKms, 3) + " km/s", "mesuré — Gaia DR4", ui.s);
        } else if (b.name == "Grand Nuage de Magellan" && s.lmcMembers > 0) {
            row("Membres identifiés (Gaia DR4)",
                completude::entier(double(s.lmcMembers)) + " étoiles (p > 0,5)",
                "mesuré — Gaia DR4 LmcSmcMembers (ESA, 2 déc. 2026)", ui.s);
            if (std::isfinite(s.lmcVrMedianKms))
                row("Vitesse radiale médiane (DR4)", frNum(s.lmcVrMedianKms, 3) + " km/s", "mesuré — Gaia DR4", ui.s);
        } else if (b.name == "Petit Nuage de Magellan" && s.smcMembers > 0) {
            row("Membres identifiés (Gaia DR4)",
                completude::entier(double(s.smcMembers)) + " étoiles (p > 0,5)",
                "mesuré — Gaia DR4 LmcSmcMembers (ESA, 2 déc. 2026)", ui.s);
        }
    }
    if (b.kind == Kind::Star && etoileSansVitesseRadiale(sim, b, lignes)) {
        row("Vitesse radiale", "vitesse radiale inconnue (mise à 0 dans le mouvement)", "inconnu — non mesurée", ui.s);
    }
    if (b.kind == Kind::Star && sim.gaiaDr4.pret()) {
        if (const Dr4NearbyStar* ns = sim.gaiaDr4.trouverEtoileProche(b.name, b.searchAliases)) {
            if (ficheTout()) ImGui::SetNextItemOpen(true, ImGuiCond_Always);
            if (ImGui::CollapsingHeader("Mesures Gaia DR4 (époque J2017.5)##fiche-dr4-proche", 0)) {
                const std::string src = ns->source.empty() ? "mesuré — Gaia DR4 (ESA 2026)" : ("mesuré — " + ns->source);
                if (std::isfinite(ns->distPc)) row("Distance DR4", frNum(ns->distPc, 4) + " pc", src.c_str(), ui.s);
                if (std::isfinite(ns->rvKms)) row("Vitesse radiale DR4", frNum(ns->rvKms, 3) + " km/s", src.c_str(), ui.s);
                if (std::isfinite(ns->massSun)) row("Masse estimée (DR4)", frNum(ns->massSun, 3) + " M_sol", src.c_str(), ui.s);
                if (std::isfinite(ns->teffK)) row("Température (DR4)", frInt(ns->teffK) + " K", src.c_str(), ui.s);
                if (!ns->sptype.empty()) row("Type spectral", ns->sptype, src.c_str(), ui.s);
            }
        }
        const auto dr4Pl = sim.gaiaDr4.exoplanetesPourAstre(b.name, b.searchAliases);
        if (!dr4Pl.empty()) {
            if (ficheTout()) ImGui::SetNextItemOpen(true, ImGuiCond_Always);
            if (ImGui::CollapsingHeader("Exoplanètes & candidats Gaia DR4##fiche-dr4-exo", 0)) {
                for (const Dr4Exoplanet* ep : dr4Pl) {
                    std::string val = ep->status;
                    if (std::isfinite(ep->periodDays)) val += ", P = " + frNum(ep->periodDays, 4) + " j";
                    if (std::isfinite(ep->massMjup)) val += ", " + frNum(ep->massMjup, 3) + " M_Jup";
                    row(ep->name.c_str(), val, ep->confirmed() ? "mesuré — Gaia DR4" : "candidat — Gaia DR4", ui.s);
                }
            }
        }
    }
    if (b.kind == Kind::Star) {
        if (const PassingStar* ps = findPassingStar(b.name, b.star)) {
            if (ficheTout()) ImGui::SetNextItemOpen(true, ImGuiCond_Always);
            if (ImGui::CollapsingHeader("Rencontre proche avec le Soleil##fiche-froleuse", ImGuiTreeNodeFlags_DefaultOpen)) {
                const std::string srcPass = std::string("calculé — ") + ps->source;
                row("Passage au plus près", formatPassTimeFr(ps->tYears) + ", à " + formatPassDistFr(ps->dPc), srcPass.c_str(), ui.s);
                row("Incertitude de distance (5 %–95 %)",
                    formatPassDistFr(ps->d5Pc) + " à " + formatPassDistFr(ps->d95Pc), srcPass.c_str(), ui.s);
                row("Vitesse relative au passage", frNum(ps->vKms, 4) + " km/s", srcPass.c_str(), ui.s);
            }
        }
    } else if (b.kind == Kind::Sun) {
        if (ficheTout()) ImGui::SetNextItemOpen(true, ImGuiCond_Always);
        if (ImGui::CollapsingHeader("Étoiles frôleuses (< 1 pc)##fiche-soleil-froleuses")) {
            const PassingStar& g710 = kPassingStars[0];      // Gliese 710 : passage le plus proche connu
            const std::string srcG710 = std::string("calculé — ") + g710.source;
            row("Plus proche rencontre future",
                std::string(g710.name) + " — " + formatPassTimeFr(g710.tYears) + ", à " + formatPassDistFr(g710.dPc),
                srcG710.c_str(), ui.s);
            row("Catalogue chargé", std::to_string(kPassingStarCount) + " rencontres fiables (< 1 pc)",
                "publié — Bailer-Jones 2022 (ApJL 935, L9) & Dupuy et al. 2019", ui.s);
        }
    }
}

inline void drawFiche(const Sim& sim, const UiState& ui, int f) {
    const Body& b = sim.bodies[static_cast<size_t>(f)];
    // Relue seulement quand l'astre change (ou quand le parcours des fichiers vient de finir).
    if (gFicheCache.cle != b.name || gFicheCache.pret != gFiches.pret()) {
        gFicheCache.cle = b.name;
        gFicheCache.pret = gFiches.pret();
        gFicheCache.lignes = gFiches.lire(b.name);
    }
    if (ficheTout()) {
        ImGui::SetScrollHereY(0.0f);
        ImGui::SetNextItemOpen(true, ImGuiCond_Always);
    }
    groupeCalcule(sim, ui, f);
    groupeScienceRecente(sim, ui, f, gFicheCache.lignes);
    if (!gFiches.pret()) {
        noteFiche("Lecture des fiches en cours…");
        return;
    }
    if (gFicheCache.lignes.empty()) {
        noteFiche("Pas encore de fiche détaillée pour cet astre (dossier fiches à côté du programme).");
        return;
    }
    drawFicheRows(gFicheCache.lignes, ui);
    noteFiche("Mesuré : observation publiée. Calculé : déduit de mesures (formule dans la source). Modèle : sortie d'un modèle ou "
         "d'une hypothèse. Publié : valeur de catalogue. Incertitudes telles que publiées (± 1 écart type sauf mention).");
}

}  // namespace univers