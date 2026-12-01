#include "ui/hud/GameHud.hpp"
#include "ui/widgets/UiTheme.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <imgui.h>

namespace game::ui::hud {

using widgets::DrawChamferedSlab;
using widgets::DrawCrispText;
using widgets::HeroFont;
using widgets::SubFont;
using widgets::kU32Amber;
using widgets::kU32Hairline;
using widgets::kU32IceWhite;
using widgets::kU32Mint;
using widgets::kU32MutedGray;
using widgets::kU32ObsidianBg;
using widgets::kU32Sky;

void GameHud::RenderFiringRange(
    const SessionUiContext& ctx,
    const gameplay::game_modes::MatchSnapshot& /*snap*/) const {
    const auto& fr = ctx.worldView.firingRange;
    if (!fr.active) {
        return;
    }

    const ImGuiViewport* vp = ImGui::GetMainViewport();
    if (vp->Size.x < 20.0f || vp->Size.y < 20.0f) {
        return;
    }
    ImDrawList* draw = ImGui::GetBackgroundDrawList();

    // Floating distance & armor/HP bars above upright steel targets
    const float aspect = vp->Size.x / vp->Size.y;
    const glm::mat4 vpMat = ctx.activeCamera.ProjectionMatrix(aspect, true) * ctx.activeCamera.ViewMatrix();
    for (const auto& t : ctx.worldView.rangeTargets) {
        if (t.knockedDown) {
            continue;
        }
        const glm::vec3 tagWorld = t.position + glm::vec3(0.0f, 1.98f, 0.0f);
        const glm::vec4 clip = vpMat * glm::vec4(tagWorld, 1.0f);
        if (clip.w <= 0.05f) {
            continue;
        }
        const glm::vec3 ndc = glm::vec3(clip) / clip.w;
        if (std::abs(ndc.x) > 1.02f || std::abs(ndc.y) > 1.02f) {
            continue;
        }
        const float sx = (ndc.x * 0.5f + 0.5f) * vp->Size.x;
        const float sy = (0.5f - ndc.y * 0.5f) * vp->Size.y;
        const float dist = glm::length(t.position - ctx.activeCamera.Position());
        const float hpFrac = (t.maxHp > 0.1f) ? std::clamp(t.hp / t.maxHp, 0.0f, 1.0f) : 1.0f;

        char lbl[32];
        std::snprintf(lbl, sizeof(lbl), t.moving ? "%.0fm MOV" : "%.0fm", dist);
        const ImVec2 barMin(sx - 24.0f, sy);
        const ImVec2 barMax(sx + 24.0f, sy + 5.0f);
        draw->AddRectFilled(barMin, barMax, IM_COL32(10, 14, 18, 200));
        draw->AddRectFilled(barMin, ImVec2(barMin.x + 48.0f * hpFrac, barMax.y), t.moving ? kU32Sky : kU32Mint);
        draw->AddRect(barMin, barMax, kU32Hairline);
        DrawCrispText(draw, nullptr, 12.0f, ImVec2(sx - 18.0f, sy - 15.0f), kU32IceWhite, lbl);
    }

    const bool touchMode = ctx.mobileInput.TouchControlsEnabled();
    const bool compact = touchMode || (vp->Size.x < 940.0f || vp->Size.y < 540.0f);
    const float panelW = compact ? 248.0f : 302.0f;
    const float panelH = compact ? 186.0f : 212.0f;
    const float x = vp->Size.x - panelW - (compact ? 12.0f : 22.0f);
    const float y = compact ? 74.0f : 86.0f;

    DrawChamferedSlab(draw, ImVec2(x, y), ImVec2(x + panelW, y + panelH), 10.0f, kU32ObsidianBg, kU32Mint, true);
    DrawCrispText(draw, SubFont(), compact ? 13.0f : 15.0f, ImVec2(x + 12.0f, y + 8.0f), kU32Mint, "FIRING RANGE  //  TELEMETRY");

    const float accPct = (fr.shotsFired > 0u)
        ? std::min(100.0f, (static_cast<float>(fr.targetHits) * 100.0f) / static_cast<float>(fr.shotsFired))
        : 0.0f;
    const float hsPct = (fr.targetHits > 0u)
        ? std::min(100.0f, (static_cast<float>(fr.headshots) * 100.0f) / static_cast<float>(fr.targetHits))
        : 0.0f;

    char dpsBuf[48];
    std::snprintf(dpsBuf, sizeof(dpsBuf), "%.0f DPS", fr.windowDps);
    DrawCrispText(draw, HeroFont(), compact ? 22.0f : 28.0f, ImVec2(x + 12.0f, y + 29.0f), kU32Amber, dpsBuf);

    char peakBuf[48];
    std::snprintf(peakBuf, sizeof(peakBuf), "PEAK %.0f  |  ACC %.0f%%", fr.peakDps, accPct);
    DrawCrispText(draw, SubFont(), compact ? 12.5f : 14.0f, ImVec2(x + 12.0f, y + (compact ? 56.0f : 63.0f)), kU32IceWhite, peakBuf);

    char row1[64];
    std::snprintf(row1, sizeof(row1), "HITS: %u / %u    HEADSHOTS: %u (%.0f%%)",
        fr.targetHits, fr.shotsFired, fr.headshots, hsPct);
    DrawCrispText(draw, nullptr, compact ? 12.0f : 13.0f, ImVec2(x + 12.0f, y + (compact ? 78.0f : 89.0f)), kU32MutedGray, row1);

    char row2[64];
    std::snprintf(row2, sizeof(row2), "TARGETS DOWN: %u    TOTAL DMG: %.0f",
        fr.targetsDowned, fr.totalDamage);
    DrawCrispText(draw, nullptr, compact ? 12.0f : 13.0f, ImVec2(x + 12.0f, y + (compact ? 97.0f : 110.0f)), kU32MutedGray, row2);

    char row3[64];
    std::snprintf(row3, sizeof(row3), "LAST RANGE: %.1fm    LAST TTK: %.2fs",
        fr.lastHitDistanceMeters, fr.lastTtkSec);
    DrawCrispText(draw, nullptr, compact ? 12.0f : 13.0f, ImVec2(x + 12.0f, y + (compact ? 116.0f : 131.0f)), kU32Sky, row3);

    static constexpr const char* kDrillKeys[4] = {"free", "flick_30s", "strafe_30s", "precision_45s"};
    static constexpr const char* kDrillNames[4] = {"FREE PLAY", "FLICK 30s", "STRAFE 30s", "PRECISION 45s"};
    const uint8_t dMode = std::min<uint8_t>(fr.drillMode, 3u);
    const auto bestIt = ctx.profile.rangeDrillBestScores.find(kDrillKeys[dMode]);
    const uint32_t bestScore = (bestIt != ctx.profile.rangeDrillBestScores.end()) ? bestIt->second : 0u;
    char drillBuf[72];
    if (fr.drillRunning) {
        std::snprintf(drillBuf, sizeof(drillBuf), "DRILL %s  %.1fs  //  SCORE %u (BEST %u)",
            kDrillNames[dMode], fr.drillRemainingSec, fr.drillScore, bestScore);
    } else if (fr.drillCompleted) {
        std::snprintf(drillBuf, sizeof(drillBuf), "%s DONE  //  SCORE %u  (PB %u)",
            kDrillNames[dMode], fr.drillScore, bestScore);
    } else {
        std::snprintf(drillBuf, sizeof(drillBuf), "[F6] FLICK 30s  [F7] STRAFE 30s  [F8] PREC 45s");
    }
    DrawCrispText(draw, nullptr, compact ? 11.0f : 12.0f, ImVec2(x + 12.0f, y + (compact ? 136.0f : 154.0f)),
        fr.drillRunning ? kU32Amber : kU32IceWhite, drillBuf);

    const char* buyKey = engine::input::InputActionMapper::ScancodeDisplayName(
        ctx.actionMapper.BoundScancode(engine::input::BindableAction::Armory));
    const char* resetKey = engine::input::InputActionMapper::ScancodeDisplayName(
        ctx.actionMapper.BoundScancode(engine::input::BindableAction::Interact));
    char hintBuf[72];
    std::snprintf(hintBuf, sizeof(hintBuf), "[%s] SWAP LOADOUT ($0)  ·  [%s] RESET STATS", buyKey, resetKey);
    DrawCrispText(draw, nullptr, compact ? 11.0f : 12.0f, ImVec2(x + 12.0f, y + panelH - 22.0f), kU32Mint, hintBuf);
}

} // namespace game::ui::hud
