#include "ui/hud/GameHud.hpp"
#include "ui/widgets/UiTheme.hpp"
#include "engine/physics/PhysicsLayers.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <imgui.h>

namespace game::ui::hud {

using widgets::DrawChamferedSlab;
using widgets::DrawCrispText;
using widgets::SubFont;
using widgets::kU32Coral;
using widgets::kU32IceWhite;
using widgets::kU32Mint;
using widgets::kU32ObsidianBg;

void GameHud::RenderScopeOverlay(const SessionUiContext& ctx) const {
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImDrawList* draw = ImGui::GetBackgroundDrawList();
    const ImVec2 center(vp->Size.x * 0.5f, vp->Size.y * 0.5f);
    const float radius = std::min(vp->Size.x, vp->Size.y) * 0.42f;
    const bool thermal = ctx.cameraRig.IsThermalEnabled();

    if (thermal) {
        draw->AddCircleFilled(center, radius, IM_COL32(12, 54, 48, 72), 96);
    }

    const ImU32 maskCol = thermal ? IM_COL32(4, 12, 14, 224) : IM_COL32(6, 7, 10, 220);
    const float outerR = std::hypot(vp->Size.x, vp->Size.y);
    constexpr int kSegs = 96;
    draw->PushTextureID(ImGui::GetIO().Fonts->TexID);
    draw->PrimReserve(kSegs * 6, (kSegs + 1) * 2);
    const ImVec2 uv = ImGui::GetFontTexUvWhitePixel();
    const ImDrawIdx vtxStart = static_cast<ImDrawIdx>(draw->_VtxCurrentIdx);
    for (int i = 0; i <= kSegs; ++i) {
        const float a = (static_cast<float>(i) / static_cast<float>(kSegs)) * 6.2831853f;
        const float ca = std::cos(a);
        const float sa = std::sin(a);
        draw->PrimWriteVtx(ImVec2(center.x + ca * radius, center.y + sa * radius), uv, maskCol);
        draw->PrimWriteVtx(ImVec2(center.x + ca * outerR, center.y + sa * outerR), uv, maskCol);
    }
    for (int i = 0; i < kSegs; ++i) {
        const ImDrawIdx i0 = vtxStart + static_cast<ImDrawIdx>(i * 2);
        const ImDrawIdx i1 = i0 + 1;
        const ImDrawIdx i2 = i0 + 2;
        const ImDrawIdx i3 = i0 + 3;
        draw->PrimWriteIdx(i0);
        draw->PrimWriteIdx(i1);
        draw->PrimWriteIdx(i2);
        draw->PrimWriteIdx(i2);
        draw->PrimWriteIdx(i1);
        draw->PrimWriteIdx(i3);
    }
    draw->PopTextureID();
    draw->AddCircle(center, radius, thermal ? kU32Mint : IM_COL32(255, 255, 255, 65), 96, 2.5f);

    const auto& pal = widgets::ResolveAccessibilityPalette(ctx.profile.colorblindMode);
    const ImU32 lineCol = thermal ? IM_COL32(90, 240, 200, 195) : IM_COL32(14, 16, 20, 230);
    const ImU32 reticleAccent = thermal ? kU32Mint : pal.u32Hostile;

    const auto& wv = ctx.worldView;
    const bool isCrossbow = (wv.local.valid && wv.local.weaponId == "sniper_crossbow");
    uint8_t reticleStyle = ctx.profile.scopeReticleStyle % 5u;
    if (isCrossbow) reticleStyle = 4u;
    else if (thermal) reticleStyle = 3u;

    static constexpr const char* kReticlePaths[5] = {
        "textures/ui/reticle_mildot.png",
        "textures/ui/reticle_holo.png",
        "textures/ui/reticle_acog.png",
        "textures/ui/reticle_thermal.png",
        "textures/ui/reticle_crossbow.png",
    };
    bgfx::TextureHandle retTex = BGFX_INVALID_HANDLE;
    if (ctx.renderer) {
        retTex = ctx.renderer->LoadCachedTexture(kReticlePaths[reticleStyle], false);
    }

    // Fine stadia hairlines framing the central CC0 optical reticle sprite.
    draw->AddLine(ImVec2(center.x - radius, center.y), ImVec2(center.x - radius * 0.42f, center.y), lineCol, 1.3f);
    draw->AddLine(ImVec2(center.x + radius * 0.42f, center.y), ImVec2(center.x + radius, center.y), lineCol, 1.3f);
    draw->AddLine(ImVec2(center.x, center.y + radius * 0.42f), ImVec2(center.x, center.y + radius), lineCol, 1.3f);
    if (reticleStyle != 4u) {
        draw->AddLine(ImVec2(center.x, center.y - radius), ImVec2(center.x, center.y - radius * 0.42f), lineCol, 1.3f);
    }

    if (bgfx::isValid(retTex)) {
        const float sprHalf = radius * ((reticleStyle == 1u || reticleStyle == 3u) ? 0.34f : 0.44f);
        const ImU32 sprCol = (reticleStyle == 0u || reticleStyle == 2u)
            ? (thermal ? kU32Mint : IM_COL32(236, 242, 248, 225))
            : reticleAccent;
        draw->AddImage(
            ImTextureRef(static_cast<ImTextureID>(retTex.idx + 1u)),
            ImVec2(center.x - sprHalf, center.y - sprHalf),
            ImVec2(center.x + sprHalf, center.y + sprHalf),
            ImVec2(0.0f, 0.0f), ImVec2(1.0f, 1.0f), sprCol);
    } else {
        draw->AddCircleFilled(center, 2.4f, reticleAccent);
    }

    const uint32_t mask =
        (1u << engine::physics::Layers::StaticWorld) |
        (1u << engine::physics::Layers::DynamicProp) |
        (1u << engine::physics::Layers::PlayerHitbox);
    constexpr float kSelfSkipMeters = 0.65f;
    const auto hit = (ctx.isOnline ? ctx.remoteMatch.Physics() : ctx.localMatch.Physics()).Raycast(
        ctx.activeCamera.Position() + ctx.activeCamera.Forward() * kSelfSkipMeters,
        ctx.activeCamera.Forward(),
        350.0f,
        mask);

    const float zoomX = ctx.cameraRig.CurrentZoomX();
    char scopeLabel[96];
    if (hit.hit) {
        std::snprintf(scopeLabel, sizeof(scopeLabel), "%.1fX  %s   //   %.1f M", zoomX, thermal ? "FLIR" : "OPTIC", hit.distance + kSelfSkipMeters);
    } else {
        std::snprintf(scopeLabel, sizeof(scopeLabel), "%.1fX  %s   //   ---", zoomX, thermal ? "FLIR" : "OPTIC");
    }

    const ImVec2 pillMin(center.x - 110.0f, center.y + radius * 0.56f);
    const ImVec2 pillMax(center.x + 110.0f, pillMin.y + 28.0f);
    DrawChamferedSlab(draw, pillMin, pillMax, 6.0f, kU32ObsidianBg, reticleAccent);
    DrawCrispText(draw, SubFont(), 16.0f, ImVec2(pillMin.x + 16.0f, pillMin.y + 5.0f), kU32IceWhite, scopeLabel);

    const float bw = 120.0f;
    const float bx = center.x - bw * 0.5f;
    const float by = pillMax.y + 8.0f;
    draw->AddRectFilled(ImVec2(bx, by), ImVec2(bx + bw, by + 3.0f), IM_COL32(255, 255, 255, 30));
    draw->AddRectFilled(
        ImVec2(bx, by),
        ImVec2(bx + bw * ctx.cameraRig.BreathStamina(), by + 3.0f),
        ctx.cameraRig.IsHoldingBreath() ? kU32Mint : kU32IceWhite);
}

} // namespace game::ui::hud
