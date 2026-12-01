#include "ui/hud/GameHud.hpp"
#include "ui/widgets/UiTheme.hpp"

#include <algorithm>
#include <cmath>
#include <imgui.h>

namespace game::ui::hud {

using widgets::DrawChamferedSlab;
using widgets::DrawCrispText;
using widgets::kU32Amber;
using widgets::kU32Coral;
using widgets::kU32IceWhite;
using widgets::kU32Mint;
using widgets::kU32MutedGray;
using widgets::kU32ObsidianBg;

void GameHud::RenderMinimap(
    const SessionUiContext& ctx,
    const gameplay::game_modes::MatchSnapshot& snap) const {
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    const bool touchMode = ctx.mobileInput.TouchControlsEnabled();
    const bool compact = touchMode || (vp->Size.x < 940.0f || vp->Size.y < 540.0f);
    const bool portrait = (vp->Size.x < vp->Size.y * 1.05f);
    const float mapSize = compact
        ? std::clamp(std::min(vp->Size.x, vp->Size.y) * 0.21f, 84.0f, 200.0f)
        : 158.0f;
    const ImVec2 origin = compact
        ? ImVec2(12.0f, portrait ? 86.0f : 12.0f)
        : ImVec2(22.0f, 22.0f);
    const ImVec2 maxPt(origin.x + mapSize, origin.y + mapSize);
    ImDrawList* draw = ImGui::GetBackgroundDrawList();

    const auto& pal = widgets::ResolveAccessibilityPalette(ctx.profile.colorblindMode);
    DrawChamferedSlab(draw, origin, maxPt, 14.0f, kU32ObsidianBg, pal.u32Friendly);

    const float halfExtent = std::max(18.0f, (ctx.mapConfig.boundsMax.x - ctx.mapConfig.boundsMin.x) * 0.5f);
    auto worldToMap = [&](const glm::vec3& wp) {
        const float nx = std::clamp((wp.x + halfExtent) / (2.0f * halfExtent), 0.04f, 0.96f);
        const float nz = std::clamp((wp.z + halfExtent) / (2.0f * halfExtent), 0.04f, 0.96f);
        return ImVec2(origin.x + nx * mapSize, origin.y + nz * mapSize);
    };

    draw->PushClipRect(ImVec2(origin.x + 3.0f, origin.y + 3.0f), ImVec2(maxPt.x - 3.0f, maxPt.y - 3.0f), true);
    for (int g = 1; g < 4; ++g) {
        const float off = mapSize * (static_cast<float>(g) * 0.25f);
        draw->AddLine(ImVec2(origin.x + off, origin.y), ImVec2(origin.x + off, maxPt.y), IM_COL32(255, 255, 255, 16), 1.0f);
        draw->AddLine(ImVec2(origin.x, origin.y + off), ImVec2(maxPt.x, origin.y + off), IM_COL32(255, 255, 255, 16), 1.0f);
    }

    for (const auto& rect : ctx.mapMinimapRects) {
        const ImVec2 rMin = worldToMap(glm::vec3(rect.minX, 0.0f, rect.minZ));
        const ImVec2 rMax = worldToMap(glm::vec3(rect.maxX, 0.0f, rect.maxZ));
        const bool tall = rect.height >= 2.2f;
        draw->AddRectFilled(
            rMin, rMax,
            tall ? IM_COL32(72, 78, 92, 215) : IM_COL32(46, 50, 62, 185));
        if (tall) {
            draw->AddRect(rMin, rMax, IM_COL32(255, 255, 255, 55));
        }
    }
    draw->PopClipRect();

    uint8_t localTeam = 0;
    const gameplay::game_modes::ActorSnapshot* localSnap = nullptr;
    for (const auto& a : snap.actors) {
        if (a.isLocalPlayer) {
            localTeam = a.teamId;
            localSnap = &a;
            break;
        }
    }

    for (const auto& p : ctx.worldView.worldPickups) {
        if (!p.available) continue;
        const ImVec2 pt = worldToMap(p.position);
        ImU32 pCol = pal.u32Objective;
        if (p.kind == gameplay::game_modes::WorldPickupKind::Medkit) pCol = pal.u32Hostile;
        else if (p.kind == gameplay::game_modes::WorldPickupKind::ArmorPlate) pCol = pal.u32Friendly;
        else if (p.kind == gameplay::game_modes::WorldPickupKind::StimShot) pCol = pal.u32Friendly;
        draw->AddRectFilled(ImVec2(pt.x - 2.0f, pt.y - 2.0f), ImVec2(pt.x + 2.0f, pt.y + 2.0f), pCol);
    }

    const bool radarJammed = ctx.worldView.local.valid && ctx.worldView.local.empDisruptedTimer > 0.0f;
    const bool uavActive = ctx.worldView.local.valid && ctx.worldView.local.scorestreaks.uavRemainingSec > 0.0f;
    for (const auto& a : snap.actors) {
        if (!a.alive) continue;
        const ImVec2 pt = worldToMap(a.position);
        if (a.isLocalPlayer) {
            const float yr = glm::radians(a.yawDeg);
            const float coneHalf = glm::radians(26.0f);
            const float coneLen = 24.0f;
            const ImVec2 p1(pt.x + std::cos(yr - coneHalf) * coneLen, pt.y + std::sin(yr - coneHalf) * coneLen);
            const ImVec2 p2(pt.x + std::cos(yr + coneHalf) * coneLen, pt.y + std::sin(yr + coneHalf) * coneLen);
            draw->AddTriangleFilled(pt, p1, p2, (pal.u32Friendly & 0x00FFFFFFu) | (64u << 24));
            draw->AddCircleFilled(pt, 4.5f, pal.u32Friendly);
        } else if (radarJammed) {
            continue;
        } else if (snap.teamBased && a.teamId == localTeam) {
            draw->AddCircleFilled(pt, 3.8f, pal.u32Friendly);
        } else {
            if (a.isCloaked) {
                continue;
            }
            const bool coldBlooded = (a.perkMask & gameplay::game_modes::PerkBits::kColdBlooded) != 0;
            const float dist = localSnap ? glm::length(a.position - localSnap->position) : 99.0f;
            if (!coldBlooded && (uavActive || a.sensorRevealed || dist < 14.0f)) {
                draw->AddCircleFilled(pt, 4.0f, pal.u32Hostile);
            }
        }
    }

    if (radarJammed) {
        draw->AddRectFilled(origin, maxPt, IM_COL32(18, 42, 68, 165));
        DrawCrispText(draw, nullptr, 15.5f, ImVec2(origin.x + 18.0f, origin.y + mapSize * 0.45f),
            IM_COL32(95, 200, 255, 245), "RADAR EMP JAMMED");
    }

    if (uavActive) {
        const float r = std::fmod(static_cast<float>(ImGui::GetTime()) * 48.0f, mapSize * 0.48f);
        draw->AddCircle(ImVec2(origin.x + mapSize * 0.5f, origin.y + mapSize * 0.5f), r,
            (pal.u32Friendly & 0x00FFFFFFu) | (120u << 24), 32, 1.2f);
    }
    if ((snap.modeId == "hardpoint" || snap.modeId == "extraction") && snap.hardpointZoneIndex >= 0) {
        const auto& zones = ctx.worldView.domZones;
        const size_t zIdx = static_cast<size_t>(snap.hardpointZoneIndex);
        if (zIdx < zones.size()) {
            const ImVec2 hpPt = worldToMap(zones[zIdx].position);
            const ImU32 col = (snap.modeId == "extraction" || snap.hardpointContested) ? pal.u32Objective : pal.u32Friendly;
            draw->AddCircle(hpPt, 9.0f, col, 24, 1.8f);
        }
    }
    if (snap.modeId == "extraction") {
        const ImVec2 corePt = worldToMap(ctx.worldView.flags[0].worldPosition);
        draw->AddCircleFilled(corePt, 4.5f, kU32Mint, 12);
    } else if (snap.modeId == "payload") {
        for (const auto& z : ctx.worldView.domZones) {
            draw->AddCircle(worldToMap(z.position), 6.5f, widgets::kU32Amber, 16, 1.5f);
        }
        const ImVec2 convPt = worldToMap(ctx.worldView.flags[0].worldPosition);
        draw->AddRectFilled(ImVec2(convPt.x - 5.0f, convPt.y - 5.0f), ImVec2(convPt.x + 5.0f, convPt.y + 5.0f), pal.u32Objective);
    } else if (snap.modeId == "vip_escort") {
        if (!ctx.worldView.domZones.empty()) {
            draw->AddCircle(worldToMap(ctx.worldView.domZones[0].position), 8.5f, kU32Mint, 20, 1.8f);
        }
        const ImVec2 vipPt = worldToMap(ctx.worldView.flags[0].worldPosition);
        draw->AddCircleFilled(vipPt, 5.2f, widgets::kU32Amber, 14);
    }
    if (ctx.worldView.sndBomb.planted) {
        const ImVec2 bPt = worldToMap(ctx.worldView.sndBomb.position);
        draw->AddCircleFilled(bPt, 5.0f, pal.u32Hostile);
    }
    if (ctx.worldView.hasPowerSwitch && ctx.worldView.powerSwitchReady) {
        const ImVec2 pPt = worldToMap(ctx.worldView.powerSwitchPos);
        draw->AddCircleFilled(pPt, 3.8f, kU32Amber);
    }
    if (ctx.worldView.bounty.active) {
        const ImVec2 btyPt = worldToMap(ctx.worldView.bounty.targetPos);
        draw->AddCircle(btyPt, 7.5f, kU32Coral, 16, 2.0f);
    }
    DrawCrispText(draw, nullptr, 15.5f, ImVec2(origin.x + 6.0f, maxPt.y + 5.0f), kU32IceWhite, ctx.mapConfig.displayName.c_str());
}

} // namespace game::ui::hud
