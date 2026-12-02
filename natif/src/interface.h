// Appli PC « Univers » : ce qui est écrit et cliquable à l'écran (Dear ImGui). Point d'entrée : drawInterface.
// Le code est rangé en fichiers, dans l'ordre où ils s'appuient l'un sur l'autre :
//   interface_base.h (style, état, échelle, orbites et noms, clavier), interface_recherche.h (recherche, « Aller à »),
//   interface_temps.h (barre du temps, valeurs d'un astre), interface_bas.h (bas de l'écran, accueil, visite, aide, complétude),
//   interface_panneau.h (panneau d'information à droite : astre, univers, réglages) et interface_frise.h (frise du temps).
#pragma once
#include "interface_champ.h"
#include "interface_frise.h"
#include "interface_echelle.h"

namespace univers {

// ---------------------------------------------------------------- tout

// Dessine toute l'interface pour cette image et applique ce qu'on y fait. Rend toujours -1 : les vols vers un astre
// sont lancés ici (Sim::flyTo), pas par l'appelant.
inline int drawInterface(Sim& sim, UiState& ui, const Camera& cam, float w, float h) {
    applyScale(ui, h);
    firstFrame(sim, ui);
    if (sim.touched && ui.welcome && ui.tour < 0 && std::getenv("UNIVERS_ECRAN") == nullptr) ui.welcome = false;      // on a pris la main
    const ImGuiWindowFlags fixed = ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoTitleBar |
                                   ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings;
    ImGuiIO& io = ImGui::GetIO();
    // Mode cinéma (touche H) : masque toute l'interface sauf une pastille discrète en haut à droite.
    if (ui.cinema) {
        handleKeys(sim, ui);
        lightKeys(sim);
        gBac.panelLeft = w;
        gBac.friseTop = h;
        ui.dockTop = h;
        ui.dockLeft = w;
        ui.completenessBottom = 0.0f;
        ImGui::SetNextWindowPos({w - px(ui, 12), px(ui, 12)}, 0, {1.0f, 0.0f});
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {px(ui, 8), px(ui, 4)});
        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, px(ui, 12));
        ImGui::PushStyleColor(ImGuiCol_WindowBg, theme::v4(theme::alpha(theme::kSurface, 0.55f)));
        ImGui::Begin("cinema-pill", nullptr, fixed);
        ImGui::PushFont(gFontSmall ? gFontSmall : ImGui::GetFont());
        if (ImGui::SmallButton("H · Quitter cinéma")) ui.cinema = false;
        ImGui::PopFont();
        ImGui::End();
        ImGui::PopStyleColor();
        ImGui::PopStyleVar(2);
        return -1;
    }
    // Bas de l'écran : la barre flottante compacte (temps + mini-frise) prend ~70 px ; le reste se cale au-dessus.
    const float dockReserve = ImGui::GetFontSize() * 2.0f + px(ui, 46);
    const float hUp = h - dockReserve;

    drawOrbits(sim, ui, cam, w, h);
    drawObjectOrbit(sim, ui, cam, w, h);
    const bool dragging = ImGui::IsMouseDragging(ImGuiMouseButton_Left, 4.0f);
    const int hovered = io.WantCaptureMouse || dragging ? -1 : pickBody(sim, ui, cam, w, h, io.MousePos);
    drawLabels(sim, ui, cam, w, h, hovered);
    drawArmLabels(sim, ui, cam, w, h);
    clickArmTracer(sim, ui, cam, w, h, hovered);
    clickAsteroid(sim, ui, cam, w, h, hovered);
    if (hovered >= 0) {
        ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        hoverTooltip(sim, cam, hovered);
        const ImVec2 drag = ImGui::GetMouseDragDelta(ImGuiMouseButton_Left, 4.0f);
        if (ImGui::IsMouseReleased(ImGuiMouseButton_Left) && drag.x == 0 && drag.y == 0) {
            goToBody(sim, ui, hovered);
            gBac.open = true;      // un astre choisi : son panneau s'ouvre
            gBac.tab = 0;
        }
    }
    handleKeys(sim, ui);
    drawTour(sim, ui, std::min(gBac.panelLeft, w), hUp, fixed);
    drawTopLeft(sim, ui, fixed);
    lightKeys(sim);
    // En haut à droite : mode de vue et complétude, puis les calculs en cours ; le panneau de l'astre se cale dessous.
    drawCompleteness(sim, ui, w, fixed);
    drawHow(sim, ui, w, fixed);
    const float panelTop = std::max(px(ui, 82), ui.completenessBottom + px(ui, 8));
    drawPanel(sim, ui, cam, w, h, panelTop, hUp);
    // En bas : barre flottante compacte centrée (lecteur du temps + mini-frise).
    const float freeRight = std::min(gBac.panelLeft, w);
    drawCompactTimeDock(sim, ui, 0.0f, freeRight, h, fixed);
    const float bottomSafe = std::min(hUp, gBac.friseTop - px(ui, 6));
    drawStatus(sim, ui, w, fixed);
    drawScaleLadder(sim, ui, h, fixed);
    drawLightLegend(sim, ui, freeRight, bottomSafe, fixed);
    drawArmCard(sim, ui, cam, freeRight, bottomSafe, fixed);
    drawWelcome(sim, ui, freeRight, bottomSafe, fixed);
    drawDiscover(sim, ui, freeRight, h);
    drawHelp(ui, w, h);
    drawGravWaves(ui, w, bottomSafe);
    drawFieldChip(sim, ui, freeRight, bottomSafe, fixed);
    return -1;
}

}  // namespace univers