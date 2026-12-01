#include "ui/hud/GameHud.hpp"
#include "ui/widgets/UiTheme.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <bgfx/bgfx.h>
#include <imgui.h>

namespace game::ui::hud {

using widgets::DrawCrispText;
using widgets::HeroFont;
using widgets::SubFont;
using widgets::kU32Amber;
using widgets::kU32Coral;
using widgets::kU32Mint;

void GameHud::RenderCrosshairAndDamage(
    const SessionUiContext& ctx,
    const gameplay::game_modes::MatchSnapshot& snap) const {
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImDrawList* draw = ImGui::GetBackgroundDrawList();
    const ImVec2 center(vp->Size.x * 0.5f, vp->Size.y * 0.5f);

    const gameplay::game_modes::ActorSnapshot* localSnap = nullptr;
    for (const auto& a : snap.actors) {
        if (a.isLocalPlayer) {
            localSnap = &a;
            break;
        }
    }
    const auto& loc = ctx.worldView.local;

    if (ctx.scopeOverlayActive) {
        RenderScopeOverlay(ctx);
    } else {
        const bool isAds = loc.valid && loc.isAds;
        float dynamicAdd = 0.0f;
        if (ctx.profile.crosshairDynamic && localSnap) {
            dynamicAdd = std::min(12.0f, localSnap->planarSpeed * 1.15f + (loc.recentFireTimer > 0.35f ? 5.0f : 0.0f));
        }
        const float gap = (isAds ? ctx.profile.crosshairGap * 0.45f : ctx.profile.crosshairGap) + dynamicAdd;
        const float len = isAds ? 5.0f : 8.5f;
        const float thick = std::clamp(ctx.profile.crosshairThickness, 1.0f, 3.5f);
        static constexpr ImU32 kCrossColors[5] = {
            IM_COL32(60, 230, 181, 240),
            IM_COL32(246, 247, 250, 240),
            IM_COL32(250, 70, 85, 240),
            IM_COL32(229, 184, 66, 240),
            IM_COL32(90, 200, 250, 240)
        };
        const ImU32 crossCol = kCrossColors[ctx.profile.crosshairColorIndex % 5u];
        const ImU32 outlineCol = IM_COL32(0, 0, 0, 195);

        auto crossBar = [&](ImVec2 a, ImVec2 b) {
            draw->AddLine(ImVec2(a.x + 1.0f, a.y + 1.0f), ImVec2(b.x + 1.0f, b.y + 1.0f), outlineCol, thick + 0.8f);
            draw->AddLine(a, b, crossCol, thick);
        };
        const uint8_t style = ctx.profile.crosshairStyle % 5u;
        if (style == 4) {
            // Authored CC0 reticle sprite (Kenney Crosshair Pack).
            static bgfx::TextureHandle spriteTex = BGFX_INVALID_HANDLE;
            if (!bgfx::isValid(spriteTex) && ctx.renderer) {
                spriteTex = ctx.renderer->LoadUiTexture("textures/ui/crosshair-050.png");
            }
            if (bgfx::isValid(spriteTex)) {
                const float spriteSize = (isAds ? 26.0f : 38.0f) + gap * 1.6f;
                const float h = spriteSize * 0.5f;
                const ImVec2 pMin(center.x - h, center.y - h);
                const ImVec2 pMax(center.x + h, center.y + h);
                draw->AddImage(
                    ImTextureRef(static_cast<ImTextureID>(spriteTex.idx + 1u)),
                    pMin, pMax, ImVec2(0.0f, 1.0f), ImVec2(1.0f, 0.0f), crossCol);
            }
        } else if (style == 0 || style == 2) {
            crossBar(ImVec2(center.x - gap - len, center.y), ImVec2(center.x - gap, center.y));
            crossBar(ImVec2(center.x + gap, center.y), ImVec2(center.x + gap + len, center.y));
            if (style == 0) {
                crossBar(ImVec2(center.x, center.y - gap - len), ImVec2(center.x, center.y - gap));
            }
            crossBar(ImVec2(center.x, center.y + gap), ImVec2(center.x, center.y + gap + len));
        } else if (style == 3) {
            draw->AddCircle(center, gap + 4.0f, outlineCol, 32, thick + 0.8f);
            draw->AddCircle(center, gap + 4.0f, crossCol, 32, thick);
        }
        draw->AddCircleFilled(center, thick * 0.7f, crossCol);
    }

    const auto& pal = widgets::ResolveAccessibilityPalette(ctx.profile.colorblindMode);
    const auto withAlphaU32 = [](ImU32 baseCol, float a) -> ImU32 {
        return (baseCol & 0x00FFFFFFu) | (static_cast<ImU32>(std::clamp(a, 0.0f, 1.0f) * 255.0f) << 24);
    };
    const auto& hit = ctx.worldView.lastHit;
    if (hit.timer > 0.0f) {
        const float hitAlpha = std::clamp(hit.timer / 0.18f, 0.0f, 1.0f);
        const float popScale = 1.0f + std::max(0.0f, (hit.timer - 0.25f) * 3.5f);
        const ImU32 hitCol = hit.killed
            ? withAlphaU32(pal.u32Hostile, hitAlpha)
            : (hit.headshot ? withAlphaU32(pal.u32Objective, hitAlpha) : IM_COL32(246, 247, 250, static_cast<int>(255 * hitAlpha)));
        const float hOff = 6.0f * popScale;
        const float hLen = 13.0f * popScale;
        const float thick = hit.headshot ? 2.6f : 2.0f;
        draw->AddLine(ImVec2(center.x - hLen, center.y - hLen), ImVec2(center.x - hOff, center.y - hOff), hitCol, thick);
        draw->AddLine(ImVec2(center.x + hOff, center.y - hOff), ImVec2(center.x + hLen, center.y - hLen), hitCol, thick);
        draw->AddLine(ImVec2(center.x - hLen, center.y + hLen), ImVec2(center.x - hOff, center.y + hOff), hitCol, thick);
        draw->AddLine(ImVec2(center.x + hOff, center.y + hOff), ImVec2(center.x + hLen, center.y + hLen), hitCol, thick);

        const float driftY = (0.40f - hit.timer) * 26.0f;
        char hitBuf[64];
        std::snprintf(hitBuf, sizeof(hitBuf), "%.0f%s%s",
            hit.damage,
            hit.headshot ? "  HEAD" : "",
            hit.killed ? "  KILL" : "");
        DrawCrispText(draw, SubFont(), 17.0f, ImVec2(center.x + 20.0f, center.y - 22.0f - driftY), hitCol, hitBuf);
    }

    if (vp->Size.x > 10.0f && vp->Size.y > 10.0f) {
        const float aspect = vp->Size.x / vp->Size.y;
        const glm::mat4 vpMat = ctx.activeCamera.ProjectionMatrix(aspect, true) * ctx.activeCamera.ViewMatrix();
        for (const auto& pop : ctx.worldView.damagePopups) {
            const glm::vec4 clip = vpMat * glm::vec4(pop.worldPos, 1.0f);
            if (clip.w <= 0.05f) continue;
            const glm::vec3 ndc = glm::vec3(clip) / clip.w;
            if (std::abs(ndc.x) > 1.05f || std::abs(ndc.y) > 1.05f) continue;
            const float lifeFrac = std::clamp(pop.ageSec / std::max(0.05f, pop.maxAgeSec), 0.0f, 1.0f);
            const float alpha = 1.0f - lifeFrac * lifeFrac;
            const int aInt = static_cast<int>(alpha * 255.0f);
            const float sx = (ndc.x * 0.5f + 0.5f) * vp->Size.x;
            const float sy = (0.5f - ndc.y * 0.5f) * vp->Size.y - lifeFrac * 34.0f;
            const ImU32 pCol = pop.killed
                ? withAlphaU32(pal.u32Hostile, alpha)
                : (pop.headshot ? withAlphaU32(pal.u32Objective, alpha)
                    : (pop.armorBroken ? withAlphaU32(pal.u32Friendly, alpha) : IM_COL32(246, 247, 250, aInt)));
            char popBuf[32];
            std::snprintf(popBuf, sizeof(popBuf), "%.0f%s", pop.damage, pop.headshot ? "!" : "");
            DrawCrispText(draw, SubFont(), pop.headshot || pop.killed ? 19.0f : 15.0f,
                ImVec2(sx - 10.0f, sy - 10.0f), pCol, popBuf);
        }
    }

    if (ctx.quickWheelOpen) {
        static constexpr const char* kWheelLabels[6] = {
            "ATTACK / PUSH",
            "DEFEND SITE",
            "REGROUP",
            "ENEMY SPOTTED",
            "NEED COVER",
            "WATCH FLANK"
        };
        const float innerR = 46.0f;
        const float outerR = 132.0f;
        draw->AddCircleFilled(center, outerR, IM_COL32(10, 14, 20, 175), 48);
        draw->AddCircle(center, outerR, IM_COL32(82, 226, 174, 150), 48, 2.0f);
        draw->AddCircle(center, innerR, IM_COL32(255, 255, 255, 70), 32, 1.2f);
        for (int s = 0; s < 6; ++s) {
            const float a0 = -1.5707963f + (static_cast<float>(s) - 0.5f) * (6.2831853f / 6.0f);
            const float aMid = -1.5707963f + static_cast<float>(s) * (6.2831853f / 6.0f);
            const ImVec2 l0(center.x + std::cos(a0) * innerR, center.y + std::sin(a0) * innerR);
            const ImVec2 l1(center.x + std::cos(a0) * outerR, center.y + std::sin(a0) * outerR);
            draw->AddLine(l0, l1, IM_COL32(255, 255, 255, 45), 1.0f);
            const bool active = (ctx.quickWheelSector == s);
            const float labelR = (innerR + outerR) * 0.54f;
            const ImVec2 lp(center.x + std::cos(aMid) * labelR, center.y + std::sin(aMid) * labelR);
            if (active) {
                draw->AddCircleFilled(lp, 26.0f, IM_COL32(60, 230, 181, 65), 24);
                draw->AddCircle(lp, 26.0f, kU32Mint, 24, 1.8f);
            }
            const ImVec2 tSz = ImGui::CalcTextSize(kWheelLabels[s]);
            DrawCrispText(draw, nullptr, 15.0f, ImVec2(lp.x - tSz.x * 0.45f, lp.y - 8.0f),
                active ? kU32Mint : widgets::kU32IceWhite, kWheelLabels[s]);
        }
        DrawCrispText(draw, nullptr, 14.5f, ImVec2(center.x - 48.0f, center.y - 7.0f),
            kU32Amber, "RELEASE P / MMB");
    }

    if (localSnap && localSnap->alive) {
        const glm::vec3 lpPos = localSnap->position;
        const glm::vec3 fwd3 = ctx.activeCamera.Forward();
        const glm::vec3 right3 = ctx.activeCamera.Right();
        const glm::vec2 fwd2 = glm::normalize(glm::vec2(fwd3.x, fwd3.z) + glm::vec2(1e-5f, 0.0f));
        const glm::vec2 right2 = glm::normalize(glm::vec2(right3.x, right3.z) + glm::vec2(0.0f, 1e-5f));
        for (const auto& proj : ctx.worldView.projectiles) {
            if (proj.throwableKind == gameplay::game_modes::ThrowableKind::Smoke) continue;
            const float dist = glm::length(proj.position - lpPos);
            if (dist > 10.5f) continue;
            const glm::vec2 rel(proj.position.x - lpPos.x, proj.position.z - lpPos.z);
            if (glm::length(rel) < 0.1f) continue;
            const glm::vec2 dir2 = glm::normalize(rel);
            const float screenAng = std::atan2(-glm::dot(dir2, fwd2), glm::dot(dir2, right2));
            const float r = 74.0f;
            const ImVec2 tip(center.x + std::cos(screenAng) * (r + 10.0f), center.y + std::sin(screenAng) * (r + 10.0f));
            const ImVec2 b1(center.x + std::cos(screenAng - 0.14f) * r, center.y + std::sin(screenAng - 0.14f) * r);
            const ImVec2 b2(center.x + std::cos(screenAng + 0.14f) * r, center.y + std::sin(screenAng + 0.14f) * r);
            draw->AddTriangleFilled(tip, b1, b2, kU32Coral);
            char gBuf[20];
            std::snprintf(gBuf, sizeof(gBuf), "!%.0fm", dist);
            DrawCrispText(draw, nullptr, 15.5f, ImVec2(tip.x - 10.0f, tip.y - 18.0f), kU32Coral, gBuf);
            break;
        }
    }
    const float flashAlpha = loc.flashAlpha;
    if (flashAlpha > 0.01f) {
        draw->AddRectFilled(ImVec2(0, 0), vp->Size, IM_COL32(250, 252, 255, static_cast<int>(flashAlpha * 255.0f)));
    }

    const auto& pickup = ctx.worldView.lastPickupNotice;
    if (pickup.timer > 0.0f && !pickup.text.empty()) {
        DrawCrispText(draw, SubFont(), 16.5f, ImVec2(center.x - 95.0f, vp->Size.y * 0.72f), kU32Mint, pickup.text.c_str());
    }

    if (localSnap) {
        if (localSnap->alive && localSnap->health <= 32.0f) {
            const float pulse = 0.5f + 0.5f * std::sin(static_cast<float>(ImGui::GetTime()) * 6.0f);
            draw->AddRect(ImVec2(0, 0), vp->Size, IM_COL32(230, 35, 50, static_cast<int>((0.35f + 0.65f * pulse) * 70.0f)), 0.0f, 0, 14.0f);
        }
        if (localSnap->recentDamageTimer > 0.0f) {
            const float dmgAlphaF = std::clamp(localSnap->recentDamageTimer / 1.2f, 0.0f, 1.0f);
            const glm::vec3 toAtk = localSnap->lastAttackerPos - localSnap->position;
            const glm::vec2 atkPlanar(toAtk.x, toAtk.z);
            if (glm::length(atkPlanar) > 0.2f) {
                const glm::vec2 atkDir = glm::normalize(atkPlanar);
                const glm::vec3 fwd3 = ctx.activeCamera.Forward();
                const glm::vec3 right3 = ctx.activeCamera.Right();
                const glm::vec2 fwd2 = glm::normalize(glm::vec2(fwd3.x, fwd3.z) + glm::vec2(1e-5f, 0.0f));
                const glm::vec2 right2 = glm::normalize(glm::vec2(right3.x, right3.z) + glm::vec2(0.0f, 1e-5f));
                const float screenAng = std::atan2(-glm::dot(atkDir, fwd2), glm::dot(atkDir, right2));
                draw->PathClear();
                draw->PathArcTo(center, 96.0f, screenAng - 0.32f, screenAng + 0.32f, 12);
                draw->PathStroke(IM_COL32(250, 70, 85, static_cast<int>(dmgAlphaF * 235.0f)), 0, 5.0f);
            }
        }
        if (loc.isCookingGrenade) {
            const float cookFrac = std::clamp(loc.grenadeCookRatio, 0.0f, 1.0f);
            draw->AddCircle(center, 26.0f, IM_COL32(12, 13, 17, 190), 28, 3.0f);
            draw->PathClear();
            draw->PathArcTo(center, 26.0f, -1.5708f, -1.5708f + cookFrac * 6.28318f, 28);
            draw->PathStroke(cookFrac > 0.7f ? kU32Coral : kU32Amber, 0, 3.0f);
        }
        if (!localSnap->alive && loc.respawnTimer > 0.0f) {
            char buf[72];
            std::snprintf(buf, sizeof(buf), "KIA  //  DEPLOY IN %.1fs", std::max(0.0f, loc.respawnTimer));
            DrawCrispText(draw, HeroFont(), 24.0f, ImVec2(center.x - 130.0f, center.y + 38.0f), kU32Coral, buf);
        }
    }
    (void)snap;
}

} // namespace game::ui::hud
