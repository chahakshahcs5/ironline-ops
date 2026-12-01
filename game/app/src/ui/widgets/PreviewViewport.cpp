#include "ui/widgets/PreviewViewport.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <imgui.h>

#include "ui/widgets/UiTheme.hpp"

namespace game::ui::widgets {

namespace {
void DrawRenderTargetViewport(
    uint16_t texIdx,
    bool obl,
    float width,
    float height,
    const char* id,
    ArmoryPreviewState* interactiveOrbit,
    bool isFirstPersonView) {
    if (texIdx == 0) {
        return;
    }
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.055f, 0.064f, 0.085f, 1.0f));
    ImGui::BeginChild(id, ImVec2(width, height), ImGuiChildFlags_Borders,
        ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    const float w = ImGui::GetContentRegionAvail().x;
    const float h = ImGui::GetContentRegionAvail().y;
    const ImVec2 imgPos = ImGui::GetCursorScreenPos();
    const ImVec2 imgSize(std::max(10.0f, w), std::max(10.0f, h));
    ImGui::Image(
        static_cast<ImTextureID>(static_cast<uintptr_t>(texIdx + 1u)),
        imgSize,
        ImVec2(0.0f, obl ? 1.0f : 0.0f),
        ImVec2(1.0f, obl ? 0.0f : 1.0f));

    if (interactiveOrbit && !isFirstPersonView) {
        ImGui::SetCursorScreenPos(imgPos);
        ImGui::InvisibleButton("##StudioOrbitHandle", imgSize);
        const ImGuiIO& io = ImGui::GetIO();
        if (ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left, 1.0f)) {
            interactiveOrbit->manualOrbitActive = true;
            interactiveOrbit->yawOffsetDeg += io.MouseDelta.x * 0.65f;
            interactiveOrbit->pitchOffsetDeg += io.MouseDelta.y * 0.65f;
        }
        if (ImGui::IsItemHovered()) {
            if (std::abs(io.MouseWheel) > 0.01f) {
                interactiveOrbit->zoomScale = std::clamp(
                    interactiveOrbit->zoomScale + io.MouseWheel * 0.12f, 0.55f, 2.25f);
            }
            if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
                interactiveOrbit->manualOrbitActive = false;
                interactiveOrbit->yawOffsetDeg = 0.0f;
                interactiveOrbit->pitchOffsetDeg = 0.0f;
                interactiveOrbit->zoomScale = 1.0f;
            }
        }
    }

    // Studio framing: subtle technical backdrop ticks, edge falloff, corner brackets, and control hint.
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const ImVec2 iMin = imgPos;
    const ImVec2 iMax(imgPos.x + imgSize.x, imgPos.y + imgSize.y);
    const float iw = iMax.x - iMin.x;
    const float ih = iMax.y - iMin.y;
    if (iw > 20.0f && ih > 20.0f) {
        const float falloff = std::min(34.0f, ih * 0.24f);
        DrawVerticalGradient(draw, ImVec2(iMin.x, iMin.y), ImVec2(iMax.x, iMin.y + falloff),
            IM_COL32(8, 10, 15, 115), IM_COL32(8, 10, 15, 0));
        DrawVerticalGradient(draw, ImVec2(iMin.x, iMax.y - falloff), iMax,
            IM_COL32(8, 10, 15, 0), IM_COL32(8, 10, 15, 155));

        const float cx = (iMin.x + iMax.x) * 0.5f;
        const float cy = (iMin.y + iMax.y) * 0.5f;
        draw->AddLine(ImVec2(cx - 14.0f, cy), ImVec2(cx + 14.0f, cy), IM_COL32(255, 255, 255, 20), 1.0f);
        draw->AddLine(ImVec2(cx, cy - 10.0f), ImVec2(cx, cy + 10.0f), IM_COL32(255, 255, 255, 20), 1.0f);

        DrawCornerBrackets(draw, ImVec2(iMin.x + 5.0f, iMin.y + 5.0f), ImVec2(iMax.x - 5.0f, iMax.y - 5.0f),
            IM_COL32(245, 158, 11, 165), 13.0f, 1.5f);

        const char* topTag = isFirstPersonView
            ? "1P COMBAT VIEW  //  LIVE"
            : ((interactiveOrbit && interactiveOrbit->manualOrbitActive)
                ? "STUDIO 3D  //  MANUAL ORBIT"
                : "STUDIO 3D  //  LIVE");
        DrawCrispText(draw, nullptr, 14.5f, ImVec2(iMin.x + 12.0f, iMin.y + 9.0f),
            isFirstPersonView ? kU32Mint : IM_COL32(245, 158, 11, 230), topTag);

        if (interactiveOrbit && !isFirstPersonView && iw > 210.0f) {
            char hint[56];
            if (interactiveOrbit->manualOrbitActive || std::abs(interactiveOrbit->zoomScale - 1.0f) > 0.03f) {
                std::snprintf(hint, sizeof(hint), "ZOOM %.1fx  ·  DBL-CLICK RESET", interactiveOrbit->zoomScale);
            } else {
                std::snprintf(hint, sizeof(hint), "DRAG ROTATE  ·  SCROLL ZOOM");
            }
            DrawCrispText(draw, nullptr, 13.0f, ImVec2(iMin.x + 12.0f, iMax.y - 22.0f),
                IM_COL32(198, 206, 220, 185), hint);
        }
    }
    ImGui::EndChild();
    ImGui::PopStyleColor();
}
} // namespace

void DrawWeaponShowcaseViewport(const SessionUiContext& ctx, float width, float height) {
    if (!ctx.renderer || !ctx.renderer->HasPreviewTexture()) return;
    const bool is1p = ctx.previewGameView &&
        (ctx.storeTab == StoreTab::Weapons || ctx.storeTab == StoreTab::Gunsmith);
    DrawRenderTargetViewport(
        ctx.renderer->PreviewTextureHandleIdx(),
        ctx.renderer->OriginBottomLeft(),
        width,
        height,
        "##WeaponShowcase",
        &ctx.armoryPreview,
        is1p);
}

void DrawOperatorShowcaseViewport(const SessionUiContext& ctx, float width, float height) {
    if (!ctx.renderer || !ctx.renderer->HasPreviewTexture()) return;
    DrawRenderTargetViewport(
        ctx.renderer->PreviewTextureHandleIdx(),
        ctx.renderer->OriginBottomLeft(),
        width,
        height,
        "##OperatorShowcase",
        &ctx.armoryPreview,
        false);
}

void DrawMapShowcaseViewport(const SessionUiContext& ctx, float width, float height) {
    if (!ctx.renderer || !ctx.renderer->HasMapPreviewTexture()) return;
    DrawRenderTargetViewport(
        ctx.renderer->MapPreviewTextureHandleIdx(),
        ctx.renderer->OriginBottomLeft(),
        width,
        height,
        "##MapShowcase",
        &ctx.mapPreview,
        false);
}

} // namespace game::ui::widgets
