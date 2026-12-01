#include "ui/hud/GameHud.hpp"
#include "ui/widgets/UiTheme.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <imgui.h>

namespace game::ui::hud {

using widgets::DrawChamferedSlab;
using widgets::DrawCornerBrackets;
using widgets::DrawCrispText;
using widgets::HeroFont;
using widgets::kU32Amber;
using widgets::kU32Coral;
using widgets::kU32Hairline;
using widgets::kU32IceWhite;
using widgets::kU32Mint;
using widgets::kU32MutedGray;
using widgets::kU32ObsidianBg;
using widgets::kU32Sky;

void GameHud::RenderTouchControls(const SessionUiContext& ctx) const {
    if (!ctx.mobileInput.TouchControlsEnabled()) {
        return;
    }

    const ImGuiViewport* vp = ImGui::GetMainViewport();
    const auto& layout = ctx.mobileInput.Layout();
    const auto& ts = ctx.mobileInput.TouchState();
    const float alpha = std::clamp(ctx.profile.touchHudOpacity, 0.35f, 1.0f);

    auto withAlpha = [&](ImU32 col, float mult = 1.0f) -> ImU32 {
        const ImU32 a = static_cast<ImU32>(std::clamp(((col >> 24) & 0xFFu) * alpha * mult, 0.0f, 255.0f));
        return (col & 0x00FFFFFFu) | (a << 24);
    };

    ImDrawList* draw = ImGui::GetForegroundDrawList();

    // 1. Left Virtual Floating Analog Stick
    {
        const ImVec2 baseCenter(
            ts.moveOriginX * vp->Size.x,
            ts.moveOriginY * vp->Size.y);
        const ImVec2 knobCenter(
            ts.moveCurrentX * vp->Size.x,
            ts.moveCurrentY * vp->Size.y);
        const float r = layout.stickRadiusPx;

        const ImU32 ringBg = withAlpha(IM_COL32(10, 14, 22, ts.moveStickActive ? 165 : 105));
        const ImU32 ringBorder = ts.sprintHeld
            ? withAlpha(kU32Amber, 1.0f)
            : withAlpha(ts.moveStickActive ? kU32Mint : IM_COL32(226, 232, 240, 155));

        draw->AddCircleFilled(baseCenter, r, ringBg, 40);
        draw->AddCircle(baseCenter, r, ringBorder, 40, ts.moveStickActive ? 2.4f : 1.5f);

        // Sprint auto-lock crescent at upper rim
        draw->PathArcTo(baseCenter, r + 4.0f, -2.25f, -0.89f, 16);
        draw->PathStroke(ts.sprintHeld ? withAlpha(kU32Amber) : withAlpha(IM_COL32(255, 255, 255, 65)), 0, ts.sprintHeld ? 3.0f : 1.5f);

        // Inner cardinal cross ticks
        for (int k = 0; k < 4; ++k) {
            const float ang = static_cast<float>(k) * 1.5707963f;
            const ImVec2 a(baseCenter.x + std::cos(ang) * (r * 0.68f), baseCenter.y + std::sin(ang) * (r * 0.68f));
            const ImVec2 b(baseCenter.x + std::cos(ang) * (r * 0.88f), baseCenter.y + std::sin(ang) * (r * 0.88f));
            draw->AddLine(a, b, withAlpha(IM_COL32(255, 255, 255, 95)), 1.5f);
        }

        const float knobR = r * 0.42f;
        draw->AddCircleFilled(knobCenter, knobR,
            ts.sprintHeld ? withAlpha(kU32Amber, 0.92f) : withAlpha(ts.moveStickActive ? kU32Mint : IM_COL32(226, 232, 240, 190)));
        draw->AddCircle(knobCenter, knobR, withAlpha(IM_COL32(255, 255, 255, 220)), 24, 1.8f);

        if (!ts.moveStickActive) {
            const ImVec2 txtSz = ImGui::CalcTextSize("MOVE");
            DrawCrispText(draw, nullptr, 13.0f,
                ImVec2(baseCenter.x - txtSz.x * 0.5f, baseCenter.y + knobR + 4.0f),
                withAlpha(IM_COL32(210, 220, 232, 165)), "MOVE");
        } else if (ts.sprintHeld) {
            const ImVec2 txtSz = ImGui::CalcTextSize("SPRINT");
            DrawCrispText(draw, nullptr, 12.5f,
                ImVec2(baseCenter.x - txtSz.x * 0.5f, baseCenter.y - r - 18.0f),
                withAlpha(kU32Amber), "SPRINT");
        }
    }

    // 2. Context inspect state from local player view for badges/visibility
    const auto& loc = ctx.worldView.local;
    const bool isReloading = loc.valid && loc.isReloading;
    const float reloadProg = isReloading ? loc.reloadProgress : 0.0f;
    const bool hasVariableZoom = loc.valid && loc.scopeMaxZoomX > 1.5f;
    const float abCooldown = loc.valid ? loc.abilityCooldown : 0.0f;
    const uint32_t grenadeCount = loc.valid
        ? loc.throwableCounts[std::min<size_t>(loc.selectedThrowable, loc.throwableCounts.size() - 1u)]
        : 0u;
    const uint32_t sparePlates = loc.valid ? loc.spareArmorPlates : 0u;
    const bool isSprinting = ctx.isOnline
        ? ctx.remoteMatch.PredictedCharacter().IsSprinting()
        : (ctx.localMatch.LocalPlayer() ? ctx.localMatch.LocalPlayer()->controller.IsSprinting() : false);

    // 3. Draw every registered circular trigger or utility pill
    using engine::input::TouchButtonId;
    for (const auto& z : layout.zones) {
        if (!z.visible) {
            continue;
        }
        if (z.id == TouchButtonId::Zoom && !hasVariableZoom) {
            continue;
        }

        const bool isActiveToggle =
            (z.id == TouchButtonId::Ads && ts.adsHeld) ||
            (z.id == TouchButtonId::Crouch && ts.crouchToggled) ||
            (z.id == TouchButtonId::Scoreboard && ts.scoreboardToggled);
        const bool isHighlighted = z.pressed || isActiveToggle;

        char labelBuf[32] = {};
        ImU32 accentCol = IM_COL32(226, 232, 240, 230);
        ImU32 bgBase = IM_COL32(14, 18, 26, 178);

        switch (z.id) {
        case TouchButtonId::Fire:
            std::snprintf(labelBuf, sizeof(labelBuf), "FIRE");
            accentCol = kU32Coral;
            bgBase = z.pressed ? IM_COL32(180, 36, 52, 225) : IM_COL32(36, 14, 20, 195);
            break;
        case TouchButtonId::Ads:
            std::snprintf(labelBuf, sizeof(labelBuf), ts.adsHeld ? "ADS ON" : "ADS");
            accentCol = ts.adsHeld ? kU32Amber : kU32Sky;
            bgBase = ts.adsHeld ? IM_COL32(54, 38, 12, 215) : IM_COL32(14, 22, 34, 185);
            break;
        case TouchButtonId::Jump:
            std::snprintf(labelBuf, sizeof(labelBuf), (ctx.killcamRemainingSec > 0.0f) ? "SKIP" : "JUMP");
            accentCol = kU32IceWhite;
            break;
        case TouchButtonId::Crouch:
            std::snprintf(labelBuf, sizeof(labelBuf), isSprinting ? "SLIDE" : (ts.crouchToggled ? "LOW" : "CROUCH"));
            accentCol = ts.crouchToggled ? kU32Amber : kU32IceWhite;
            break;
        case TouchButtonId::Reload:
            std::snprintf(labelBuf, sizeof(labelBuf), isReloading ? "..." : "RLD");
            accentCol = isReloading ? kU32Coral : kU32Mint;
            break;
        case TouchButtonId::Grenade:
            std::snprintf(labelBuf, sizeof(labelBuf), "FRAG %u", grenadeCount);
            accentCol = grenadeCount > 0 ? kU32Amber : kU32MutedGray;
            break;
        case TouchButtonId::Ability:
            if (abCooldown > 0.1f) {
                std::snprintf(labelBuf, sizeof(labelBuf), "%.0fs", abCooldown);
                accentCol = kU32MutedGray;
            } else {
                std::snprintf(labelBuf, sizeof(labelBuf), "ABIL");
                accentCol = kU32Mint;
            }
            break;
        case TouchButtonId::Plate:
            std::snprintf(labelBuf, sizeof(labelBuf), "PLT %u", sparePlates);
            accentCol = (sparePlates > 0) ? kU32Sky : kU32MutedGray;
            break;
        case TouchButtonId::Interact:
            std::snprintf(labelBuf, sizeof(labelBuf), "USE");
            accentCol = kU32Amber;
            break;
        case TouchButtonId::Zoom:
            std::snprintf(labelBuf, sizeof(labelBuf), "%.0fx", ctx.cameraRig.CurrentZoomX());
            accentCol = kU32Amber;
            break;
        case TouchButtonId::CycleWeapon: {
            const uint8_t slot = loc.valid ? (loc.activeSlot + 1u) : 1u;
            std::snprintf(labelBuf, sizeof(labelBuf), "SWAP [%u]", slot);
            accentCol = kU32Amber;
            break;
        }
        case TouchButtonId::Perspective:
            std::snprintf(labelBuf, sizeof(labelBuf),
                ctx.cameraRig.Perspective() == gameplay::player::CameraPerspective::FirstPerson ? "1P" : "3P");
            accentCol = kU32Sky;
            break;
        case TouchButtonId::Scoreboard:
            std::snprintf(labelBuf, sizeof(labelBuf), "TAB");
            accentCol = ts.scoreboardToggled ? kU32Amber : kU32IceWhite;
            break;
        case TouchButtonId::Armory:
            std::snprintf(labelBuf, sizeof(labelBuf), "BUY");
            accentCol = kU32Mint;
            break;
        case TouchButtonId::Pause:
            std::snprintf(labelBuf, sizeof(labelBuf), "MENU");
            accentCol = kU32Amber;
            break;
        case TouchButtonId::Count:
            break;
        }

        auto drawCenteredLabel = [&](const ImVec2& center, float fontSz, ImU32 textCol, const char* txt) {
            const float dpiBoost = (ImGui::GetStyle().FontScaleMain > 1.30f) ? ImGui::GetStyle().FontScaleMain : 1.0f;
            const float drawSz = std::max(15.5f, fontSz) * dpiBoost;
            ImFont* f = ImGui::GetIO().Fonts && ImGui::GetIO().Fonts->Fonts.Size > 0
                ? ImGui::GetIO().Fonts->Fonts[0]
                : nullptr;
            const ImVec2 sz = f ? f->CalcTextSizeA(drawSz, 600.0f, -1.0f, txt) : ImGui::CalcTextSize(txt);
            DrawCrispText(
                draw,
                nullptr,
                fontSz,
                ImVec2(center.x - sz.x * 0.5f, center.y - sz.y * 0.52f),
                textCol,
                txt);
        };

        if (z.isCircle) {
            const ImVec2 center(z.cx, z.cy);
            const ImU32 fillCol = isHighlighted
                ? withAlpha(IM_COL32(36, 46, 64, 225), 1.0f)
                : withAlpha(bgBase);
            draw->AddCircleFilled(center, z.radius, fillCol, 32);
            draw->AddCircle(center, z.radius, withAlpha(accentCol), 32, isHighlighted ? 2.6f : 1.7f);

            if (z.id == TouchButtonId::Fire) {
                draw->AddCircle(center, z.radius * 0.72f, withAlpha(kU32Coral, 0.55f), 28, 1.2f);
            }
            if (z.id == TouchButtonId::Reload && isReloading) {
                draw->PathArcTo(center, z.radius + 3.0f, -1.570796f, -1.570796f + 6.283185f * reloadProg, 24);
                draw->PathStroke(withAlpha(kU32Coral), 0, 2.8f);
            }

            const float fontSz = (z.id == TouchButtonId::Fire) ? 16.5f : 13.5f;
            drawCenteredLabel(center, fontSz, withAlpha(isHighlighted ? kU32IceWhite : accentCol), labelBuf);
        } else {
            const ImVec2 pMin(z.cx - z.halfW, z.cy - z.halfH);
            const ImVec2 pMax(z.cx + z.halfW, z.cy + z.halfH);
            DrawChamferedSlab(
                draw,
                pMin,
                pMax,
                6.0f,
                isHighlighted ? withAlpha(IM_COL32(36, 44, 58, 235)) : withAlpha(kU32ObsidianBg),
                withAlpha(accentCol));
            drawCenteredLabel(ImVec2(z.cx, z.cy), 13.0f, withAlpha(isHighlighted ? kU32IceWhite : accentCol), labelBuf);
        }
    }

    // 4. Right Look Area Gyro/Touch badge
    if (ctx.actionMapper.GetSettings().gyroEnabled && ctx.mobileInput.HasGyroscope()) {
        const ImVec2 gPos(vp->Size.x * 0.68f, vp->Size.y * 0.22f);
        DrawCrispText(draw, nullptr, 12.0f, gPos, withAlpha(kU32Mint, 0.55f),
            ctx.actionMapper.GetSettings().gyroAdsOnly ? "GYRO [ADS]" : "GYRO ACTIVE");
    }
}

} // namespace game::ui::hud
