// Appli PC « Univers » : recherche et menu « Aller à » (partie de l'interface, voir interface.h).
#pragma once
#include "interface_base.h"

namespace univers {

// ---------------------------------------------------------------- recherche et « Aller à »

inline int kindRank(const Body& b) {
    if (b.kind == Kind::Sun) return 0;
    if (b.kind == Kind::Planet) return b.parent == 0 ? 0 : 1;
    if (b.kind == Kind::Probe || b.kind == Kind::Asteroid || b.kind == Kind::Hole) return 1;
    return b.kind == Kind::Star ? 2 : 3;
}

inline std::vector<int> searchResults(const Sim& sim, const char* text) {
    const std::string q = ui_outils::fold(text);
    std::vector<std::pair<int, int>> scored;      // (rang, numéro)
    for (int i = 0; i < static_cast<int>(sim.bodies.size()); ++i) {
        if (!sim.visible(i)) continue;
        const Body& b = sim.bodies[static_cast<size_t>(i)];
        int best = ui_outils::matchRank(b.name, q);
        auto tryAlias = [&](const std::string& a) {
            if (a.empty()) return;
            const int r = ui_outils::matchRank(a, q);
            if (r >= 0) {
                const int s = r * 10 + kindRank(b) + 1;
                if (best < 0 || s < best) best = s;
            }
        };
        if (best >= 0) best = best * 10 + kindRank(b);
        tryAlias(b.blackHoleName);
        if (!b.searchAliases.empty()) {
            size_t from = 0;
            while (from < b.searchAliases.size()) {
                const size_t sep = b.searchAliases.find(';', from);
                std::string tok = b.searchAliases.substr(from, sep == std::string::npos ? std::string::npos : sep - from);
                while (!tok.empty() && tok.front() == ' ') tok.erase(0, 1);
                while (!tok.empty() && tok.back() == ' ') tok.pop_back();
                tryAlias(tok);
                if (sep == std::string::npos) break;
                from = sep + 1;
            }
        }
        if (best >= 0) scored.push_back({best, i});
    }
    std::stable_sort(scored.begin(), scored.end(), [](auto& a, auto& b) { return a.first < b.first; });
    std::vector<int> out;
    for (size_t k = 0; k < scored.size() && k < 10; ++k) out.push_back(scored[k].second);
    return out;
}

// Astéroïdes du catalogue dont le nom ou le numéro contient le texte (au plus 6), rangés après les astres nommés.
// Codés -(k + 2) dans la liste des résultats (k : rang dans le catalogue).
inline void addAsteroidResults(const Sim& sim, UiState& ui, std::vector<int>& found) {
    if (!sim.asteroidCat || sim.asteroidBody < 0) return;
    const std::string q = ui.search;
    if (q != ui.astQuery) {
        ui.astQuery = q;
        if (!ui.astIndex.built) {      // comètes en tête : « halley » donne 1P/Halley avant l'astéroïde Halley (2688)
            std::vector<char> comets(sim.asteroidCat->names.size(), 0);
            for (size_t k = 0; k < comets.size(); ++k) comets[k] = sim.asteroidCat->isComet(k) ? 1 : 0;
            ui.astIndex.build(sim.asteroidCat->names, comets);
        }
        ui.astFound = ui.astIndex.find(q, 6);
    }
    for (const int k : ui.astFound) found.push_back(-(k + 2));
}

void faceOnGalaxy(Sim& sim, UiState& ui);     // interface_bras.h

// Aller à un résultat : un astre de la liste, ou un astéroïde du catalogue (désigné d'abord).
void goToResult(Sim& sim, UiState& ui, int r);

inline int moveCursorToEnd(ImGuiInputTextCallbackData* d) {
    auto* ui = static_cast<UiState*>(d->UserData);
    if (ui->cursorToEnd) {
        d->CursorPos = d->SelectionStart = d->SelectionEnd = d->BufTextLen;
        ui->cursorToEnd = false;
    }
    return 0;
}

inline void goToBody(Sim& sim, UiState& ui, int i, double distLy = 0) {
    ui.tour = -1;
    ui.welcome = false;
    ui.search[0] = 0;
    ui.searchMenuOpen = false;
    double targetDist = distLy;
    if (distLy == 0 && i >= 0 && i < static_cast<int>(sim.bodies.size())) {
        const double now = ImGui::GetTime();
        const bool isDbl = ui.dblClickArmed || (i == sim.focus && ui.lastClickBody == i && (now - ui.lastClickTime) < 0.45);
        if (isDbl) {
            const Body& b = sim.bodies[static_cast<size_t>(i)];
            const double refDist = std::min(sim.dist, sim.arriveDist(i, 1e300));
            targetDist = std::max(sim.minDist(i) * 1.5, refDist * 0.32);
            if (b.kind == Kind::Star && b.planetsReachLy > 0.0 && sim.dist > 6.0 * b.planetsReachLy)
                targetDist = std::max(sim.minDist(i) * 1.5, 4.0 * b.planetsReachLy);
            else if (b.kind == Kind::Galaxy && b.blackHole >= 0 && b.blackHoleRsLy > 0.0 && sim.dist < 1.5e4)
                targetDist = std::max(40.0 * b.blackHoleRsLy, sim.dist * 0.20);
        }
        ui.lastClickBody = i;
        ui.lastClickTime = now;
    }
    ui.dblClickArmed = false;
    sim.flyTo(i, targetDist);
}

// Vol direct vers un astre ou une destination phare par nom (utilisé par les raccourcis, le menu « Aller à » et --flux-web).
inline bool flyToNamedTarget(Sim& sim, UiState& ui, const std::string& rawName, bool approachBlackHole = false) {
    const std::string q = ui_outils::fold(rawName);
    if (q.empty()) return false;
    auto goBh = [&](int idx) -> bool {
        if (idx < 0 || !sim.visible(idx)) return false;
        const Body& b = sim.bodies[static_cast<size_t>(idx)];
        goToBody(sim, ui, idx, b.blackHoleRsLy > 0 ? 40.0 * b.blackHoleRsLy : 0);
        return true;
    };
    if (q == "soleil" || q == "sun") {
        goToBody(sim, ui, 0, 45.0 * kAuInLy);
        return true;
    }
    if (q == "voie lactee" || q == "milky way") {
        flyToScale(sim, ui, 2);
        return true;
    }
    if (q == "ceinture de kuiper" || q == "kuiper" || q == "kuiper belt") {
        sim.asteroidBeltGuides = true;
        goToBody(sim, ui, 0, 90.0 * kAuInLy);
        return true;
    }
    if (q.find("passe contraint") != std::string::npos || q == "passe" || q == "hestia") {
        if (!sim.passeContraint.pret()) return false;
        ui.reqConstrainedPast = true;
        ui.reqPastGa = q.find("13") != std::string::npos ? sim.passeContraint.tMinGa() : -6.0;
        ui.reqPanelTab = 1;
        ui.searchMenuOpen = false;
        return true;
    }
    if (q == "sagittarius a*" || q == "sgr a*" || q == "sagittarius a") {
        if (goBh(bodyByName(sim, "Centre de la Voie lactée"))) return true;
    }
    if (q == "m87*" || q == "m87") {
        if (goBh(bodyByName(sim, "M87 (NGC 4486)"))) return true;
    }
    if (q == "laniakea") {
        sim.structures.showLarge = true;
        const int lan = bodyByName(sim, "Laniakea");
        if (lan >= 0 && sim.visible(lan)) {
            goToBody(sim, ui, lan);
            return true;
        }
    }
    // Alias français vers les noms réels des catalogues (Zucker 2020, Messier).
    std::string lookup = rawName;
    if (q == "carene") lookup = "Carina";
    else if (q == "aigle" || q == "aigle (m16)") lookup = "M16";
    else if (q == "lagune") lookup = "Lagoon";
    else if (q == "taureau") lookup = "Taurus";
    else if (q == "persee") lookup = "Perseus";
    else if (q == "m51" || q == "tourbillon") lookup = "Galaxie du Tourbillon (M51)";
    else if (q == "sombrero" || q == "m104") lookup = "Galaxie du Sombrero";
    const int exact = bodyByName(sim, lookup.c_str());
    if (exact >= 0 && sim.visible(exact)) {
        if (approachBlackHole) return goBh(exact);
        goToBody(sim, ui, exact);
        return true;
    }
    const std::vector<int> res = searchResults(sim, lookup.c_str());
    if (!res.empty()) {
        if (approachBlackHole) return goBh(res[0]);
        goToBody(sim, ui, res[0]);
        return true;
    }
    return false;
}

// Couleur du petit rond devant un résultat : la famille de l'astre, la même partout dans l'interface.
inline ImU32 kindColor(const Body& b) {
    switch (b.kind) {
        case Kind::Sun: return theme::kAccent;
        case Kind::Planet: return b.parent > 0 ? IM_COL32(170, 182, 205, 255) : IM_COL32(110, 170, 255, 255);
        case Kind::Star: return IM_COL32(255, 236, 200, 255);
        case Kind::Galaxy: return b.nebula ? IM_COL32(120, 210, 200, 255) : IM_COL32(186, 146, 255, 255);
        case Kind::Probe: return theme::kMesure;
        case Kind::Hole: return IM_COL32(255, 160, 80, 255);
        default: return IM_COL32(150, 150, 160, 255);
    }
}

// Une ligne de résultat : rond de couleur, nom, puis en petit gris sa nature et sa distance (calée à droite).
inline bool richRow(const UiState& ui, const char* id, const std::string& name, const std::string& detail, ImU32 dot, bool selected) {
    ImGui::PushID(id);
    const float wRow = std::max(ImGui::GetContentRegionAvail().x, px(ui, 380));
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const float hRow = ImGui::GetTextLineHeight() + px(ui, 10);
    const bool hit = ImGui::Selectable("##r", selected, ImGuiSelectableFlags_None, {wRow, hRow});
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float cy = p.y + hRow * 0.5f;
    dl->AddCircleFilled({p.x + px(ui, 10), cy}, px(ui, 4), dot);
    dl->AddText({p.x + px(ui, 24), cy - ImGui::GetTextLineHeight() * 0.5f}, theme::kText, name.c_str());
    if (!detail.empty()) {
        ImFont* f = gFontSmall ? gFontSmall : ImGui::GetFont();
        const float fs = f->FontSize * ImGui::GetIO().FontGlobalScale;
        const ImVec2 ds = f->CalcTextSizeA(fs, FLT_MAX, 0, detail.c_str());
        const float nameRight = p.x + px(ui, 24) + ImGui::CalcTextSize(name.c_str()).x + px(ui, 16);
        const float dx = std::max(nameRight, p.x + wRow - ds.x - px(ui, 8));
        dl->AddText(f, fs, {dx, cy - fs * 0.5f}, theme::kMuted, detail.c_str());
    }
    ImGui::PopID();
    return hit;
}

inline bool asteroidRow(const Sim& sim, const UiState& ui, int k, bool selected) {
    const asteroides::Catalogue& c = *sim.asteroidCat;
    const char* what = c.isComet(static_cast<size_t>(k)) ? "comète" : "astéroïde";
    const std::string detail = c.eccentricity(static_cast<size_t>(k)) >= 1.0 ? std::string(what) + ", orbite ouverte"
                                                                              : std::string(what) + ", à " + frNum(c.semiMajorAxisAu(static_cast<size_t>(k))) + " UA du Soleil";
    return richRow(ui, ("a" + std::to_string(k)).c_str(), sim.asteroidCat->label(static_cast<size_t>(k)), detail, IM_COL32(150, 150, 160, 255), selected);
}

inline bool resultRow(const Sim& sim, const UiState& ui, int i, bool selected) {
    if (i < 0) return asteroidRow(sim, ui, -i - 2, selected);
    const Body& b = sim.bodies[static_cast<size_t>(i)];
    std::string nat = natureOf(b);
    if (!b.blackHoleName.empty() && nat.find(b.blackHoleName) == std::string::npos) nat += " (" + b.blackHoleName + ")";
    const std::string where = b.kind == Kind::Sun ? std::string("notre étoile") : nat + "  ·  " + frDistance(std::sqrt(dot(sim.position(i), sim.position(i))));
    return richRow(ui, std::to_string(i).c_str(), b.name, where, kindColor(b), selected);
}

// Raccourcis directs par catégorie montrés quand le champ de recherche est ouvert/vide : exploration en 1 clic.
struct QuickTarget {
    const char* label;
    const char* target;
    const char* tag;
    bool approachBh;
};

inline void drawSuggestions(Sim& sim, UiState& ui) {
    static const char* const kCats[] = {"Planètes", "Trous noirs", "Exoplanètes", "Galaxies", "Nurseries", "Étoiles"};
    static constexpr int kCatCount = 6;
    static const QuickTarget kCatPlanets[] = {
        {"Soleil", "Soleil", "notre étoile · 45 UA", false},
        {"Terre", "Terre", "planète", false},
        {"Lune", "Lune", "satellite naturel", false},
        {"Mars", "Mars", "planète", false},
        {"Saturne", "Saturne", "anneaux & lunes", false},
        {"Pluton", "Pluton", "planète naine · Kuiper", false},
        {"Ceinture de Kuiper", "Ceinture de Kuiper", "repères 30–55 UA", false},
    };
    static const QuickTarget kCatHoles[] = {
        {"Sagittarius A*", "Sagittarius A*", "Kerr · 4,3 M M☉", true},
        {"M87*", "M87*", "Kerr · 6,5 Ga M☉", true},
        {"Centaurus A", "Centaurus A", "SMBH · NGC 5128", true},
        {"Holmberg 15A", "Holmberg 15A", "ultramassif · 40 Ga M☉", true},
        {"Gaia BH3", "Gaia BH3", "trou noir stellaire · 33 M☉", false},
        {"Cygnus X-1", "Cygnus X-1", "Kerr · 21 M☉", false},
    };
    static const QuickTarget kCatExo[] = {
        {"Proxima du Centaure", "Proxima du Centaure", "4,2 al · exoplanètes", false},
        {"51 Peg", "51 Peg", "51 al · 1re exoplanète (1995)", false},
        {"55 Cnc", "55 Cnc", "40 al · 5 exoplanètes", false},
        {"tau Cet", "tau Cet", "12 al · système proche", false},
        {"GJ 876", "GJ 876", "15 al · 4 exoplanètes", false},
        {"Kepler-444", "Kepler-444", "119 al · 5 exoplanètes", false},
    };
    static const QuickTarget kCatGalaxies[] = {
        {"Voie lactée (vue d'ensemble)", "Voie lactée", "120 000 al · Centre galactique", false},
        {"Andromède (M31)", "Andromède (M31)", "2,5 Mal · Groupe local", false},
        {"Tourbillon (M51)", "M51", "galaxie spirale", false},
        {"Sombrero (M104)", "Sombrero", "galaxie spirale vue par la tranche", false},
        {"Triangle (M33)", "Galaxie du Triangle (M33)", "2,7 Mal · Groupe local", false},
        {"Grand Nuage de Magellan", "Grand Nuage de Magellan", "163 000 al · satellite", false},
    };
    static const QuickTarget kCatNurseries[] = {
        {"Orion", "Orion", "nuage moléculaire · 1 370 al", false},
        {"Carène", "Carina", "complexe massif · 8 200 al", false},
        {"Aigle (M16)", "M16", "Piliers de la Création", false},
        {"Lagune", "Lagoon", "nébuleuse · 4 300 al", false},
        {"Rosette", "Rosette", "région de formation · 4 300 al", false},
        {"Taureau", "Taurus", "nuage de poussière · 485 al", false},
    };
    static const QuickTarget kCatStars[] = {
        {"Bételgeuse", "Bételgeuse", "supergéante rouge · Orion", false},
        {"Sirius", "Sirius", "étoile la plus brillante · 8,6 al", false},
        {"Rigel", "Rigel", "supergéante bleue · Orion", false},
        {"Véga", "Véga", "25 al · Lyre", false},
        {"Arcturus", "Arcturus", "géante orange · 37 al", false},
        {"Proxima du Centaure", "Proxima du Centaure", "naine rouge · 4,2 al", false},
    };
    static const ImU32 kCatDots[kCatCount] = {
        IM_COL32(110, 170, 255, 255), IM_COL32(255, 160, 80, 255),  theme::kMesure,
        IM_COL32(186, 146, 255, 255), IM_COL32(120, 210, 200, 255), IM_COL32(255, 236, 200, 255),
    };

    ImGui::Spacing();
    ui.searchCategory = std::clamp(ui.searchCategory, 0, kCatCount - 1);
    ImGui::PushFont(gFontSmall ? gFontSmall : ImGui::GetFont());
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, px(ui, 12));
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {px(ui, 9), px(ui, 4)});
    for (int c = 0; c < kCatCount; ++c) {
        if (c > 0) ImGui::SameLine(0, px(ui, 4));
        const bool on = ui.searchCategory == c;
        if (on) {
            ImGui::PushStyleColor(ImGuiCol_Button, theme::v4(theme::alpha(theme::kAccent, 0.24f)));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, theme::v4(theme::alpha(theme::kAccent, 0.34f)));
            ImGui::PushStyleColor(ImGuiCol_Text, theme::v4(theme::kAccent));
        } else {
            ImGui::PushStyleColor(ImGuiCol_Button, theme::v4(IM_COL32(255, 255, 255, 12)));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, theme::v4(IM_COL32(255, 255, 255, 26)));
            ImGui::PushStyleColor(ImGuiCol_Text, theme::v4(theme::kMuted));
        }
        if (ImGui::Button(kCats[c])) ui.searchCategory = c;
        ImGui::PopStyleColor(3);
    }
    ImGui::PopStyleVar(2);
    ImGui::PopFont();
    ImGui::Spacing();

    const QuickTarget* list = kCatPlanets;
    int count = static_cast<int>(sizeof(kCatPlanets) / sizeof(kCatPlanets[0]));
    switch (ui.searchCategory) {
        case 1: list = kCatHoles; count = static_cast<int>(sizeof(kCatHoles) / sizeof(kCatHoles[0])); break;
        case 2: list = kCatExo; count = static_cast<int>(sizeof(kCatExo) / sizeof(kCatExo[0])); break;
        case 3: list = kCatGalaxies; count = static_cast<int>(sizeof(kCatGalaxies) / sizeof(kCatGalaxies[0])); break;
        case 4: list = kCatNurseries; count = static_cast<int>(sizeof(kCatNurseries) / sizeof(kCatNurseries[0])); break;
        case 5: list = kCatStars; count = static_cast<int>(sizeof(kCatStars) / sizeof(kCatStars[0])); break;
        default: break;
    }
    const ImU32 dot = kCatDots[ui.searchCategory];
    for (int k = 0; k < count; ++k) {
        const QuickTarget& qt = list[k];
        if (richRow(ui, ("cat-" + std::to_string(ui.searchCategory) + "-" + std::to_string(k)).c_str(), qt.label, qt.tag, dot, false)) {
            if (!flyToNamedTarget(sim, ui, qt.target, qt.approachBh)) ui.searchMenuOpen = false;
            return;
        }
    }
    smallNote("1 clic pour y voler  ·  Tape un nom pour tout le catalogue  ·  Échap : fermer", theme::kFaint);
}

inline void drawSearchResults(Sim& sim, UiState& ui, bool inputActive, bool entered) {
    if (!ui.search[0]) return;
    std::vector<int> found = searchResults(sim, ui.search);
    addAsteroidResults(sim, ui, found);
    const int n = static_cast<int>(found.size());
    if (inputActive && n) {
        if (ImGui::IsKeyPressed(ImGuiKey_DownArrow)) ui.searchSel = (ui.searchSel + 1) % n;
        if (ImGui::IsKeyPressed(ImGuiKey_UpArrow)) ui.searchSel = (ui.searchSel + n - 1) % n;
    }
    ui.searchSel = std::clamp(ui.searchSel, 0, std::max(n - 1, 0));
    if (entered && n) {
        goToResult(sim, ui, found[static_cast<size_t>(ui.searchSel)]);
        return;
    }
    ImGui::Spacing();
    for (int k = 0; k < n; ++k)
        if (resultRow(sim, ui, found[static_cast<size_t>(k)], k == ui.searchSel)) {
            goToResult(sim, ui, found[static_cast<size_t>(k)]);
            return;
        }
    if (!n) smallNote("Aucun astre ne porte ce nom ici.");
    else smallNote("Entrée : y aller   ·   ↑ ↓ : choisir   ·   Échap : effacer", theme::kFaint);
}

inline void goToResult(Sim& sim, UiState& ui, int r) {
    if (r >= 0) {
        goToBody(sim, ui, r);
        return;
    }
    const int i = sim.selectAsteroid(-r - 2);
    if (i >= 0 && sim.visible(i)) goToBody(sim, ui, i);
    else ui.search[0] = 0;      // hors des 300 ans autour de la date des orbites : position inconnue
}

inline void goToMenuBodies(Sim& sim, UiState& ui) {
    const int count = static_cast<int>(sim.bodies.size());
    if (ImGui::BeginMenu("Système solaire")) {
        if (ImGui::MenuItem("Soleil")) goToBody(sim, ui, 0);
        for (int i = 0; i < count; ++i) {
            const Body& b = sim.bodies[static_cast<size_t>(i)];
            if (b.kind != Kind::Planet || b.parent != 0 || !sim.visible(i)) continue;
            bool hasMoons = false;
            for (const Body& m : sim.bodies) hasMoons |= m.kind == Kind::Planet && m.parent == i;
            if (!hasMoons) {
                if (ImGui::MenuItem(b.name.c_str())) goToBody(sim, ui, i);
                continue;
            }
            if (!ImGui::BeginMenu(b.name.c_str())) continue;
            if (ImGui::MenuItem(b.name.c_str())) goToBody(sim, ui, i);
            ImGui::Separator();
            for (int j = 0; j < count; ++j)
                if (sim.bodies[static_cast<size_t>(j)].parent == i && sim.visible(j) && ImGui::MenuItem(sim.bodies[static_cast<size_t>(j)].name.c_str()))
                    goToBody(sim, ui, j);
            ImGui::EndMenu();
        }
        ImGui::EndMenu();
    }
    // Étoiles et galaxies nommées, de la plus proche à la plus lointaine, avec leur distance au Soleil.
    for (const Kind kind : {Kind::Star, Kind::Galaxy}) {
        if (!ImGui::BeginMenu(kind == Kind::Star ? "Étoiles nommées" : "Galaxies nommées")) continue;
        std::vector<std::pair<double, int>> list;
        for (int i = 0; i < count; ++i)
            if (sim.bodies[static_cast<size_t>(i)].kind == kind && (kind == Kind::Star || sim.bodies[static_cast<size_t>(i)].priority <= 4))
                list.push_back({std::sqrt(dot(sim.position(i), sim.position(i))), i});
        std::sort(list.begin(), list.end());
        for (const auto& [d, i] : list)
            if (ImGui::MenuItem(sim.bodies[static_cast<size_t>(i)].name.c_str(), sim.visible(i) ? frDistance(d).c_str() : "pas à cette date", false, sim.visible(i)))
                goToBody(sim, ui, i);      // audit B5 : grisé quand l'astre n'a pas de position à cette date
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Trous noirs")) {
        const int sgr = bodyByName(sim, "Centre de la Voie lactée");
        if (sgr >= 0 && sim.visible(sgr)) {
            const Body& b = sim.bodies[static_cast<size_t>(sgr)];
            const double d = std::sqrt(dot(sim.position(sgr), sim.position(sgr)));
            if (ImGui::MenuItem("Sagittarius A* (Centre de la Voie lactée)", frDistance(d).c_str()))
                goToBody(sim, ui, sgr, b.blackHoleRsLy > 0 ? 40.0 * b.blackHoleRsLy : 0);
        }
        const int m87 = bodyByName(sim, "M87 (NGC 4486)");
        if (m87 >= 0 && sim.visible(m87)) {
            const Body& b = sim.bodies[static_cast<size_t>(m87)];
            const double d = std::sqrt(dot(sim.position(m87), sim.position(m87)));
            if (ImGui::MenuItem("M87* (M87 / NGC 4486)", frDistance(d).c_str()))
                goToBody(sim, ui, m87, b.blackHoleRsLy > 0 ? 40.0 * b.blackHoleRsLy : 0);
        }
        std::vector<std::pair<double, int>> stellar;
        for (int i = 0; i < count; ++i)
            if (sim.bodies[static_cast<size_t>(i)].kind == Kind::Hole)
                stellar.push_back({std::sqrt(dot(sim.position(i), sim.position(i))), i});
        if (!stellar.empty()) {
            ImGui::Separator();
            std::sort(stellar.begin(), stellar.end());
            for (const auto& [d, i] : stellar)
                if (ImGui::MenuItem(sim.bodies[static_cast<size_t>(i)].name.c_str(), frDistance(d).c_str(), false, sim.visible(i)))
                    goToBody(sim, ui, i);
        }
        ImGui::EndMenu();
    }
}

// Voyager 1 au plus près de Jupiter, le 5 mars 1979 (sim.years = -20,826, donnée par le fil du rendu).
inline void showVoyagerJupiter(Sim& sim, UiState& ui) {
    const int v = bodyByName(sim, "Voyager 1");
    ui.tour = -1;
    ui.welcome = false;
    sim.years = -20.826;
    sim.paused = true;
    sim.backward = false;
    sim.rate = 1;      // 1 heure par seconde : le survol se déroule en quelques secondes
    sim.speed = 0;
    sim.refreshEphemeris();
    if (v >= 0 && sim.visible(v)) sim.flyTo(v);
}

inline void goToMenuProbes(Sim& sim, UiState& ui) {
    bool any = false;
    for (const Body& b : sim.bodies) any |= b.kind == Kind::Probe;
    if (!any || !ImGui::BeginMenu("Sondes")) return;
    for (int i = 0; i < static_cast<int>(sim.bodies.size()); ++i) {
        const Body& b = sim.bodies[static_cast<size_t>(i)];
        if (b.kind != Kind::Probe) continue;
        // Une sonde n'a de position qu'aux dates fournies par le JPL : grisée sinon.
        if (ImGui::MenuItem(b.name.c_str(), sim.visible(i) ? nullptr : "pas à cette date", false, sim.visible(i))) goToBody(sim, ui, i);
    }
    ImGui::Separator();
    if (ImGui::MenuItem("Voyager 1 survole Jupiter (5 mars 1979)")) showVoyagerJupiter(sim, ui);
    ImGui::EndMenu();
}

// Ouvre un menu sous le bouton qu'on vient de dessiner.
inline void popupUnder(UiState& ui, const char* id) {
    ui.goToAnchor = {ImGui::GetItemRectMin().x, ImGui::GetItemRectMax().y + px(ui, 8)};
    ImGui::OpenPopup(id);
}

inline void drawGoToMenu(Sim& sim, UiState& ui) {
    if (ui.openGoTo || ui.keepGoTo) {
        ImGui::OpenPopup("aller");
        ui.openGoTo = false;
    }
    ImGui::SetNextWindowPos(ui.goToAnchor, ImGuiCond_Appearing);
    if (!ImGui::BeginPopup("aller")) return;
    sectionLabel("Destinations phares");
    struct Phare { const char* label; const char* target; const char* tag; };
    const Phare phares[] = {
        {"Soleil", "Soleil", "45 UA"},
        {"Terre", "Terre", "planète"},
        {"Ceinture de Kuiper", "Ceinture de Kuiper", "repères"},
        {"Pluton", "Pluton", "planète naine"},
        {"Sagittarius A*", "Sagittarius A*", "Kerr 40 r_s"},
        {"M87*", "M87*", "Kerr 40 r_s"},
        {"Gaia BH3", "Gaia BH3", "Gaia DR4"},
        {"Andromède (M31)", "Andromède (M31)", "2,5 Mal"},
        {"Passé contraint (−13,2 Ga)", "Passé contraint -13.2", "modèle"},
        {"Laniakea", "Laniakea", "superamas"},
    };
    for (const Phare& p : phares) {
        const bool enabled = std::string(p.target).find("Passé") == std::string::npos || sim.passeContraint.pret();
        if (ImGui::MenuItem(p.label, p.tag, false, enabled)) flyToNamedTarget(sim, ui, p.target);
    }
    ImGui::Separator();
    sectionLabel(sim.visible(0) ? "Échelles en 1 clic" : "Échelles, vues depuis le centre de la Voie lactée");
    for (int k = 0; k < kScaleCount; ++k) {
        const char key[2] = {static_cast<char>('1' + k), 0};
        if (ImGui::MenuItem(kScales[k].label, key)) flyToScale(sim, ui, k);
    }
    ImGui::Separator();
    sectionLabel("Astres");
    goToMenuBodies(sim, ui);
    goToMenuProbes(sim, ui);
    ImGui::Separator();
    sectionLabel("Moments et vues");
    if (ImGui::BeginMenu("Éclipses de Soleil")) {
        const int next = nextEclipse(kStartYears);
        for (int k = 0; k < kEclipseCount; ++k)
            if (ImGui::MenuItem(kEclipses[k].label, k == next ? "la prochaine" : nullptr)) showEclipse(sim, ui, k);
        ImGui::Separator();
        smallNote("Calculées d'après les éphémérides de la NASA, contrôlées contre le catalogue des éclipses de la NASA.");
        ImGui::EndMenu();
    }
    if (ImGui::MenuItem("Voie lactée vue de face")) faceOnGalaxy(sim, ui);
    if (ui.gwCount > 0 && ImGui::MenuItem("Ondes gravitationnelles détectées", std::to_string(ui.gwCount).c_str())) ui.gwOpen = true;
    ImGui::EndPopup();
}

// Ce qu'on affiche par-dessus le ciel : structures, nuage d'Oort, routes possibles, textes détaillés.
inline void drawLayersMenu(Sim& sim, UiState& ui) {
    ImGui::SetNextWindowPos(ui.goToAnchor, ImGuiCond_Appearing);
    if (!ImGui::BeginPopup("couches")) return;
    sectionLabel("Afficher par-dessus le ciel");
    if (sim.structures.loaded && ImGui::MenuItem("Laniakea, son flot et les vides cosmiques", nullptr, sim.structures.showLarge))
        sim.structures.showLarge = !sim.structures.showLarge;
    if (sim.structures.loaded && sim.structures.showLarge &&
        ImGui::MenuItem("Vides et superamas lointains (formes approchées en sphères)", nullptr, sim.structures.showSpheres))
        sim.structures.showSpheres = !sim.structures.showSpheres;
    if (ImGui::MenuItem("Nuage d'Oort (modèle)", nullptr, sim.structures.showOort)) sim.structures.showOort = !sim.structures.showOort;
    if (ImGui::MenuItem("Gaz ionisé de la Voie lactée (régions HII)", nullptr, sim.showGas)) sim.showGas = !sim.showGas;
    if (ImGui::MenuItem("Nébuleuses planétaires et nuages de poussière", nullptr, sim.showNebulae)) sim.showNebulae = !sim.showNebulae;
    if (sim.cloneCount && ImGui::MenuItem("Incertitude : routes possibles des galaxies", nullptr, sim.showClones)) sim.showClones = !sim.showClones;
    ImGui::Separator();
    if (ImGui::MenuItem("Explications détaillées à l'écran", nullptr, ui.details)) ui.details = !ui.details;
    ImGui::EndPopup();
}

// La lumière dans laquelle on voit le ciel (de la radio au gamma).
inline void drawLightMenu(Sim& sim, UiState& ui) {
    ImGui::SetNextWindowPos(ui.goToAnchor, ImGuiCond_Appearing);
    if (!ImGui::BeginPopup("lumiere")) return;
    if (ImGui::MenuItem("Visible (étoiles mesurées)", nullptr, sim.skyBand < 0)) sim.skyBand = -1;
    ImGui::Separator();
    sectionLabel("Cartes du ciel mesurées, vues depuis la Terre");
    for (int k = 0; k < static_cast<int>(sim.skyBandLabels.size()); ++k)
        if (ImGui::MenuItem(sim.skyBandLabels[static_cast<size_t>(k)].c_str(), nullptr, sim.skyBand == k)) sim.skyBand = k;
    ImGui::Separator();
    smallNote("F2 / F3 : lumière précédente / suivante", theme::kFaint);
    ImGui::EndPopup();
}

// Exposition de l'image (le mode « 100 % mesuré / meilleur rendu » est en haut à droite).
// Accessibilité : taille du texte, contraste renforcé, mouvements réduits. Gardés d'un lancement à l'autre.
inline void drawAccessMenu(Sim& sim, UiState& ui) {
    ImGui::SetNextWindowPos(ui.goToAnchor, ImGuiCond_Appearing);
    if (!ImGui::BeginPopup("acces")) return;
    bool changed = false;
    sectionLabel("Taille du texte");
    const char* labels[3] = {"Normal", "Grand", "Très grand"};
    const float sizes[3] = {1.0f, 1.25f, kTexteMax};
    for (int k = 0; k < 3; ++k) {
        if (k) ImGui::SameLine();
        const bool on = std::fabs(gAccess.texte - sizes[k]) < 0.01f;
        if (on) ImGui::PushStyleColor(ImGuiCol_Button, theme::v4(theme::alpha(theme::kAccent, 0.30f)));
        if (ImGui::Button(labels[k])) {
            gAccess.texte = sizes[k];
            changed = true;
        }
        if (on) ImGui::PopStyleColor();
    }
    ImGui::Spacing();
    sectionLabel("Lecture");
    changed |= ImGui::Checkbox("Contraste renforcé", &gAccess.contraste);
    smallNote("Textes plus clairs, fonds presque opaques, bords visibles.", theme::kFaint);
    changed |= ImGui::Checkbox("Mouvements réduits", &gAccess.mouvementsReduits);
    smallNote("Vols courts vers les astres, pas de rotation automatique pendant les visites.", theme::kFaint);
    ImGui::Separator();
    smallNote("Raccourcis : Ctrl et + / Ctrl et − pour la taille du texte, Ctrl et 0 pour la taille par défaut (Grand).", theme::kFaint);
    if (changed) {
        applyAccess(sim, ui);
        saveAccess();
    }
    ImGui::EndPopup();
}

inline void drawExposureMenu(Sim& sim, UiState& ui) {
    ImGui::SetNextWindowPos(ui.goToAnchor, ImGuiCond_Appearing);
    if (!ImGui::BeginPopup("exposition")) return;
    sectionLabel("Exposition de l'image");
    if (ImGui::MenuItem("Exposition photo automatique", nullptr, sim.photoExposure)) sim.photoExposure = !sim.photoExposure;
    if (ImGui::MenuItem("Plus claire (+1 IL)")) sim.exposureEv += 1.0;
    if (ImGui::MenuItem("Plus sombre (−1 IL)")) sim.exposureEv -= 1.0;
    if (sim.exposureEv != 0 && ImGui::MenuItem("Revenir à la pose normale")) sim.exposureEv = 0;
    ImGui::Separator();
    smallNote("Change seulement l'affichage : l'éclat calculé des astres reste le même.", theme::kFaint);
    ImGui::EndPopup();
}

// Séparateur vertical fin entre deux groupes de la barre d'outils.
inline void toolbarDivider(const UiState& ui) {
    ImGui::SameLine(0, px(ui, 8));
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const float hh = ImGui::GetFrameHeight();
    ImGui::GetWindowDrawList()->AddLine({p.x, p.y + hh * 0.2f}, {p.x, p.y + hh * 0.8f}, theme::kLine, 1.0f);
    ImGui::Dummy({1, hh});
    ImGui::SameLine(0, px(ui, 8));
}

// Menu déroulant unique « Affichage » : regroupe proprement Lumière/spectre, Ceintures repères, Orbites,
// Couches, Exposition, Passé contraint, Panneaux, Visites et Accessibilité (plus d'icônes cryptiques éparpillées).
inline void drawDisplayMenu(Sim& sim, UiState& ui) {
    ImGui::SetNextWindowPos(ui.goToAnchor, ImGuiCond_Appearing);
    if (!ImGui::BeginPopup("affichage")) return;
    sectionLabel("Ciel & repères");
    if (!sim.skyBandLabels.empty() && ImGui::BeginMenu("Lumière / spectre (F2 / F3)")) {
        if (ImGui::MenuItem("Visible (étoiles mesurées)", nullptr, sim.skyBand < 0)) sim.skyBand = -1;
        ImGui::Separator();
        for (int k = 0; k < static_cast<int>(sim.skyBandLabels.size()); ++k)
            if (ImGui::MenuItem(sim.skyBandLabels[static_cast<size_t>(k)].c_str(), nullptr, sim.skyBand == k)) sim.skyBand = k;
        ImGui::EndMenu();
    }
    if (ImGui::MenuItem("Ceintures repères (Kuiper, astéroïdes, comètes)", nullptr, sim.asteroidBeltGuides))
        sim.asteroidBeltGuides = !sim.asteroidBeltGuides;
    if (ImGui::MenuItem("Orbite de l'astre suivi", nullptr, ui.showOrbit)) {
        ui.showOrbit = !ui.showOrbit;
        ui.orbitSyncFromUi = true;
    }
    if (ImGui::BeginMenu("Couches cosmiques")) {
        if (sim.structures.loaded && ImGui::MenuItem("Laniakea, flot et vides cosmiques", nullptr, sim.structures.showLarge))
            sim.structures.showLarge = !sim.structures.showLarge;
        if (sim.structures.loaded && sim.structures.showLarge &&
            ImGui::MenuItem("Vides et superamas lointains (sphères)", nullptr, sim.structures.showSpheres))
            sim.structures.showSpheres = !sim.structures.showSpheres;
        if (ImGui::MenuItem("Nuage d'Oort (modèle)", nullptr, sim.structures.showOort)) sim.structures.showOort = !sim.structures.showOort;
        if (ImGui::MenuItem("Gaz ionisé (régions HII)", nullptr, sim.showGas)) sim.showGas = !sim.showGas;
        if (ImGui::MenuItem("Nébuleuses et nuages de poussière", nullptr, sim.showNebulae)) sim.showNebulae = !sim.showNebulae;
        if (sim.cloneCount && ImGui::MenuItem("Incertitude : routes possibles des galaxies", nullptr, sim.showClones)) sim.showClones = !sim.showClones;
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Exposition")) {
        if (ImGui::MenuItem("Exposition photo automatique", nullptr, sim.photoExposure)) sim.photoExposure = !sim.photoExposure;
        if (ImGui::MenuItem("Plus claire (+1 IL)")) sim.exposureEv += 1.0;
        if (ImGui::MenuItem("Plus sombre (−1 IL)")) sim.exposureEv -= 1.0;
        if (sim.exposureEv != 0 && ImGui::MenuItem("Revenir à la pose normale")) sim.exposureEv = 0;
        ImGui::EndMenu();
    }
    ImGui::Separator();
    sectionLabel("Exploration & science");
    if (ImGui::MenuItem(ui.panelOpen ? "Fermer le panneau latéral" : "Panneau d'informations", "I", ui.panelOpen))
        ui.reqTogglePanel = true;
    if (ImGui::MenuItem("Cosmologie & Univers (Planck / DESI DR2)")) ui.reqPanelTab = 1;
    if (sim.passeContraint.pret() && ImGui::MenuItem("Passé contraint (−13,2 → −1 Ga)", nullptr, sim.inConstrainedPast())) {
        ui.reqConstrainedPast = true;
        ui.reqPastGa = -6.0;
        ui.reqPanelTab = 1;
    }
    if (ImGui::MenuItem(ui.tour >= 0 ? "Arrêter la visite guidée" : "Visites guidées…", nullptr, ui.tour >= 0 || ui.discover)) {
        if (ui.tour >= 0) ui.tour = -1;
        else ui.discover = !ui.discover;
    }
    if (ImGui::BeginMenu("Catalogue complet")) {
        goToMenuBodies(sim, ui);
        goToMenuProbes(sim, ui);
        ImGui::Separator();
        if (ImGui::BeginMenu("Éclipses de Soleil")) {
            const int next = nextEclipse(kStartYears);
            for (int k = 0; k < kEclipseCount; ++k)
                if (ImGui::MenuItem(kEclipses[k].label, k == next ? "la prochaine" : nullptr)) showEclipse(sim, ui, k);
            ImGui::EndMenu();
        }
        if (ImGui::MenuItem("Voie lactée vue de face")) faceOnGalaxy(sim, ui);
        if (ui.gwCount > 0 && ImGui::MenuItem("Ondes gravitationnelles", std::to_string(ui.gwCount).c_str())) ui.gwOpen = true;
        ImGui::EndMenu();
    }
    ImGui::Separator();
    sectionLabel("Lecture & accessibilité");
    if (ImGui::BeginMenu("Accessibilité")) {
        bool changed = false;
        const char* labels[3] = {"Normal", "Grand", "Très grand"};
        const float sizes[3] = {1.0f, 1.25f, kTexteMax};
        for (int k = 0; k < 3; ++k) {
            const bool on = std::fabs(gAccess.texte - sizes[k]) < 0.01f;
            if (ImGui::MenuItem(labels[k], nullptr, on)) {
                gAccess.texte = sizes[k];
                changed = true;
            }
        }
        ImGui::Separator();
        if (ImGui::MenuItem("Contraste renforcé (AAA)", nullptr, gAccess.contraste)) {
            gAccess.contraste = !gAccess.contraste;
            changed = true;
        }
        if (ImGui::MenuItem("Mouvements réduits", nullptr, gAccess.mouvementsReduits)) {
            gAccess.mouvementsReduits = !gAccess.mouvementsReduits;
            changed = true;
        }
        if (changed) {
            applyAccess(sim, ui);
            saveAccess();
        }
        ImGui::EndMenu();
    }
    if (ImGui::MenuItem("Explications détaillées à l'écran", nullptr, ui.details)) ui.details = !ui.details;
    if (!sim.calcStates.empty() && ImGui::MenuItem("Comment c'est obtenu…", nullptr, ui.howOpen)) ui.howOpen = !ui.howOpen;
    if (!sim.tasks.empty() && ImGui::MenuItem("Calculs de fond du PC…", nullptr, ui.tasksOpen)) ui.tasksOpen = !ui.tasksOpen;
    ImGui::EndPopup();
}

// En haut à gauche : barre supérieure ultra-épurée en verre fumé
// (astre suivi + retour si historique | recherche + catégories 1 clic | fil d'échelles 1 clic | Affichage · Cinéma · ?).
inline void drawTopLeft(Sim& sim, UiState& ui, ImGuiWindowFlags fixed) {
    ImGui::SetNextWindowPos({px(ui, 12), px(ui, 12)});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {px(ui, 9), px(ui, 6)});
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {px(ui, 5), px(ui, 5)});
    ImGui::Begin("chercher", nullptr, fixed);
    cardShadow();
    const float hh = ImGui::GetFrameHeight();

    // 1. Bouton Retour (uniquement si historique non vide) + pilule Astre suivi & distance (clic = panneau d'infos).
    if (!sim.history.empty()) {
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, hh * 0.5f);
        if (iconButton("retour", ico::kBack, "←", "Vue précédente (Retour arrière)", false, hh)) {
            ui.tour = -1;
            sim.back();
        }
        ImGui::PopStyleVar();
        ImGui::SameLine(0, px(ui, 5));
    }
    if (sim.focus >= 0 && sim.focus < static_cast<int>(sim.bodies.size())) {
        const Body& fb = sim.bodies[static_cast<size_t>(sim.focus)];
        const std::string tag = fb.name + (sim.flying ? " …" : (" · " + frDistance(sim.dist)));
        ImGui::PushStyleColor(ImGuiCol_Button, theme::v4(theme::alpha(theme::kAccent, ui.panelOpen ? 0.24f : 0.14f)));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, theme::v4(theme::alpha(theme::kAccent, 0.30f)));
        ImGui::PushStyleColor(ImGuiCol_Text, theme::v4(theme::kAccent));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, hh * 0.5f);
        if (ImGui::Button(tag.c_str())) {
            if (ui.panelOpen) ui.reqTogglePanel = true;
            else ui.reqPanelTab = 0;
        }
        ImGui::PopStyleVar();
        ImGui::PopStyleColor(3);
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
            ImGui::SetTooltip("Astre suivi · Clic pour ouvrir ou fermer sa fiche (touche I)");
        toolbarDivider(ui);
    }

    // 2. Champ de recherche élégant (clic = ouvre les catégories en 1 clic).
    const ImVec2 at = ImGui::GetCursorScreenPos();
    const bool wideSearch = ui.search[0] != 0 || ui.searchMenuOpen || ui.focusSearch;
    ImGui::SetNextItemWidth(px(ui, wideSearch ? 220 : 165));
    if (ui.focusSearch) {
        ImGui::SetKeyboardFocusHere();
        ui.focusSearch = false;
    }
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {px(ui, gIcons ? 30 : 10), ImGui::GetStyle().FramePadding.y});
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, hh * 0.5f);
    const bool entered = ImGui::InputTextWithHint("##q", "Chercher un astre…", ui.search, sizeof(ui.search),
                                                  ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_EscapeClearsAll | ImGuiInputTextFlags_CallbackAlways, moveCursorToEnd, &ui);
    ImGui::PopStyleVar(2);
    const bool active = ImGui::IsItemActive();
    if (ImGui::IsItemActivated() || (ImGui::IsItemHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Left))) ui.searchMenuOpen = true;
    if (ImGui::IsItemEdited()) ui.searchSel = 0;
    if (ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
        ui.search[0] = 0;
        ui.searchMenuOpen = false;
    }
    if (gIcons)
        ImGui::GetWindowDrawList()->AddText({at.x + px(ui, 10), at.y + ImGui::GetStyle().FramePadding.y}, active || ui.searchMenuOpen ? theme::kAccent : theme::kMuted, ico::kSearch);

    // 3. Fil d'échelles cliquable intégré en 1 clic (adaptatif selon la largeur libre).
    toolbarDivider(ui);
    {
        double dists[kScaleCount];
        for (int k = 0; k < kScaleCount; ++k) dists[k] = kScales[k].distLy;
        const int activeScale = std::clamp(static_cast<int>(std::lround(ui_outils::positionEchelle(sim.dist, dists, kScaleCount))), 0, kScaleCount - 1);
        const float dispW = ImGui::GetIO().DisplaySize.x;
        const bool compactScales = dispW > 0 && dispW < px(ui, 1380);
        const bool dropdownScales = dispW > 0 && dispW < px(ui, 1020);
        static const char* const kShortScale[] = {"Solaire", "Étoiles", "Voie lactée", "Local", "Univers"};
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, hh * 0.5f);
        if (dropdownScales) {
            ImGui::PushStyleColor(ImGuiCol_Button, theme::v4(theme::alpha(theme::kAccent, 0.16f)));
            ImGui::PushStyleColor(ImGuiCol_Text, theme::v4(theme::kAccent));
            const std::string curLbl = std::string(kScales[activeScale].label) + " ▾";
            if (ImGui::Button(curLbl.c_str())) popupUnder(ui, "echelles-menu");
            ImGui::PopStyleColor(2);
            ImGui::SetNextWindowPos(ui.goToAnchor, ImGuiCond_Appearing);
            if (ImGui::BeginPopup("echelles-menu")) {
                sectionLabel("Échelles (touches 1 à 5)");
                for (int k = 0; k < kScaleCount; ++k) {
                    const char key[2] = {static_cast<char>('1' + k), 0};
                    if (ImGui::MenuItem(kScales[k].label, key, k == activeScale)) flyToScale(sim, ui, k);
                }
                ImGui::EndPopup();
            }
        } else {
            ImGui::PushFont(gFontSmall ? gFontSmall : ImGui::GetFont());
            ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {px(ui, 8), ImGui::GetStyle().FramePadding.y});
            for (int k = 0; k < kScaleCount; ++k) {
                if (k > 0) ImGui::SameLine(0, px(ui, 2));
                const bool on = k == activeScale;
                if (on) {
                    ImGui::PushStyleColor(ImGuiCol_Button, theme::v4(theme::alpha(theme::kAccent, 0.22f)));
                    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, theme::v4(theme::alpha(theme::kAccent, 0.34f)));
                    ImGui::PushStyleColor(ImGuiCol_Text, theme::v4(theme::kAccent));
                } else {
                    ImGui::PushStyleColor(ImGuiCol_Button, theme::v4(IM_COL32(255, 255, 255, 0)));
                    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, theme::v4(theme::kHover));
                    ImGui::PushStyleColor(ImGuiCol_Text, theme::v4(theme::kMuted));
                }
                const char* lbl = compactScales ? kShortScale[k] : kScales[k].label;
                if (ImGui::Button(lbl)) flyToScale(sim, ui, k);
                ImGui::PopStyleColor(3);
                if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
                    ImGui::SetTooltip("%s (touche %d)", kScales[k].label, k + 1);
            }
            ImGui::PopStyleVar();
            ImGui::PopFont();
        }
        ImGui::PopStyleVar();
    }

    // 4. Trois contrôles propres à droite : Affichage, Cinéma (H), Aide (?).
    toolbarDivider(ui);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, hh * 0.5f);
    {
        const bool affOpen = ImGui::IsPopupOpen("affichage");
        if (affOpen) {
            ImGui::PushStyleColor(ImGuiCol_Button, theme::v4(theme::kAccentSoft));
            ImGui::PushStyleColor(ImGuiCol_Text, theme::v4(theme::kAccent));
        }
        const std::string affLbl = gIcons ? (std::string(ico::kLayers) + " Affichage") : std::string("Affichage");
        if (ImGui::Button(affLbl.c_str())) popupUnder(ui, "affichage");
        if (affOpen) ImGui::PopStyleColor(2);
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
            ImGui::SetTooltip("Affichage : lumière/spectre, ceintures repères, orbites, exposition, passé contraint, accessibilité");
    }
    if (ui.keepGoTo) ui.goToAnchor = {ImGui::GetItemRectMin().x, ImGui::GetItemRectMax().y + px(ui, 6)};
    ImGui::SameLine(0, px(ui, 4));
    {
        if (ui.cinema) {
            ImGui::PushStyleColor(ImGuiCol_Button, theme::v4(theme::kAccentSoft));
            ImGui::PushStyleColor(ImGuiCol_Text, theme::v4(theme::kAccent));
        }
        const std::string cinLbl = gIcons ? (std::string(ico::kEye) + " H") : std::string("Cinéma (H)");
        if (ImGui::Button(cinLbl.c_str())) ui.cinema = !ui.cinema;
        if (ui.cinema) ImGui::PopStyleColor(2);
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
            ImGui::SetTooltip("Mode cinéma : masquer toute l'interface (touche H)");
    }
    ImGui::SameLine(0, px(ui, 4));
    if (iconButton("aide", ico::kHelp, "?", "Commandes et navigation WASD / ZQSD (F1)", ui.help, hh)) ui.help = !ui.help;
    ImGui::PopStyleVar();
    ui.searchRight = ImGui::GetItemRectMax().x;
    if (!ImGui::GetIO().WantTextInput && ImGui::IsKeyPressed(ImGuiKey_F4, false)) sim.bestLook = !sim.bestLook;

    drawDisplayMenu(sim, ui);
    drawGoToMenu(sim, ui);
    drawLayersMenu(sim, ui);
    drawLightMenu(sim, ui);
    drawExposureMenu(sim, ui);
    drawAccessMenu(sim, ui);

    // Tiroir sous la barre : résultats de recherche ou onglets de raccourcis par catégorie.
    if (ui.search[0]) {
        drawSearchResults(sim, ui, active, entered);
    } else if (ui.searchMenuOpen) {
        drawSuggestions(sim, ui);
        if (ImGui::IsMouseClicked(ImGuiMouseButton_Left) &&
            !ImGui::IsWindowHovered(ImGuiHoveredFlags_RootAndChildWindows | ImGuiHoveredFlags_AllowWhenBlockedByPopup)) {
            ui.searchMenuOpen = false;
        }
    }
    ui.toolbarBottom = ImGui::GetWindowPos().y + ImGui::GetWindowHeight();
    ImGui::End();
    ImGui::PopStyleVar(2);
}

}  // namespace univers