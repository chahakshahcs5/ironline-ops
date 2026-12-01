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
using widgets::DrawHudScrims;
using widgets::DrawSlantedParallelogram;
using widgets::DrawVerticalGradient;
using widgets::HeroFont;
using widgets::ResolveAccessibilityPalette;
using widgets::SubFont;
using widgets::kU32Coral;
using widgets::kU32IceWhite;
using widgets::kU32Mint;
using widgets::kU32MutedGray;
using widgets::kU32ObsidianBg;
using widgets::kU32Hairline;

namespace {
void RenderDegreeTape(ImDrawList* draw, float centerX, float yTop, float yawDeg, float barW) {
    const ImVec2 cMin(centerX - barW * 0.5f, yTop);
    const ImVec2 cMax(centerX + barW * 0.5f, yTop + 18.0f);

    float heading = std::fmod(yawDeg + 90.0f, 360.0f);
    if (heading < 0.0f) heading += 360.0f;

    struct Marker { float deg; const char* label; bool cardinal; };
    static constexpr Marker kMarks[] = {
        {0.0f, "N", true}, {45.0f, "NE", false}, {90.0f, "E", true}, {135.0f, "SE", false},
        {180.0f, "S", true}, {225.0f, "SW", false}, {270.0f, "W", true}, {315.0f, "NW", false}
    };
    const float pxPerDeg = 2.2f;
    draw->PushClipRect(cMin, cMax, true);
    for (int d = 0; d < 360; d += 15) {
        float diff = static_cast<float>(d) - heading;
        while (diff > 180.0f) diff -= 360.0f;
        while (diff < -180.0f) diff += 360.0f;
        const float px = centerX + diff * pxPerDeg;
        if (px < cMin.x + 8.0f || px > cMax.x - 8.0f) continue;
        draw->AddLine(ImVec2(px, cMax.y - 4.0f), ImVec2(px, cMax.y), IM_COL32(255, 255, 255, 80), 1.0f);
    }
    for (const auto& m : kMarks) {
        float diff = m.deg - heading;
        while (diff > 180.0f) diff -= 360.0f;
        while (diff < -180.0f) diff += 360.0f;
        const float px = centerX + diff * pxPerDeg;
        if (px < cMin.x + 12.0f || px > cMax.x - 12.0f) continue;
        DrawCrispText(
            draw, nullptr, 13.0f,
            ImVec2(px - (m.cardinal ? 4.0f : 8.0f), yTop + 1.0f),
            m.cardinal ? kU32Coral : kU32MutedGray,
            m.label);
    }
    draw->PopClipRect();

    draw->AddLine(ImVec2(cMin.x, cMax.y), ImVec2(cMax.x, cMax.y), IM_COL32(255, 255, 255, 28), 1.0f);
    draw->AddTriangleFilled(
        ImVec2(centerX - 3.5f, cMax.y + 4.0f),
        ImVec2(centerX + 3.5f, cMax.y + 4.0f),
        ImVec2(centerX, cMax.y - 1.0f),
        kU32Coral);
}
} // namespace

void GameHud::RenderScoreboardTable(
    const gameplay::game_modes::MatchSnapshot& snap,
    uint8_t colorblindMode) const {
    const auto& pal = ResolveAccessibilityPalette(colorblindMode);
    uint32_t topScore = 0;
    uint32_t topKills = 0;
    for (const auto& a : snap.actors) {
        topScore = std::max(topScore, a.score);
        topKills = std::max(topKills, a.kills);
    }

    if (ImGui::BeginTable("Scoreboard", 6, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) {
        ImGui::TableSetupColumn("OPERATOR");
        ImGui::TableSetupColumn("SIDE");
        ImGui::TableSetupColumn("K");
        ImGui::TableSetupColumn("D");
        ImGui::TableSetupColumn("PTS");
        ImGui::TableSetupColumn("MEDALS");
        ImGui::TableHeadersRow();

        for (const auto& a : snap.actors) {
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            if (a.isLocalPlayer) {
                ImGui::TextColored(pal.friendly, "%s [YOU]", a.displayName.c_str());
            } else {
                ImGui::TextUnformatted(a.displayName.c_str());
            }
            ImGui::TableSetColumnIndex(1);
            if (snap.teamBased) {
                const bool blue = (a.teamId == 0);
                ImGui::TextColored(
                    blue ? pal.friendly : pal.hostile,
                    "%s", blue ? "ALPHA" : "BRAVO");
            } else {
                ImGui::TextUnformatted("SOLO");
            }
            ImGui::TableSetColumnIndex(2); ImGui::Text("%u", a.kills);
            ImGui::TableSetColumnIndex(3); ImGui::Text("%u", a.deaths);
            ImGui::TableSetColumnIndex(4); ImGui::Text("%u", a.score);
            ImGui::TableSetColumnIndex(5);
            std::string medals;
            auto appendMedal = [&medals](const char* m) {
                if (!medals.empty()) medals += " · ";
                medals += m;
            };
            if (topScore > 0 && a.score == topScore) appendMedal("MVP");
            if (topKills >= 3 && a.kills == topKills) appendMedal("SLAYER");
            if (a.kills >= 10 && a.deaths <= 2) appendMedal("UNSTOPPABLE");
            else if (a.kills >= 4 && a.deaths == 0) appendMedal("IRON WALL");
            else if (a.kills >= 4 && a.kills >= a.deaths * 2) appendMedal("2.0+ K/D");
            if (medals.empty()) {
                ImGui::TextDisabled("-");
            } else {
                ImGui::TextColored(pal.objective, "%s", medals.c_str());
            }
        }
        ImGui::EndTable();
    }
}

void GameHud::RenderInGame(
    const SessionUiContext& ctx,
    const gameplay::game_modes::MatchSnapshot& snap,
    float smoothedFps,
    const char* backendName) const {
    (void)backendName;
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImDrawList* draw = ImGui::GetBackgroundDrawList();

    // Soft readability scrims keep HUD legible against bright sky and sunlit concrete.
    DrawHudScrims(draw, vp->Size);
    const auto& pal = ResolveAccessibilityPalette(ctx.profile.colorblindMode);

    const bool touchMode = ctx.mobileInput.TouchControlsEnabled();
    const bool compact = touchMode || (vp->Size.x < 940.0f || vp->Size.y < 540.0f);
    const bool portrait = (vp->Size.x < vp->Size.y * 1.05f);

    RenderCrosshairAndDamage(ctx, snap);
    RenderMinimap(ctx, snap);
    RenderKillFeed(ctx, snap);
    RenderWorldMarkers(ctx, snap);

    const float midX = vp->Size.x * 0.5f;
    const float dpiBoost = (ImGui::GetStyle().FontScaleMain > 1.30f) ? ImGui::GetStyle().FontScaleMain : 1.0f;
    const float topBoost = compact ? std::min(dpiBoost, 1.48f) : 1.0f;
    const float tapeW = compact ? std::min(220.0f * topBoost, vp->Size.x * (portrait ? 0.56f : 0.30f)) : 320.0f;
    RenderDegreeTape(draw, midX, compact ? 6.0f * topBoost : 10.0f, ctx.activeCamera.YawDeg(), tapeW);

    const int mins = static_cast<int>(snap.remainingTimeSeconds) / 60;
    const int secs = static_cast<int>(snap.remainingTimeSeconds) % 60;
    {
        char clockBuf[16];
        std::snprintf(clockBuf, sizeof(clockBuf), "%02d:%02d", mins, secs);
        const float timerY = compact ? (10.0f + 18.0f * dpiBoost) : 34.0f;
        const float timerW = compact ? (74.0f * topBoost) : 90.0f;
        const float timerH = compact ? (26.0f * topBoost) : 32.0f;
        DrawSlantedParallelogram(draw, ImVec2(midX - timerW * 0.5f + 4.0f, timerY), timerW, timerH, 6.0f, kU32ObsidianBg, kU32Hairline);
        DrawCrispText(draw, HeroFont(), compact ? 18.5f : 24.0f,
            ImVec2(midX - (compact ? 22.0f * topBoost : 27.0f), timerY + 4.0f * topBoost), kU32IceWhite, clockBuf);

        if (snap.teamBased) {
            char aBuf[16], bBuf[16];
            std::snprintf(aBuf, sizeof(aBuf), "%u", snap.teamScores[0]);
            std::snprintf(bBuf, sizeof(bBuf), "%u", snap.teamScores[1]);
            const float scW = compact ? (48.0f * topBoost) : 64.0f;
            const float scH = compact ? (24.0f * topBoost) : 28.0f;
            const float scOff = timerW * 0.5f + scW + 6.0f;
            DrawSlantedParallelogram(draw, ImVec2(midX - scOff, timerY + 2.0f), scW, scH, 6.0f, IM_COL32(20, 42, 54, 230), pal.u32Friendly);
            DrawSlantedParallelogram(draw, ImVec2(midX + timerW * 0.5f + 10.0f, timerY + 2.0f), scW, scH, 6.0f, IM_COL32(58, 20, 28, 230), pal.u32Hostile);
            DrawCrispText(draw, SubFont(), compact ? 15.5f : 20.0f, ImVec2(midX - scOff + 14.0f * topBoost, timerY + 4.0f * topBoost), pal.u32Friendly, aBuf);
            DrawCrispText(draw, SubFont(), compact ? 15.5f : 20.0f, ImVec2(midX + timerW * 0.5f + 24.0f * topBoost, timerY + 4.0f * topBoost), pal.u32Hostile, bBuf);
        }

        char metaBuf[128];
        if (ctx.isOnline) {
            if (compact) {
                std::snprintf(metaBuf, sizeof(metaBuf), "%s // %.0f FPS // %ums",
                    snap.modeName.c_str(), smoothedFps, ctx.remoteMatch.RoundTripTimeMs());
            } else {
                std::snprintf(metaBuf, sizeof(metaBuf), "%s  //  %.0f FPS  //  %s  //  %ums",
                    snap.modeName.c_str(), smoothedFps,
                    ctx.cameraRig.Perspective() == gameplay::player::CameraPerspective::FirstPerson ? "1P" : "3P",
                    ctx.remoteMatch.RoundTripTimeMs());
            }
        } else {
            std::snprintf(metaBuf, sizeof(metaBuf), compact ? "%s · %.0f FPS" : "%s  //  %.0f FPS  //  %s",
                snap.modeName.c_str(), smoothedFps,
                ctx.cameraRig.Perspective() == gameplay::player::CameraPerspective::FirstPerson ? "1P" : "3P");
        }
        const ImVec2 metaSz = ImGui::CalcTextSize(metaBuf);
        const float metaY = compact ? (timerY + timerH + 4.0f) : 67.0f;
        draw->AddRectFilled(
            ImVec2(midX - metaSz.x * 0.5f - 8.0f, metaY),
            ImVec2(midX + metaSz.x * 0.5f + 8.0f, metaY + 2.0f + metaSz.y),
            IM_COL32(10, 14, 20, 178), 3.0f);
        DrawCrispText(draw, nullptr, compact ? 11.5f : 12.5f, ImVec2(midX - metaSz.x * 0.5f, metaY + 1.0f), kU32IceWhite, metaBuf);

        const bool showZoneBanner =
            ((snap.modeId == "hardpoint" || snap.modeId == "extraction") && snap.hardpointZoneIndex >= 0) ||
            (snap.modeId == "payload" || snap.modeId == "vip_escort" || snap.modeId == "gunfight");
        if (showZoneBanner) {
            char hpBuf[96];
            if (snap.modeId == "payload") {
                std::snprintf(hpBuf, sizeof(hpBuf), "PAYLOAD CONVOY  //  %.0f%%  %s",
                    std::clamp(snap.extractionProgress, 0.0f, 1.0f) * 100.0f,
                    snap.hardpointContested ? "//  CONTESTED" : "//  STAY NEAR CONVOY");
            } else if (snap.modeId == "vip_escort") {
                if (ctx.worldView.local.valid && ctx.worldView.local.isVip) {
                    std::snprintf(hpBuf, sizeof(hpBuf), "YOU ARE THE VIP  //  REACH EXFIL PAD (%.0f%%)",
                        std::clamp(snap.extractionProgress, 0.0f, 1.0f) * 100.0f);
                } else {
                    std::snprintf(hpBuf, sizeof(hpBuf), "VIP ESCORT  //  %s (EXFIL %.0f%%)",
                        ctx.worldView.flags[0].carrierActorId != 0 ? "PROTECT OR INTERCEPT VIP" : "ROUND ACTIVE",
                        std::clamp(snap.extractionProgress, 0.0f, 1.0f) * 100.0f);
                }
            } else if (snap.modeId == "gunfight") {
                std::snprintf(hpBuf, sizeof(hpBuf), "GUNFIGHT 2V2  //  SHARED LOADOUT ELIMINATION");
            } else if (snap.modeId == "extraction") {
                if (snap.extractionProgress > 0.01f) {
                    std::snprintf(hpBuf, sizeof(hpBuf), "EXTRACTION Z%d  //  UPLOADING %.0f%%",
                        snap.hardpointZoneIndex + 1, std::clamp(snap.extractionProgress, 0.0f, 1.0f) * 100.0f);
                } else {
                    std::snprintf(hpBuf, sizeof(hpBuf), "EXFIL ZONE Z%d  //  %s  //  ROTATES %.0fs",
                        snap.hardpointZoneIndex + 1,
                        ctx.worldView.flags[0].carrierActorId != 0 ? "CORE CARRIED" : "CORE AT DROP",
                        std::max(0.0f, snap.hardpointRotateRemainingSec));
                }
            } else {
                const char* statusStr = snap.hardpointContested ? "CONTESTED" : "ACTIVE";
                std::snprintf(hpBuf, sizeof(hpBuf), "HARDPOINT P%d  //  %s  //  ROTATES %.0fs",
                    snap.hardpointZoneIndex + 1, statusStr, std::max(0.0f, snap.hardpointRotateRemainingSec));
            }
            const ImVec2 hpSz = ImGui::CalcTextSize(hpBuf);
            const ImU32 hpCol = (snap.modeId == "extraction" || snap.hardpointContested) ? pal.u32Objective : pal.u32Friendly;
            const float hpY = compact ? (metaY + metaSz.y + 6.0f) : 89.0f;
            draw->AddRectFilled(
                ImVec2(midX - hpSz.x * 0.5f - 10.0f, hpY),
                ImVec2(midX + hpSz.x * 0.5f + 10.0f, hpY + 2.0f + hpSz.y),
                IM_COL32(12, 18, 26, 200), 3.0f);
            DrawCrispText(draw, nullptr, 11.5f, ImVec2(midX - hpSz.x * 0.5f, hpY + 1.0f), hpCol, hpBuf);
        } else if (snap.roundFreezeRemainingSec > 0.05f) {
            char frzBuf[64];
            std::snprintf(frzBuf, sizeof(frzBuf), "TACTICAL FREEZE / BUY  %.1fs  [B]", snap.roundFreezeRemainingSec);
            const ImVec2 frzSz = ImGui::CalcTextSize(frzBuf);
            const float frzY = compact ? (metaY + metaSz.y + 6.0f) : 89.0f;
            draw->AddRectFilled(
                ImVec2(midX - frzSz.x * 0.5f - 10.0f, frzY),
                ImVec2(midX + frzSz.x * 0.5f + 10.0f, frzY + 2.0f + frzSz.y),
                IM_COL32(28, 20, 8, 210), 3.0f);
            DrawCrispText(draw, nullptr, 11.5f, ImVec2(midX - frzSz.x * 0.5f, frzY + 1.0f), widgets::kU32Amber, frzBuf);
        }

        if (!touchMode && ctx.worldView.activeMutatorFlags != 0u) {
            const std::string mutTxt = "MUTATORS: " +
                gameplay::game_modes::MutatorDatabase::DescribeFlags(ctx.worldView.activeMutatorFlags);
            const ImVec2 mSz = ImGui::CalcTextSize(mutTxt.c_str());
            const float mutY = (showZoneBanner || snap.roundFreezeRemainingSec > 0.05f) ? 110.0f : 89.0f;
            draw->AddRectFilled(
                ImVec2(midX - mSz.x * 0.5f - 10.0f, mutY),
                ImVec2(midX + mSz.x * 0.5f + 10.0f, mutY + 2.0f + mSz.y),
                IM_COL32(34, 24, 10, 195), 3.0f);
            DrawCrispText(draw, nullptr, 11.5f, ImVec2(midX - mSz.x * 0.5f, mutY + 1.0f), widgets::kU32Amber, mutTxt.c_str());
        }

        if (!touchMode && (ctx.worldView.blackoutRemainingSec > 0.0f || ctx.worldView.weatherSquallRemainingSec > 0.0f)) {
            float evY = (showZoneBanner || snap.roundFreezeRemainingSec > 0.05f) ? 110.0f : 89.0f;
            if (ctx.worldView.activeMutatorFlags != 0u) evY += 20.0f;
            char evBuf[96]{};
            if (ctx.worldView.blackoutRemainingSec > 0.0f && ctx.worldView.weatherSquallRemainingSec > 0.0f) {
                std::snprintf(evBuf, sizeof(evBuf), "BLACKOUT %.0fs ([L]/[N])  //  %s SQUALL %.0fs",
                    ctx.worldView.blackoutRemainingSec,
                    ctx.worldView.weatherSquallKind == 1u ? "SANDSTORM"
                        : (ctx.worldView.weatherSquallKind == 2u ? "BLIZZARD" : "STORM"),
                    ctx.worldView.weatherSquallRemainingSec);
            } else if (ctx.worldView.blackoutRemainingSec > 0.0f) {
                std::snprintf(evBuf, sizeof(evBuf), "POWER BLACKOUT %.0fs  //  [L] FLASHLIGHT / [N] THERMAL",
                    ctx.worldView.blackoutRemainingSec);
            } else {
                std::snprintf(evBuf, sizeof(evBuf), "%s SQUALL %.0fs  //  REDUCED VISIBILITY",
                    ctx.worldView.weatherSquallKind == 1u ? "SANDSTORM"
                        : (ctx.worldView.weatherSquallKind == 2u ? "BLIZZARD" : "STORM"),
                    ctx.worldView.weatherSquallRemainingSec);
            }
            const ImVec2 evSz = ImGui::CalcTextSize(evBuf);
            draw->AddRectFilled(
                ImVec2(midX - evSz.x * 0.5f - 10.0f, evY),
                ImVec2(midX + evSz.x * 0.5f + 10.0f, evY + 2.0f + evSz.y),
                IM_COL32(28, 16, 16, 210), 3.0f);
            DrawCrispText(draw, nullptr, 11.5f, ImVec2(midX - evSz.x * 0.5f, evY + 1.0f),
                ctx.worldView.blackoutRemainingSec > 0.0f ? widgets::kU32Coral : widgets::kU32Amber, evBuf);
        }

        if (!touchMode && ctx.worldView.bounty.active) {
            const auto& b = ctx.worldView.bounty;
            float bY = (showZoneBanner || snap.roundFreezeRemainingSec > 0.05f) ? 110.0f : 89.0f;
            if (ctx.worldView.activeMutatorFlags != 0u) bY += 20.0f;
            if (ctx.worldView.blackoutRemainingSec > 0.0f || ctx.worldView.weatherSquallRemainingSec > 0.0f) bY += 20.0f;
            char bBuf[96]{};
            if (b.localIsTarget) {
                std::snprintf(bBuf, sizeof(bBuf), "BOUNTY ALERT: YOU ARE HUNTED  %.0fs  //  SURVIVE +$250", b.remainingSec);
            } else {
                std::snprintf(bBuf, sizeof(bBuf), "FIELD BOUNTY: %s  %.0fs  [+$%u]",
                    b.targetName.c_str(), b.remainingSec, b.rewardCredits);
            }
            const ImVec2 bSz = ImGui::CalcTextSize(bBuf);
            draw->AddRectFilled(
                ImVec2(midX - bSz.x * 0.5f - 10.0f, bY),
                ImVec2(midX + bSz.x * 0.5f + 10.0f, bY + 2.0f + bSz.y),
                IM_COL32(36, 14, 18, 215), 3.0f);
            DrawCrispText(draw, nullptr, 11.5f, ImVec2(midX - bSz.x * 0.5f, bY + 1.0f), widgets::kU32Coral, bBuf);
        }

        if (!touchMode && !ctx.isOnline && !ctx.profile.activeContracts.empty()) {
            const auto& tel = ctx.localMatch.LocalTelemetry();
            const gameplay::progression::MatchTelemetrySummary liveSum{
                tel.kills, 0u, 0u, tel.headshots, tel.shotgunKills, tel.explosiveOrEmpHits, tel.traversalActs, false
            };
            float cy = 206.0f;
            int shown = 0;
            for (const auto& cState : ctx.profile.activeContracts) {
                if (cState.completed) continue;
                const auto* def = gameplay::progression::FindContract(cState.id);
                if (!def) continue;
                const uint32_t liveCur = std::min(def->targetCount,
                    cState.progress + gameplay::progression::EvaluateContractDelta(*def, liveSum));
                const bool doneNow = (liveCur >= def->targetCount);
                const float ratio = static_cast<float>(liveCur) / static_cast<float>(std::max(1u, def->targetCount));
                const ImVec2 cMin(22.0f, cy);
                const ImVec2 cMax(218.0f, cy + 32.0f);
                DrawChamferedSlab(draw, cMin, cMax, 6.0f, IM_COL32(12, 14, 20, 195),
                    doneNow ? kU32Mint : widgets::kU32Hairline);
                char rowBuf[80];
                std::snprintf(rowBuf, sizeof(rowBuf), "%s  %u/%u", def->title.c_str(), liveCur, def->targetCount);
                DrawCrispText(draw, nullptr, 11.5f, ImVec2(cMin.x + 8.0f, cMin.y + 5.0f),
                    doneNow ? kU32Mint : kU32IceWhite, rowBuf);
                draw->AddRectFilled(ImVec2(cMin.x + 8.0f, cMin.y + 22.0f), ImVec2(cMax.x - 8.0f, cMin.y + 26.0f),
                    IM_COL32(255, 255, 255, 24));
                if (ratio > 0.005f) {
                    draw->AddRectFilled(ImVec2(cMin.x + 8.0f, cMin.y + 22.0f),
                        ImVec2(cMin.x + 8.0f + (cMax.x - cMin.x - 16.0f) * ratio, cMin.y + 26.0f),
                        doneNow ? kU32Mint : widgets::kU32Amber);
                }
                cy += 36.0f;
                if (++shown >= 3) break;
            }
        }

        if (ctx.killcamRemainingSec > 0.0f && !ctx.spectatingActive) {
            const ImU32 kcCol = (pal.u32Hostile & 0x00FFFFFFu) |
                (static_cast<ImU32>(255.0f * std::clamp(ctx.killcamRemainingSec / 0.45f, 0.0f, 1.0f)) << 24);
            const char* skipKey = engine::input::InputActionMapper::ScancodeDisplayName(
                ctx.actionMapper.BoundScancode(engine::input::BindableAction::Jump));
            char kcBuf[96];
            if (!ctx.killcamKillerName.empty()) {
                std::snprintf(kcBuf, sizeof(kcBuf), "INSTANT REPLAY  //  %s  //  %.1fs  [%s SKIP]",
                    ctx.killcamKillerName.c_str(), ctx.killcamRemainingSec, skipKey);
            } else {
                std::snprintf(kcBuf, sizeof(kcBuf), "KILLCAM  //  %.1fs  [%s SKIP]", ctx.killcamRemainingSec, skipKey);
            }
            const float bw = std::min(vp->Size.x - 24.0f, std::max(220.0f, ImGui::CalcTextSize(kcBuf).x + 42.0f));
            const float ky = touchMode ? (vp->Size.y * 0.72f) : (vp->Size.y - 84.0f);
            DrawSlantedParallelogram(draw, ImVec2(midX - bw * 0.5f, ky), bw, 32.0f, 8.0f, kU32ObsidianBg, kcCol);
            DrawCrispText(draw, SubFont(), compact ? 14.0f : 16.0f, ImVec2(midX - (bw - 28.0f) * 0.5f, ky + 6.0f), kcCol, kcBuf);
        } else if (ctx.spectatingActive) {
            const char* prevKey = engine::input::InputActionMapper::ScancodeDisplayName(
                ctx.actionMapper.BoundScancode(engine::input::BindableAction::LeanLeft));
            const char* nextKey = engine::input::InputActionMapper::ScancodeDisplayName(
                ctx.actionMapper.BoundScancode(engine::input::BindableAction::LeanRight));
            char spBuf[96];
            std::snprintf(spBuf, sizeof(spBuf), "SPECTATING: %s   //   [%s / %s] CYCLE CAMERA",
                ctx.spectatingName.empty() ? "SQUADMATE" : ctx.spectatingName.c_str(), prevKey, nextKey);
            const float bw = std::min(vp->Size.x - 24.0f, std::max(240.0f, ImGui::CalcTextSize(spBuf).x + 40.0f));
            const float sy = touchMode ? (vp->Size.y * 0.72f) : (vp->Size.y - 84.0f);
            DrawSlantedParallelogram(draw, ImVec2(midX - bw * 0.5f, sy), bw, 32.0f, 8.0f, kU32ObsidianBg, pal.u32Friendly);
            DrawCrispText(draw, SubFont(), compact ? 14.0f : 16.0f, ImVec2(midX - (bw - 28.0f) * 0.5f, sy + 6.0f), pal.u32Friendly, spBuf);
        }

        if (ctx.worldView.bannerTimer > 0.0f && !ctx.worldView.bannerText.empty()) {
            const float bA = std::clamp(ctx.worldView.bannerTimer / 0.45f, 0.0f, 1.0f);
            DrawCrispText(draw, HeroFont(), 24.0f, ImVec2(midX - 120.0f, 94.0f),
                IM_COL32(250, 70, 85, static_cast<int>(255 * bA)), ctx.worldView.bannerText.c_str());
        }
    }

    const gameplay::game_modes::ActorSnapshot* localSnap = nullptr;
    for (const auto& a : snap.actors) {
        if (a.isLocalPlayer) {
            localSnap = &a;
            break;
        }
    }
    if (!localSnap) {
        RenderTouchControls(ctx);
        return;
    }

    const float staminaRatio = ctx.isOnline
        ? (ctx.remoteMatch.PredictedCharacter().Stamina() / std::max(1.0f, ctx.remoteMatch.PredictedCharacter().MaxStamina()))
        : (ctx.localMatch.LocalPlayer() ? (ctx.localMatch.LocalPlayer()->controller.Stamina() / std::max(1.0f, ctx.localMatch.LocalPlayer()->controller.MaxStamina())) : 1.0f);

    if (touchMode) {
        // Mobile Safe Telemetry Dock: sits bottom-center in landscape (between thumbstick & fire arc)
        // or safely tucked above touch controls in portrait mode.
        const float uiBoost = (ImGui::GetStyle().FontScaleMain > 1.30f) ? ImGui::GetStyle().FontScaleMain : 1.0f;
        const float dockW = portrait
            ? std::min(vp->Size.x - 20.0f, 360.0f * uiBoost)
            : std::clamp(vp->Size.x * 0.30f, 224.0f, 520.0f);
        const float dockH = std::clamp(56.0f * uiBoost, 54.0f, 98.0f);
        const float yTop = portrait ? std::max(185.0f, vp->Size.y - 318.0f) : (vp->Size.y - dockH - 10.0f);
        const ImVec2 pMin(midX - dockW * 0.5f, yTop);
        const ImVec2 pMax(midX + dockW * 0.5f, yTop + dockH);

        DrawChamferedSlab(draw, pMin, pMax, 10.0f, kU32ObsidianBg, kU32Mint);
        const float splitX = pMin.x + dockW * 0.52f;
        draw->AddLine(ImVec2(splitX, pMin.y + 8.0f), ImVec2(splitX, pMax.y - 8.0f), kU32Hairline, 1.0f);

        // Left half: Health, Armor, Stamina
        char hpNum[24];
        std::snprintf(hpNum, sizeof(hpNum), "%.0f HP", std::max(0.0f, localSnap->health));
        const ImU32 hpCol = (localSnap->health <= 25.0f) ? kU32Coral : kU32IceWhite;
        DrawCrispText(draw, SubFont(), 19.0f, ImVec2(pMin.x + 12.0f, pMin.y + 6.0f * uiBoost), hpCol, hpNum);

        char apNum[24];
        std::snprintf(apNum, sizeof(apNum), "%.0f AP", std::max(0.0f, localSnap->armor));
        DrawCrispText(draw, nullptr, 13.0f, ImVec2(splitX - 52.0f * uiBoost, pMin.y + 9.0f * uiBoost), kU32Mint, apNum);

        const float barLeft = pMin.x + 12.0f;
        const float barSpan = std::max(40.0f, splitX - barLeft - 12.0f);
        const float hpFrac = std::clamp(localSnap->health / std::max(1.0f, localSnap->maxHealth), 0.0f, 1.0f);
        const float apFrac = std::clamp(localSnap->armor / std::max(1.0f, localSnap->maxArmor), 0.0f, 1.0f);
        const float yBar1 = pMin.y + 30.0f * uiBoost;
        const float yBar2 = pMin.y + 37.0f * uiBoost;
        const float yBar3 = pMin.y + 43.0f * uiBoost;
        draw->AddRectFilled(ImVec2(barLeft, yBar1), ImVec2(barLeft + barSpan, yBar1 + 4.0f), IM_COL32(255, 255, 255, 24));
        if (hpFrac > 0.001f) {
            draw->AddRectFilled(ImVec2(barLeft, yBar1), ImVec2(barLeft + barSpan * hpFrac, yBar1 + 4.0f), hpCol);
        }
        draw->AddRectFilled(ImVec2(barLeft, yBar2), ImVec2(barLeft + barSpan, yBar2 + 3.0f), IM_COL32(255, 255, 255, 20));
        if (apFrac > 0.001f) {
            draw->AddRectFilled(ImVec2(barLeft, yBar2), ImVec2(barLeft + barSpan * apFrac, yBar2 + 3.0f), kU32Mint);
        }
        draw->AddRectFilled(ImVec2(barLeft, yBar3), ImVec2(barLeft + barSpan * std::clamp(staminaRatio, 0.0f, 1.0f), yBar3 + 2.5f), widgets::kU32Amber);

        // Right half: Ammo & Weapon
        const float rx = splitX + 12.0f;
        const float rSpan = std::max(40.0f, pMax.x - rx - 12.0f);
        if (ctx.worldView.local.valid) {
            const auto& loc = ctx.worldView.local;
            const uint32_t magNow = loc.ammoInMag;
            const uint32_t magMax = std::max(1u, loc.magazineSize);
            const ImU32 magCol = (magNow == 0) ? kU32Coral : ((magNow * 4 <= magMax) ? widgets::kU32Amber : kU32IceWhite);
            char ammoBuf[32];
            std::snprintf(ammoBuf, sizeof(ammoBuf), "%u / %u", magNow, loc.reserveAmmo);
            DrawCrispText(draw, SubFont(), 19.0f, ImVec2(rx, pMin.y + 6.0f * uiBoost), magCol, ammoBuf);
            DrawCrispText(draw, nullptr, 12.5f, ImVec2(rx, pMin.y + 29.0f * uiBoost), kU32MutedGray, loc.weaponDisplayName.c_str());
            const float ammoFrac = std::clamp(static_cast<float>(magNow) / static_cast<float>(magMax), 0.0f, 1.0f);
            const float yAmmoBar = pMax.y - 8.0f;
            draw->AddRectFilled(ImVec2(rx, yAmmoBar), ImVec2(rx + rSpan, yAmmoBar + 3.5f), IM_COL32(255, 255, 255, 22));
            draw->AddRectFilled(ImVec2(rx, yAmmoBar),
                ImVec2(rx + rSpan * (loc.isReloading ? loc.reloadProgress : ammoFrac), yAmmoBar + 3.5f),
                loc.isReloading ? kU32Coral : magCol);
        }
    } else {
    // Bottom-Left: Vitals & Armor Strip (Desktop)
    {
        const float x0 = 24.0f;
        const float yBot = vp->Size.y - 24.0f;
        const float yTop = yBot - 130.0f;
        const float x1 = x0 + 340.0f;
        DrawChamferedSlab(draw, ImVec2(x0, yTop), ImVec2(x1, yBot), 14.0f, kU32ObsidianBg, kU32Mint);
        DrawCornerBrackets(draw, ImVec2(x0 + 4.0f, yTop + 4.0f), ImVec2(x1 - 4.0f, yBot - 4.0f), IM_COL32(82, 226, 174, 42), 9.0f, 1.0f);

        const char* sideName = !snap.teamBased ? "SOLO" : (localSnap->teamId == 0 ? "ALPHA" : "BRAVO");
        char vitalsLabel[48];
        std::snprintf(vitalsLabel, sizeof(vitalsLabel), "OPERATOR VITALS  //  %s", sideName);
        DrawCrispText(draw, nullptr, 15.0f, ImVec2(x0 + 14.0f, yTop + 7.0f), kU32MutedGray, vitalsLabel);

        char hpBuf[16];
        std::snprintf(hpBuf, sizeof(hpBuf), "%.0f", std::max(0.0f, localSnap->health));
        const bool lowHp = localSnap->health <= 25.0f;
        const float pulse = 0.5f + 0.5f * std::sin(static_cast<float>(ImGui::GetTime()) * 6.0f);
        const ImU32 hpCol = lowHp
            ? IM_COL32(250, 70 + static_cast<int>(42.0f * pulse), 85 + static_cast<int>(28.0f * pulse), 255)
            : kU32IceWhite;
        DrawCrispText(draw, HeroFont(), 32.0f, ImVec2(x0 + 14.0f, yTop + 24.0f), hpCol, hpBuf);
        DrawCrispText(draw, nullptr, 12.5f, ImVec2(x0 + 16.0f, yTop + 57.0f), kU32MutedGray, "HEALTH");

        const float apFrac = std::clamp(localSnap->armor / std::max(1.0f, localSnap->maxArmor), 0.0f, 1.0f);
        DrawCrispText(draw, nullptr, 13.5f, ImVec2(x0 + 122.0f, yTop + 26.0f), kU32MutedGray, "ARMOR PLATE");
        for (int s = 0; s < 5; ++s) {
            const float segFill = std::clamp(apFrac * 5.0f - static_cast<float>(s), 0.0f, 1.0f);
            const ImVec2 sMin(x0 + 122.0f + static_cast<float>(s) * 38.0f, yTop + 46.0f);
            const ImVec2 sMax(sMin.x + 32.0f, sMin.y + 8.0f);
            draw->AddRectFilled(sMin, sMax, IM_COL32(255, 255, 255, 26));
            if (segFill > 0.01f) {
                DrawVerticalGradient(draw, sMin, ImVec2(sMin.x + 32.0f * segFill, sMax.y),
                    IM_COL32(96, 240, 190, 255), IM_COL32(34, 178, 138, 255));
            }
        }

        const float hpFrac = std::clamp(localSnap->health / std::max(1.0f, localSnap->maxHealth), 0.0f, 1.0f);
        const float barW = x1 - x0 - 30.0f;
        draw->AddRectFilled(ImVec2(x0 + 14.0f, yTop + 75.0f), ImVec2(x1 - 16.0f, yTop + 79.0f), IM_COL32(255, 255, 255, 25));
        if (hpFrac > 0.001f) {
            DrawVerticalGradient(draw, ImVec2(x0 + 14.0f, yTop + 75.0f),
                ImVec2(x0 + 14.0f + barW * hpFrac, yTop + 79.0f),
                lowHp ? kU32Coral : IM_COL32(246, 247, 250, 255),
                lowHp ? IM_COL32(180, 40, 55, 255) : IM_COL32(150, 170, 190, 255));
        }
        draw->AddRectFilled(ImVec2(x0 + 14.0f, yTop + 83.0f), ImVec2(x1 - 16.0f, yTop + 85.0f), IM_COL32(255, 255, 255, 20));
        draw->AddRectFilled(ImVec2(x0 + 14.0f, yTop + 83.0f),
            ImVec2(x0 + 14.0f + barW * std::clamp(staminaRatio, 0.0f, 1.0f), yTop + 85.0f), widgets::kU32Amber);

        const auto& loc = ctx.worldView.local;
        if (loc.valid && loc.flowMomentum > 0.02f) {
            const float flowW = barW * std::clamp(loc.flowMomentum, 0.0f, 1.0f);
            draw->AddRectFilled(ImVec2(x0 + 14.0f, yTop + 87.0f), ImVec2(x0 + 14.0f + flowW, yTop + 89.0f),
                IM_COL32(95, 210, 255, 245));
        }
        if (loc.valid && (loc.killstreak >= 3 || loc.stimOverdriveTimer > 0.0f || loc.flowMomentum > 0.25f)) {
            char badge[64];
            if (loc.stimOverdriveTimer > 0.0f) {
                std::snprintf(badge, sizeof(badge), "STIM OVERDRIVE %.1fs", loc.stimOverdriveTimer);
                DrawChamferedSlab(draw, ImVec2(x0, yTop - 26.0f), ImVec2(x0 + 178.0f, yTop - 4.0f), 6.0f, kU32ObsidianBg, kU32Mint);
                DrawCrispText(draw, nullptr, 12.0f, ImVec2(x0 + 10.0f, yTop - 21.0f), kU32Mint, badge);
            } else if (loc.killstreak >= 3) {
                std::snprintf(badge, sizeof(badge), "HOT STREAK x%u  //  REGEN", loc.killstreak);
                DrawChamferedSlab(draw, ImVec2(x0, yTop - 26.0f), ImVec2(x0 + 196.0f, yTop - 4.0f), 6.0f, kU32ObsidianBg, widgets::kU32Amber);
                DrawCrispText(draw, nullptr, 12.0f, ImVec2(x0 + 10.0f, yTop - 21.0f), widgets::kU32Amber, badge);
            } else {
                std::snprintf(badge, sizeof(badge), "FLOW %3.0f%%  (+SPD/RLD)", loc.flowMomentum * 100.0f);
                DrawChamferedSlab(draw, ImVec2(x0, yTop - 26.0f), ImVec2(x0 + 172.0f, yTop - 4.0f), 6.0f, kU32ObsidianBg, IM_COL32(95, 210, 255, 240));
                DrawCrispText(draw, nullptr, 12.0f, ImVec2(x0 + 10.0f, yTop - 21.0f), IM_COL32(95, 210, 255, 255), badge);
            }
        }

        char foot[96];
        std::snprintf(foot, sizeof(foot), "$%d   //   K %u D %u   //   %s",
            localSnap->credits, localSnap->kills, localSnap->deaths,
            (loc.valid && loc.buyAllowed) ? "[B] ARMORY" : "[X] PLATE");
        DrawCrispText(draw, nullptr, 14.0f, ImVec2(x0 + 14.0f, yTop + 92.0f), kU32IceWhite, foot);

        // Advanced state readout: downed / suppression / traversal / ability (clean dedicated bottom row).
        const float botRowY = yBot - 19.0f;
        if (localSnap->isDowned) {
            char downBuf[96];
            std::snprintf(downBuf, sizeof(downBuf), "DOWNED  //  BLEED-OUT %.1fs  //  HOLD [F]",
                std::max(0.0f, localSnap->bleedOutRemainingSec));
            DrawCrispText(draw, nullptr, 13.5f, ImVec2(x0 + 14.0f, botRowY), kU32Coral, downBuf);
        } else if (loc.valid && loc.isInfected) {
            DrawCrispText(draw, nullptr, 13.5f, ImVec2(x0 + 14.0f, botRowY), IM_COL32(95, 255, 110, 255), "INFECTED HUNTER");
        } else if (loc.valid && loc.livesRemaining >= 0) {
            char lvBuf[64];
            std::snprintf(lvBuf, sizeof(lvBuf), "LIVES: %d  (1-SHOT)", static_cast<int>(loc.livesRemaining));
            DrawCrispText(draw, nullptr, 13.5f, ImVec2(x0 + 14.0f, botRowY), widgets::kU32Amber, lvBuf);
        } else if (loc.valid && loc.isCorroded) {
            DrawCrispText(draw, nullptr, 13.5f, ImVec2(x0 + 14.0f, botRowY), kU32Mint, "CORRODED");
        } else if (loc.valid && loc.isCloaked) {
            DrawCrispText(draw, nullptr, 13.5f, ImVec2(x0 + 14.0f, botRowY), IM_COL32(95, 210, 255, 255), "CLOAKED");
        } else if (localSnap->suppression > 0.15f) {
            char supBuf[64];
            std::snprintf(supBuf, sizeof(supBuf), "SUPPRESSED %3.0f%%", localSnap->suppression * 100.0f);
            DrawCrispText(draw, nullptr, 13.5f, ImVec2(x0 + 14.0f, botRowY), kU32Coral, supBuf);
        } else if (localSnap->isProne || localSnap->isWallRunning || localSnap->isMantling) {
            const char* stance = localSnap->isWallRunning ? "WALL RUN" : (localSnap->isMantling ? "MANTLE" : "PRONE");
            DrawCrispText(draw, nullptr, 13.5f, ImVec2(x0 + 14.0f, botRowY), kU32Mint, stance);
        }
        if (loc.valid && loc.operatorAbility != 0u) {
            const char* abName = gameplay::player::OperatorAbilityDisplayName(
                static_cast<gameplay::player::OperatorAbility>(loc.operatorAbility));
            char abBuf[64];
            ImU32 abCol = widgets::kU32Amber;
            if (loc.abilityActiveRemainingSec > 0.05f) {
                std::snprintf(abBuf, sizeof(abBuf), "%s %.1fs", abName, loc.abilityActiveRemainingSec);
                abCol = kU32Mint;
            } else if (loc.abilityCooldown > 0.0f) {
                std::snprintf(abBuf, sizeof(abBuf), "[K] %s %.1fs", abName, loc.abilityCooldown);
                abCol = kU32MutedGray;
            } else {
                std::snprintf(abBuf, sizeof(abBuf), "[K] %s READY", abName);
            }
            const float abW = ImGui::CalcTextSize(abBuf).x * (13.5f / std::max(1.0f, ImGui::GetFontSize()));
            DrawCrispText(draw, nullptr, 13.5f, ImVec2(x1 - 14.0f - abW, botRowY), abCol, abBuf);
        }
    }

    // Bottom-Right: Weapon Telemetry & Utility Row
    {
        const float w = 345.0f;
        const float h = 114.0f;
        const ImVec2 pMin(vp->Size.x - w - 24.0f, vp->Size.y - h - 24.0f);
        const ImVec2 pMax(vp->Size.x - 24.0f, vp->Size.y - 24.0f);
        DrawChamferedSlab(draw, pMin, pMax, 14.0f, kU32ObsidianBg, kU32Coral, true);
        DrawCornerBrackets(draw, ImVec2(pMin.x + 4.0f, pMin.y + 4.0f), ImVec2(pMax.x - 4.0f, pMax.y - 4.0f), IM_COL32(250, 70, 85, 42), 9.0f, 1.0f);
        static constexpr const char* kSlotNames[3] = {"PRIMARY", "SIDEARM", "MELEE"};
        const char* slotName = "PRIMARY";
        const auto& loc = ctx.worldView.local;
        if (loc.valid) {
            const uint8_t slot = loc.activeSlot;
            slotName = kSlotNames[slot > 2 ? 2 : slot];
        }
        char weaponLabel[64];
        std::snprintf(weaponLabel, sizeof(weaponLabel), "WEAPON SYSTEM  //  %s", slotName);
        DrawCrispText(draw, nullptr, 15.0f, ImVec2(pMin.x + 14.0f, pMin.y + 7.0f), kU32MutedGray, weaponLabel);

        if (loc.valid) {
            const uint32_t magNow = loc.ammoInMag;
            const uint32_t magMax = std::max(1u, loc.magazineSize);
            const ImU32 magCol = (magNow == 0) ? kU32Coral : ((magNow * 4 <= magMax) ? widgets::kU32Amber : kU32IceWhite);

            char magStr[16], resStr[32];
            std::snprintf(magStr, sizeof(magStr), "%u", magNow);
            std::snprintf(resStr, sizeof(resStr), "/ %u", loc.reserveAmmo);
            DrawCrispText(draw, HeroFont(), 34.0f, ImVec2(pMin.x + 14.0f, pMin.y + 23.0f), magCol, magStr);
            const float numW = std::max(30.0f, ImGui::CalcTextSize(magStr).x * 1.42f + 8.0f);
            DrawCrispText(draw, SubFont(), 18.0f, ImVec2(pMin.x + 14.0f + numW, pMin.y + 33.0f), kU32MutedGray, resStr);

            const char* fmStr = (loc.activeFireMode == 1u) ? "BURST" : ((loc.activeFireMode == 0u) ? "SEMI" : "AUTO");
            std::string wpnLine = loc.weaponDisplayName + "  [" + fmStr + "]";
            if (loc.isBipodBraced) wpnLine += "  [BIPOD]";
            DrawCrispText(draw, SubFont(), 17.0f, ImVec2(pMin.x + 14.0f, pMin.y + 58.0f), kU32IceWhite, wpnLine.c_str());
            if (!loc.interactPromptText.empty()) {
                const ImVec2 prSz = ImGui::CalcTextSize(loc.interactPromptText.c_str());
                const ImVec2 vpSz = ImGui::GetIO().DisplaySize;
                const float prX = vpSz.x * 0.5f;
                const float prY = vpSz.y * 0.64f;
                draw->AddRectFilled(
                    ImVec2(prX - prSz.x * 0.5f - 12.0f, prY - 4.0f),
                    ImVec2(prX + prSz.x * 0.5f + 12.0f, prY + prSz.y + 6.0f),
                    IM_COL32(12, 16, 22, 210), 4.0f);
                DrawCrispText(draw, nullptr, 14.5f, ImVec2(prX - prSz.x * 0.5f, prY), widgets::kU32Amber, loc.interactPromptText.c_str());
            }
            if (loc.sensorRevealed) {
                DrawChamferedSlab(draw, ImVec2(pMax.x - 196.0f, pMin.y - 52.0f), ImVec2(pMax.x, pMin.y - 30.0f), 6.0f, kU32ObsidianBg, kU32Coral, true);
                DrawCrispText(draw, nullptr, 12.0f, ImVec2(pMax.x - 184.0f, pMin.y - 47.0f), kU32Coral, "SENSOR DETECTED!");
            }

            static constexpr const char* kSlotTxt[3] = {"1", "2", "3"};
            for (uint8_t s = 0; s < 3; ++s) {
                const bool act = (loc.activeSlot == s);
                const ImVec2 sMin(pMax.x - 96.0f + s * 28.0f, pMin.y + 10.0f);
                draw->AddRectFilled(sMin, ImVec2(sMin.x + 22.0f, sMin.y + 20.0f), act ? kU32Coral : IM_COL32(255, 255, 255, 22));
                if (act) draw->AddRect(sMin, ImVec2(sMin.x + 22.0f, sMin.y + 20.0f), IM_COL32(255, 190, 195, 180), 0.0f, 0, 1.0f);
                DrawCrispText(draw, nullptr, 15.0f, ImVec2(sMin.x + 6.0f, sMin.y + 2.0f), kU32IceWhite, kSlotTxt[s]);
            }

            const float ammoFrac = std::clamp(static_cast<float>(magNow) / static_cast<float>(magMax), 0.0f, 1.0f);
            draw->AddRectFilled(ImVec2(pMin.x + 14.0f, pMin.y + 78.0f), ImVec2(pMax.x - 14.0f, pMin.y + 82.0f), IM_COL32(255, 255, 255, 22));
            if (ammoFrac > 0.001f) {
                DrawVerticalGradient(draw, ImVec2(pMin.x + 14.0f, pMin.y + 78.0f),
                    ImVec2(pMin.x + 14.0f + (w - 28.0f) * ammoFrac, pMin.y + 82.0f),
                    magCol, IM_COL32(180, 60, 60, 255));
            }

            if (loc.isReloading) {
                const float rf = std::clamp(loc.reloadProgress, 0.0f, 1.0f);
                draw->AddRectFilled(ImVec2(pMin.x + 14.0f, pMax.y - 12.0f), ImVec2(pMax.x - 14.0f, pMax.y - 8.0f), IM_COL32(255, 255, 255, 28));
                draw->AddRectFilled(ImVec2(pMin.x + 14.0f, pMax.y - 12.0f), ImVec2(pMin.x + 14.0f + (w - 28.0f) * rf, pMax.y - 8.0f), kU32Coral);
            } else {
                static constexpr const char* kUtil[6] = {"4:FRG", "5:SMK", "6:FLS", "7:MOL", "8:DEC", "-:EMP"};
                for (uint8_t t = 0; t < 6; ++t) {
                    const uint8_t row = t / 3u;
                    const uint8_t col = t % 3u;
                    const ImVec2 uPos(pMin.x + 14.0f + col * 108.0f, pMax.y - 34.0f + row * 16.0f);
                    char uBuf[24];
                    std::snprintf(uBuf, sizeof(uBuf), "%s %u", kUtil[t], loc.throwableCounts[t]);
                    DrawCrispText(draw, nullptr, 14.5f, uPos, (loc.selectedThrowable == t) ? kU32Mint : kU32MutedGray, uBuf);
                }
            }

            if (loc.heldGadget != gameplay::game_modes::GadgetKind::None && loc.gadgetCharges > 0u) {
                const char* gName = "GADGET";
                if (loc.heldGadget == gameplay::game_modes::GadgetKind::SentryTurret) gName = "SENTRY TURRET";
                else if (loc.heldGadget == gameplay::game_modes::GadgetKind::BallisticBarricade) gName = "BARRICADE";
                else if (loc.heldGadget == gameplay::game_modes::GadgetKind::TrophyPod) gName = "TROPHY POD";
                else if (loc.heldGadget == gameplay::game_modes::GadgetKind::ClaymoreMine) gName = "CLAYMORE MINE";
                else if (loc.heldGadget == gameplay::game_modes::GadgetKind::MotionSensor) gName = "MOTION SENSOR";
                else if (loc.heldGadget == gameplay::game_modes::GadgetKind::JammerPod) gName = "EMP JAMMER POD";
                else if (loc.heldGadget == gameplay::game_modes::GadgetKind::TraumaStation) gName = "TRAUMA STATION";
                else if (loc.heldGadget == gameplay::game_modes::GadgetKind::ShockTrap) gName = "SHOCK TRAP";
                char gBuf[64];
                const char* deployKey = engine::input::InputActionMapper::ScancodeDisplayName(
                    ctx.actionMapper.BoundScancode(engine::input::BindableAction::DeployGadget));
                std::snprintf(gBuf, sizeof(gBuf), "[%s] %s x%u", deployKey, gName, loc.gadgetCharges);
                DrawChamferedSlab(draw, ImVec2(pMax.x - 208.0f, pMin.y - 26.0f), ImVec2(pMax.x, pMin.y - 4.0f), 6.0f, kU32ObsidianBg, kU32Mint, true);
                DrawCrispText(draw, nullptr, 12.5f, ImVec2(pMax.x - 198.0f, pMin.y - 21.0f), kU32Mint, gBuf);
            }

            {
                const float batFrac = std::clamp(loc.tacticalBattery, 0.0f, 1.0f);
                const float batX0 = pMin.x;
                const float batY0 = pMin.y - 26.0f;
                const ImU32 batBorder = loc.tacticalBatteryLocked ? kU32Coral : widgets::kU32Hairline;
                DrawChamferedSlab(draw, ImVec2(batX0, batY0), ImVec2(batX0 + 130.0f, batY0 + 22.0f), 5.0f, kU32ObsidianBg, batBorder, true);
                char batTxt[32];
                if (loc.tacticalBatteryLocked) {
                    std::snprintf(batTxt, sizeof(batTxt), "OPTICS LOCKED");
                } else {
                    std::snprintf(batTxt, sizeof(batTxt), "[L/N] BAT %d%%", static_cast<int>(batFrac * 100.0f + 0.5f));
                }
                DrawCrispText(draw, nullptr, 11.5f, ImVec2(batX0 + 8.0f, batY0 + 3.0f),
                    loc.tacticalBatteryLocked ? kU32Coral : (batFrac < 0.25f ? widgets::kU32Amber : kU32Mint), batTxt);
                draw->AddRectFilled(ImVec2(batX0 + 8.0f, batY0 + 17.0f), ImVec2(batX0 + 122.0f, batY0 + 20.0f), IM_COL32(255, 255, 255, 25));
                draw->AddRectFilled(ImVec2(batX0 + 8.0f, batY0 + 17.0f),
                    ImVec2(batX0 + 8.0f + 114.0f * batFrac, batY0 + 20.0f),
                    loc.tacticalBatteryLocked ? kU32Coral : kU32Mint);
            }

            {
                const bool s0 = loc.scorestreaks.available[0];
                const bool s1 = loc.scorestreaks.available[1];
                const bool s2 = loc.scorestreaks.available[2];
                const bool s3 = loc.scorestreaks.available[3];
                if (s0 || s1 || s2 || s3 || loc.scorestreaks.reconDroneRemainingSec > 0.0f) {
                    std::string sLine;
                    if (s0) sLine += "[7]UAV ";
                    if (s3) sLine += "[]]DRONE ";
                    if (s1) sLine += "[8]CARE ";
                    if (s2) sLine += "[9]STRIKE ";
                    if (loc.scorestreaks.reconDroneRemainingSec > 0.0f) {
                        char dbuf[32];
                        std::snprintf(dbuf, sizeof(dbuf), "DRONE %.0fs", loc.scorestreaks.reconDroneRemainingSec);
                        sLine += dbuf;
                    }
                    const float sy0 = pMin.y - (loc.sensorRevealed ? 78.0f : 52.0f);
                    DrawChamferedSlab(draw, ImVec2(pMin.x, sy0), ImVec2(pMax.x - 202.0f, sy0 + 22.0f), 5.0f, kU32ObsidianBg, widgets::kU32Amber, true);
                    DrawCrispText(draw, nullptr, 12.0f, ImVec2(pMin.x + 8.0f, sy0 + 4.0f), widgets::kU32Amber, sLine.c_str());
                }
            }
        }
    }
    } // !touchMode desktop bottom slabs

    if (ctx.scoreboardHeld) {
        ImGui::SetNextWindowPos(ImVec2(vp->Size.x * 0.5f, vp->Size.y * 0.45f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
        ImGui::SetNextWindowSize(ImVec2(std::min(680.0f, vp->Size.x - 48.0f), 0.0f), ImGuiCond_Always);
        if (ImGui::Begin("##ScoreboardModal", nullptr,
                ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoInputs)) {
            if (ImFont* sf = SubFont()) ImGui::PushFont(sf);
            ImGui::TextColored(widgets::kCoral, "LIVE STANDINGS  //  %s", snap.mapName.c_str());
            if (SubFont()) ImGui::PopFont();
            ImGui::Separator();
            RenderScoreboardTable(snap, ctx.profile.colorblindMode);
        }
        ImGui::End();
    }

    RenderFiringRange(ctx, snap);
    RenderComms(ctx, snap);
    RenderTouchControls(ctx);
}

} // namespace game::ui::hud
