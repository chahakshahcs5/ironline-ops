#include "ui/menus/MenuRoutes.hpp"
#include "ui/widgets/UiTheme.hpp"

#include <algorithm>
#include <cstdio>
#include <imgui.h>

namespace game::ui::menus {

using namespace game::ui::widgets;

void RenderMapEditorOverlay(const SessionUiContext& ctx) {
    const ResponsiveLayout rl = ComputeResponsiveLayout(ctx.mobileInput.TouchControlsEnabled());
    const float topBarW = ComputeScreenModalSize(0.92f, 0.25f, 340.0f, 80.0f, rl.margin).x;
    ImGui::SetNextWindowPos(ImVec2(rl.vpSize.x * 0.5f, rl.margin), ImGuiCond_Always, ImVec2(0.5f, 0.0f));
    ImGui::SetNextWindowSize(ImVec2(topBarW, 0.0f), ImGuiCond_Always);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.05f, 0.06f, 0.08f, 0.90f));
    if (ImGui::Begin("##MapEditorTopBar", nullptr,
            ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_AlwaysAutoResize)) {
        DrawBadgePill("3D ARENA EDITOR", kAmber, ImVec4(0.05f, 0.06f, 0.08f, 1.0f));
        ImGui::SameLine();
        ImGui::SetNextItemWidth(ScaledUiPx(190.0f));
        if (ImGui::BeginCombo("##EditorArenaSwitch", ctx.mapConfig.displayName.c_str())) {
            for (const auto& ar : ctx.arenaCatalog.Arenas()) {
                const bool unlocked = ar.IsUnlocked(ctx.profile.offlineXp);
                char rowLbl[128];
                if (unlocked) {
                    std::snprintf(rowLbl, sizeof(rowLbl), "%s", ar.name.c_str());
                } else {
                    std::snprintf(rowLbl, sizeof(rowLbl), "%s (LOCKED %llu XP)", ar.name.c_str(), static_cast<unsigned long long>(ar.requiredXp));
                }
                const bool isSel = (ctx.mapConfig.id == ar.id);
                ImGui::BeginDisabled(!unlocked);
                if (ImGui::Selectable(rowLbl, isSel) && ctx.mapEditor.onSwitchEditorMap) {
                    ctx.mapEditor.onSwitchEditorMap(ar.mapPath);
                }
                ImGui::EndDisabled();
            }
            ImGui::EndCombo();
        }
        ImGui::SameLine();
        ImGui::TextColored(kZincText, "Props %zu · Spawns %zu · Zones %zu",
            ctx.mapEditor.customPropCount,
            ctx.mapEditor.spawnCount,
            ctx.mapEditor.objectiveCount);
        ImGui::SameLine();

        const bool hasAimed = (ctx.mapEditor.hoveredPropIndex >= 0);
        ImGui::BeginDisabled(!hasAimed);
        ImGui::PushStyleColor(ImGuiCol_Button, hasAimed ? ImVec4(0.42f, 0.14f, 0.14f, 0.96f) : ImVec4(0.14f, 0.16f, 0.20f, 0.70f));
        if (ImGui::Button("DEL [X]", ImVec2(ScaledUiPx(74.0f), ScaledBtnH(28.0f)))) {
            if (ctx.mapEditor.onDeleteAimedProp) ctx.mapEditor.onDeleteAimedProp();
        }
        ImGui::PopStyleColor();
        ImGui::EndDisabled();
        ImGui::SameLine();

        if (ImGui::Button("UNDO", ImVec2(ScaledUiPx(64.0f), ScaledBtnH(28.0f)))) {
            if (ctx.mapEditor.onUndoProp) ctx.mapEditor.onUndoProp();
        }
        ImGui::SameLine();
        if (ImGui::Button("CLEAR", ImVec2(ScaledUiPx(68.0f), ScaledBtnH(28.0f)))) {
            if (ctx.mapEditor.onClearCustomProps) ctx.mapEditor.onClearCustomProps();
        }
        ImGui::SameLine();
        ImGui::PushStyleColor(ImGuiCol_Text, kMint);
        if (ImGui::Button("SAVE JSON", ImVec2(ScaledUiPx(96.0f), ScaledBtnH(28.0f)))) {
            if (ctx.mapEditor.onSaveCustomMap) ctx.mapEditor.onSaveCustomMap();
        }
        ImGui::PopStyleColor();
        ImGui::SameLine();
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.14f, 0.28f, 0.36f, 0.96f));
        if (ImGui::Button("REBUILD NAV", ImVec2(ScaledUiPx(104.0f), ScaledBtnH(28.0f)))) {
            if (ctx.mapEditor.onRebuildNavMesh) ctx.mapEditor.onRebuildNavMesh();
        }
        ImGui::PopStyleColor();
        ImGui::SameLine();
        ImGui::PushStyleColor(ImGuiCol_Button, kAmber);
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.05f, 0.06f, 0.08f, 1.0f));
        if (ImGui::Button("TEST PLAY", ImVec2(ScaledUiPx(96.0f), ScaledBtnH(28.0f)))) {
            if (ctx.mapEditor.onTestPlayMap) ctx.mapEditor.onTestPlayMap();
        }
        ImGui::PopStyleColor(2);
        ImGui::SameLine();
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.32f, 0.10f, 0.12f, 0.96f));
        if (ImGui::Button("EXIT", ImVec2(ScaledUiPx(68.0f), ScaledBtnH(28.0f)))) {
            if (ctx.mapEditor.onExitEditor) ctx.mapEditor.onExitEditor();
        }
        ImGui::PopStyleColor();

        ImGui::TextDisabled("RMB+WASD/Space/Ctrl: Fly  |  Q/E/R: Rotate  |  [/]: Height  |  G: Grid Snap  |  X: Delete Aimed  |  LMB: Place");
        if (!ctx.mapEditor.statusMsg.empty()) {
            ImGui::SameLine();
            ImGui::TextColored(kMint, "  //  %s", ctx.mapEditor.statusMsg.c_str());
        }
    }
    ImGui::End();
    ImGui::PopStyleColor();

    // Compact left palette dock
    const float paletteW = ScaledUiPx(276.0f);
    ImGui::SetNextWindowPos(ImVec2(rl.margin, rl.margin + ScaledUiPx(78.0f)), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(paletteW, 0.0f), ImGuiCond_Always);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.05f, 0.06f, 0.08f, 0.90f));
    if (ImGui::Begin("##MapEditorPalette", nullptr,
            ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextColored(kAmber, "ASSET PALETTE");
        ImGui::Separator();

        // Category Filter Tabs: 0=ALL, 1=COVER, 2=STRUCT, 3=HAZARD, 4=ZONES
        static constexpr const char* kCatNames[5] = {"ALL", "COVER", "STRUCT", "HAZARD", "ZONES"};
        const float catW = (paletteW - 28.0f) / 5.0f;
        for (int c = 0; c < 5; ++c) {
            if (DrawTabButton(kCatNames[c], ctx.mapEditor.categoryFilter == c, catW, 24.0f)) {
                if (ctx.mapEditor.onSetCategoryFilter) ctx.mapEditor.onSetCategoryFilter(c);
            }
            if (c < 4) ImGui::SameLine(0.0f, 3.0f);
        }
        ImGui::Spacing();

        struct PaletteEntry { int id; const char* label; int category; };
        static constexpr PaletteEntry kPaletteEntries[18] = {
            {0,  "Concrete Barrier",         1},
            {1,  "Supply Crate",             1},
            {2,  "Blue Cargo Container",     2},
            {3,  "Red Cargo Container",      2},
            {4,  "Fortified Fence",          2},
            {5,  "Chainlink Security Fence", 2},
            {6,  "Industrial Metal Rack",    2},
            {7,  "Botanical Planter Box",    1},
            {8,  "Conservatory Hedge",       1},
            {9,  "Explosive Fuel Barrel",    3},
            {10, "Propane Tank Hazard",      3},
            {11, "CO2 Fire Extinguisher",    3},
            {12, "EMP Overload Generator",   3},
            {13, "Security Camera Node",     3},
            {14, "Streetlight Pylon",        2},
            {15, "Team Blue Spawn",          4},
            {16, "Team Red Spawn",           4},
            {17, "Objective Zone",           4}
        };
        if (ImGui::BeginChild("##MapPaletteScroll", ImVec2(paletteW - 16.0f, ScaledUiPx(240.0f)), false)) {
            for (const auto& entry : kPaletteEntries) {
                if (ctx.mapEditor.categoryFilter != 0 && entry.category != ctx.mapEditor.categoryFilter) {
                    continue;
                }
                if (DrawTabButton(entry.label, ctx.mapEditor.selectedPalette == entry.id, paletteW - 28.0f, 24.0f)) {
                    if (ctx.mapEditor.onSelectPalette) ctx.mapEditor.onSelectPalette(entry.id);
                }
            }
        }
        ImGui::EndChild();

        ImGui::Spacing();
        ImGui::Separator();
        float yaw = ctx.mapEditor.placeYawDeg;
        if (ImGui::SliderFloat("Yaw", &yaw, 0.0f, 360.0f, "%.0f deg")) {
            if (ctx.mapEditor.onSetYawDeg) ctx.mapEditor.onSetYawDeg(yaw);
        }
        float sc = ctx.mapEditor.placeScale;
        if (ImGui::SliderFloat("Scale", &sc, 0.5f, 2.0f, "%.2fx")) {
            if (ctx.mapEditor.onSetScale) ctx.mapEditor.onSetScale(sc);
        }
        float elev = ctx.mapEditor.heightOffsetMeters;
        if (ImGui::SliderFloat("Elev", &elev, -2.0f, 6.0f, "%.1f m")) {
            if (ctx.mapEditor.onSetHeightOffset) ctx.mapEditor.onSetHeightOffset(elev);
        }
        ImGui::TextDisabled("Grid Snap:");
        ImGui::SameLine();
        const float sn = ctx.mapEditor.gridSnapMeters;
        if (DrawTabButton("FREE", sn < 0.1f, ScaledUiPx(48.0f), 22.0f) && ctx.mapEditor.onSetGridSnap) ctx.mapEditor.onSetGridSnap(0.0f);
        ImGui::SameLine(0.0f, 4.0f);
        if (DrawTabButton("0.5m", sn >= 0.4f && sn < 0.8f, ScaledUiPx(48.0f), 22.0f) && ctx.mapEditor.onSetGridSnap) ctx.mapEditor.onSetGridSnap(0.5f);
        ImGui::SameLine(0.0f, 4.0f);
        if (DrawTabButton("1.0m", sn >= 0.8f, ScaledUiPx(48.0f), 22.0f) && ctx.mapEditor.onSetGridSnap) ctx.mapEditor.onSetGridSnap(1.0f);

        if (ImGui::Button("PLACE AT CROSSHAIR", ImVec2(-1.0f, ScaledBtnH(28.0f)))) {
            if (ctx.mapEditor.onPlaceAtCursor) ctx.mapEditor.onPlaceAtCursor();
        }
        if (ctx.mapEditor.hoveredPropIndex >= 0) {
            ImGui::TextColored(kCoral, "Aimed: %s [Press X to Delete]", ctx.mapEditor.hoveredPropLabel.c_str());
        } else if (ctx.mapEditor.hasCursorHit) {
            ImGui::TextDisabled("Target: (%.1f, %.1f, %.1f)",
                ctx.mapEditor.cursorPos.x, ctx.mapEditor.cursorPos.y, ctx.mapEditor.cursorPos.z);
        } else {
            ImGui::TextColored(kCoral, "Aim at arena floor or cover");
        }
    }
    ImGui::End();
    ImGui::PopStyleColor();

    // Subtle viewport placement crosshair
    ImDrawList* bg = ImGui::GetBackgroundDrawList();
    const ImVec2 c(rl.vpSize.x * 0.5f, rl.vpSize.y * 0.5f);
    const ImU32 retCol = ctx.mapEditor.hoveredPropIndex >= 0
        ? IM_COL32(250, 90, 85, 235)
        : (ctx.mapEditor.hasCursorHit ? IM_COL32(72, 232, 185, 220) : IM_COL32(245, 158, 11, 180));
    bg->AddCircle(c, 6.0f, retCol, 16, 1.5f);
    bg->AddLine(ImVec2(c.x - 10.0f, c.y), ImVec2(c.x - 4.0f, c.y), retCol, 1.5f);
    bg->AddLine(ImVec2(c.x + 4.0f, c.y), ImVec2(c.x + 10.0f, c.y), retCol, 1.5f);
    bg->AddLine(ImVec2(c.x, c.y - 10.0f), ImVec2(c.x, c.y - 4.0f), retCol, 1.5f);
    bg->AddLine(ImVec2(c.x, c.y + 4.0f), ImVec2(c.x, c.y + 10.0f), retCol, 1.5f);
}

} // namespace game::ui::menus
