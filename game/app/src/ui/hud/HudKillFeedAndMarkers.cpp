#include "ui/hud/GameHud.hpp"
#include "ui/widgets/UiTheme.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <imgui.h>

namespace game::ui::hud {

using widgets::DrawChamferedSlab;
using widgets::DrawCrispText;
using widgets::kU32Amber;
using widgets::kU32Coral;
using widgets::kU32IceWhite;
using widgets::kU32Mint;
using widgets::kU32ObsidianBg;

void GameHud::RenderKillFeed(
    const SessionUiContext& ctx,
    const gameplay::game_modes::MatchSnapshot& snap) const {
    if (snap.killFeed.empty()) return;
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    const bool touchMode = ctx.mobileInput.TouchControlsEnabled();
    const bool compact = touchMode || (vp->Size.x < 940.0f || vp->Size.y < 540.0f);
    const bool portrait = (vp->Size.x < vp->Size.y * 1.05f);
    const float dpiBoost = (ImGui::GetStyle().FontScaleMain > 1.30f) ? ImGui::GetStyle().FontScaleMain : 1.0f;
    ImDrawList* draw = ImGui::GetBackgroundDrawList();
    float pillBottom = 0.0f;
    if (touchMode) {
        const auto& zones = ctx.mobileInput.Layout().zones;
        const auto& pauseZ = zones[static_cast<size_t>(engine::input::TouchButtonId::Pause)];
        const auto& perspZ = zones[static_cast<size_t>(engine::input::TouchButtonId::Perspective)];
        pillBottom = std::max(
            pauseZ.visible ? (pauseZ.cy + pauseZ.halfH) : 0.0f,
            perspZ.visible ? (perspZ.cy + perspZ.halfH) : 0.0f);
    }
    float y = touchMode ? std::max(portrait ? 168.0f : 56.0f, pillBottom + 10.0f * dpiBoost) : 22.0f;
    const float w = compact
        ? std::clamp(vp->Size.x * 0.30f, 180.0f * dpiBoost, 320.0f * dpiBoost)
        : 330.0f;
    const float entryH = 26.0f * dpiBoost;
    const float x = vp->Size.x - w - (compact ? 14.0f * dpiBoost : 22.0f);
    const size_t maxEntries = compact ? 3u : 5u;
    for (size_t i = 0; i < snap.killFeed.size() && i < maxEntries; ++i) {
        const auto& k = snap.killFeed[i];
        // Entries slide in briefly and fade out before expiry instead of popping.
        const float fade = std::clamp((7.0f - k.ageSeconds) / 1.2f, 0.0f, 1.0f);
        const float slide = std::clamp(k.ageSeconds / 0.18f, 0.0f, 1.0f);
        const auto withAlpha = [&](ImU32 col) -> ImU32 {
            const ImU32 a8 = static_cast<ImU32>(((col >> 24) & 0xFFu) * fade);
            return (col & 0x00FFFFFFu) | (a8 << 24);
        };
        const ImVec2 a(x + (1.0f - slide) * 28.0f, y);
        const ImVec2 b(x + w + (1.0f - slide) * 28.0f, y + entryH);
        DrawChamferedSlab(draw, a, b, 6.0f, withAlpha(kU32ObsidianBg),
            withAlpha(k.headshot ? kU32Amber : kU32Coral), true);

        char line[160];
        std::snprintf(line, sizeof(line), "%s  //  %s  %s%s",
            k.killerName.c_str(), k.weaponName.c_str(), k.victimName.c_str(), k.headshot ? " [HS]" : "");

        // Long weapon/operator names must stay inside the kill-feed slab.
        const float maxTextW = w - 24.0f;
        size_t len = std::strlen(line);
        while (len > 2 && ImGui::CalcTextSize(line).x > maxTextW) {
            --len;
            line[len] = '\0';
            if (len + 2 < sizeof(line)) {
                line[len] = '.';
                line[len + 1] = '.';
                line[len + 2] = '\0';
            }
        }
        DrawCrispText(draw, nullptr, 14.0f, ImVec2(a.x + 10.0f, a.y + 4.0f * dpiBoost), withAlpha(kU32IceWhite), line);
        y += entryH + 5.0f * dpiBoost;
    }
}

void GameHud::RenderWorldMarkers(
    const SessionUiContext& ctx,
    const gameplay::game_modes::MatchSnapshot& snap) const {
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    if (vp->Size.x < 10.0f || vp->Size.y < 10.0f) return;
    ImDrawList* draw = ImGui::GetBackgroundDrawList();

    const float aspect = vp->Size.x / vp->Size.y;
    const glm::mat4 vpMat = ctx.activeCamera.ProjectionMatrix(aspect, true) * ctx.activeCamera.ViewMatrix();

    auto drawMarker = [&](const glm::vec3& worldPos, const char* tag, ImU32 col) {
        const glm::vec4 clip = vpMat * glm::vec4(worldPos, 1.0f);
        if (clip.w <= 0.05f) return;
        const glm::vec3 ndc = glm::vec3(clip) / clip.w;
        if (std::abs(ndc.x) > 1.08f || std::abs(ndc.y) > 1.08f) return;
        const float sx = (ndc.x * 0.5f + 0.5f) * vp->Size.x;
        const float sy = (0.5f - ndc.y * 0.5f) * vp->Size.y;
        const float dist = glm::length(worldPos - ctx.activeCamera.Position());
        char buf[64];
        std::snprintf(buf, sizeof(buf), "%s  %.0fm", tag, dist);

        const ImVec2 d[4] = {
            ImVec2(sx, sy - 7.0f), ImVec2(sx + 7.0f, sy), ImVec2(sx, sy + 7.0f), ImVec2(sx - 7.0f, sy)
        };
        draw->AddConvexPolyFilled(d, 4, kU32ObsidianBg);
        draw->AddPolyline(d, 4, col, ImDrawFlags_Closed, 1.8f);
        DrawCrispText(draw, nullptr, 13.0f, ImVec2(sx - 24.0f, sy - 22.0f), col, buf);
    };

    const auto& pal = widgets::ResolveAccessibilityPalette(ctx.profile.colorblindMode);
    if (snap.modeId == "domination" || snap.modeId == "snd") {
        for (const auto& z : ctx.worldView.domZones) {
            const ImU32 zCol = (z.ownerTeam == 0) ? pal.u32Friendly : ((z.ownerTeam == 1) ? pal.u32Hostile : pal.u32Objective);
            drawMarker(z.position + glm::vec3(0.0f, 1.9f, 0.0f), z.name.c_str(), zCol);
        }
    } else if ((snap.modeId == "hardpoint" || snap.modeId == "extraction") && snap.hardpointZoneIndex >= 0) {
        const auto& zones = ctx.worldView.domZones;
        const size_t idx = static_cast<size_t>(snap.hardpointZoneIndex);
        if (idx < zones.size()) {
            const auto& z = zones[idx];
            const ImU32 zCol = (snap.modeId == "extraction")
                ? pal.u32Objective
                : (snap.hardpointContested
                    ? pal.u32Objective
                    : ((z.ownerTeam == 0) ? pal.u32Friendly : ((z.ownerTeam == 1) ? pal.u32Hostile : pal.u32Objective)));
            const std::string tag = (snap.modeId == "extraction")
                ? ("EXFIL: " + z.name)
                : (snap.hardpointContested ? ("CONTESTED: " + z.name) : ("HARDPOINT: " + z.name));
            drawMarker(z.position + glm::vec3(0.0f, 2.0f, 0.0f), tag.c_str(), zCol);
        }
    }
    if (snap.modeId == "ctf") {
        const auto& flags = ctx.worldView.flags;
        drawMarker(flags[0].worldPosition + glm::vec3(0.0f, 2.0f, 0.0f), "ALPHA FLAG", pal.u32Friendly);
        drawMarker(flags[1].worldPosition + glm::vec3(0.0f, 2.0f, 0.0f), "BRAVO FLAG", pal.u32Hostile);
    } else if (snap.modeId == "extraction") {
        const auto& core = ctx.worldView.flags[0];
        drawMarker(core.worldPosition + glm::vec3(0.0f, 1.9f, 0.0f),
            core.carrierActorId == 0 ? "INTEL CORE" : "INTEL CARRIER", pal.u32Objective);
    } else if (snap.modeId == "payload") {
        drawMarker(ctx.worldView.flags[0].worldPosition + glm::vec3(0.0f, 2.2f, 0.0f), "ESCORT CONVOY", pal.u32Objective);
    } else if (snap.modeId == "vip_escort") {
        if (!ctx.worldView.domZones.empty()) {
            drawMarker(ctx.worldView.domZones[0].position + glm::vec3(0.0f, 2.4f, 0.0f), "EXFIL PAD", kU32Mint);
        }
        if (ctx.worldView.flags[0].carrierActorId != 0) {
            drawMarker(ctx.worldView.flags[0].worldPosition + glm::vec3(0.0f, 1.15f, 0.0f), "VIP", widgets::kU32Amber);
        }
    }
    if (ctx.worldView.sndBomb.planted) {
        drawMarker(ctx.worldView.sndBomb.position + glm::vec3(0.0f, 0.8f, 0.0f), "C4 ARMED", kU32Coral);
    }
    if (ctx.worldView.tacticalPing.active) {
        const auto& ping = ctx.worldView.tacticalPing;
        drawMarker(ping.position + glm::vec3(0.0f, 0.7f, 0.0f), ping.label.c_str(), ping.isEnemySpot ? kU32Coral : kU32Mint);
    }
    for (const auto& g : ctx.worldView.deployableGadgets) {
        const char* tag = "TROPHY";
        if (g.kind == gameplay::game_modes::GadgetKind::SentryTurret) tag = "SENTRY";
        else if (g.kind == gameplay::game_modes::GadgetKind::BallisticBarricade) tag = "COVER";
        else if (g.kind == gameplay::game_modes::GadgetKind::ClaymoreMine) tag = "CLAYMORE";
        else if (g.kind == gameplay::game_modes::GadgetKind::MotionSensor) tag = "SENSOR";
        else if (g.kind == gameplay::game_modes::GadgetKind::JammerPod) tag = "JAMMER";
        else if (g.kind == gameplay::game_modes::GadgetKind::TraumaStation) tag = "TRAUMA STN";
        else if (g.kind == gameplay::game_modes::GadgetKind::ShockTrap) tag = "SHOCK TRAP";
        const ImU32 gCol = (g.empDisabledSec > 0.0f) ? kU32Amber : ((g.ownerTeam == 0u) ? pal.u32Friendly : pal.u32Hostile);
        drawMarker(g.position + glm::vec3(0.0f, 1.15f, 0.0f), tag, gCol);
    }
    if (ctx.worldView.reconDroneActive) {
        drawMarker(ctx.worldView.reconDronePos + glm::vec3(0.0f, 0.85f, 0.0f), "RECON DRONE",
            (ctx.worldView.reconDroneTeam == 0u) ? pal.u32Friendly : pal.u32Hostile);
    }
    for (const auto& p : ctx.worldView.worldPickups) {
        if (!p.available || p.kind != gameplay::game_modes::WorldPickupKind::DroppedWeapon || p.displayName.empty()) continue;
        drawMarker(p.position + glm::vec3(0.0f, 0.65f, 0.0f), p.displayName.c_str(), kU32Amber);
    }
    if (ctx.worldView.hasPowerSwitch && ctx.worldView.powerSwitchReady) {
        drawMarker(ctx.worldView.powerSwitchPos + glm::vec3(0.0f, 1.55f, 0.0f), "POWER SWITCH", kU32Amber);
    }
    if (ctx.worldView.bounty.active && !ctx.worldView.bounty.localIsTarget) {
        drawMarker(ctx.worldView.bounty.targetPos + glm::vec3(0.0f, 2.25f, 0.0f), "BOUNTY TARGET", kU32Coral);
    }
}

} // namespace game::ui::hud
