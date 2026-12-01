#include "ui/menus/MenuRoutes.hpp"
#include "ui/widgets/UiTheme.hpp"
#include "engine/core/Localization.hpp"
#include "gameplay/progression/CareerCatalog.hpp"

#include <algorithm>
#include <cstdio>
#include <vector>
#include <imgui.h>

namespace game::ui::menus {

using namespace game::ui::widgets;

void RenderMatchSummaryModal(
    const SessionUiContext& ctx,
    const hud::GameHud& hud,
    const gameplay::game_modes::MatchSnapshot& snap) {
    const ResponsiveLayout rl = ComputeResponsiveLayout(ctx.mobileInput.TouchControlsEnabled());
    const ImVec2 maxSz = ComputeScreenModalSize(0.84f, 0.86f, 340.0f, 260.0f, rl.margin);
    ImGui::SetNextWindowPos(ImVec2(rl.vpSize.x * 0.5f, rl.vpSize.y * 0.5f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSizeConstraints(ImVec2(std::min(std::max(ScaledUiPx(540.0f), maxSz.x * 0.72f), maxSz.x), 0.0f), maxSz);
    if (!ImGui::Begin("##PostMatchOverlay", nullptr,
            ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove)) {
        ImGui::End();
        return;
    }
    HandleTouchDragScroll(rl.isTouchMode);

    const gameplay::game_modes::ActorSnapshot* localSnap = nullptr;
    for (const auto& a : snap.actors) {
        if (a.isLocalPlayer) {
            localSnap = &a;
            break;
        }
    }
    const bool won = snap.teamBased
        ? (localSnap ? (snap.winningTeam == static_cast<int32_t>(localSnap->teamId)) : (snap.winningTeam == 0))
        : (localSnap && localSnap->actorId == snap.winnerActorId);
    const uint32_t kills = localSnap ? localSnap->kills : 0;
    const uint32_t deaths = localSnap ? localSnap->deaths : 0;
    const uint32_t score = localSnap ? localSnap->score : 0;
    const auto& rew = ctx.lastMatchRewards;
    const uint32_t creditsEarned = rew.recorded ? (rew.baseCredits + rew.contractCredits) : (kills * 200u + (won ? 600u : 250u));
    const uint32_t xpEarned = rew.recorded ? (rew.baseXp + rew.contractXp) : (kills * 100u + (won ? 350u : 120u));

    ImGui::TextDisabled("%s  //  %s", snap.mapName.c_str(), snap.modeName.c_str());
    if (ImFont* hf = HeroFont()) ImGui::PushFont(hf);
    if (snap.teamBased) {
        ImGui::TextColored(won ? kAmber : kCoral,
            "%s  (%u - %u)", won ? "SECTOR SECURED" : "OPERATOR DOWN", snap.teamScores[0], snap.teamScores[1]);
    } else {
        ImGui::TextColored(won ? kAmber : kCoral,
            "%s  //  %s", won ? "MATCH VICTORY" : "MATCH FINISHED", snap.modeName.c_str());
    }
    if (HeroFont()) ImGui::PopFont();

    const auto rankInfo = gameplay::progression::ComputeRankInfo(ctx.profile.offlineXp);
    ImGui::TextColored(kMint, "REWARDS EARNED: +$%u CR   |   +%u XP   |   WALLET: $%u CR",
        creditsEarned, xpEarned, ctx.profile.careerCredits);
    if (rew.recorded && (rew.headshotXp > 0 || rew.objectiveScoreXp > 0 || rew.contractXp > 0)) {
        ImGui::TextDisabled("XP Breakdown: Combat %u XP  ·  Headshots +%u XP  ·  Objective/Score +%u XP  ·  Contracts +%u XP",
            (rew.baseXp > (rew.headshotXp + rew.objectiveScoreXp)) ? (rew.baseXp - rew.headshotXp - rew.objectiveScoreXp) : 0u,
            rew.headshotXp,
            rew.objectiveScoreXp,
            rew.contractXp);
    }
    if (rew.recorded && rew.newRank > rew.previousRank) {
        ImGui::SameLine();
        DrawBadgePill("RANK UP!", kAmber, ImVec4(0.05f, 0.06f, 0.08f, 1.0f));
    }
    char xpBarLbl[64];
    std::snprintf(xpBarLbl, sizeof(xpBarLbl), "RANK %u (%s)  //  %llu XP",
        rankInfo.rank, rankInfo.title, static_cast<unsigned long long>(rankInfo.currentXp));
    ImGui::PushStyleColor(ImGuiCol_PlotHistogram, kAmber);
    ImGui::ProgressBar(rankInfo.progressRatio, ImVec2(-1.0f, std::max(ScaledBtnH(22.0f), ImGui::GetTextLineHeight() + 6.0f)), xpBarLbl);
    ImGui::PopStyleColor();
    if (rew.recorded) {
        for (const auto& ar : ctx.arenaCatalog.Arenas()) {
            if (ar.requiredXp > 0 && rew.previousTotalXp < ar.requiredXp && rew.newTotalXp >= ar.requiredXp) {
                ImGui::TextColored(kAmber, "NEW WORLD UNLOCKED: %s (%llu XP MILESTONE)",
                    ar.name.c_str(), static_cast<unsigned long long>(ar.requiredXp));
            }
        }
        for (const auto& gm : ctx.modeDb.All()) {
            if (gm.requiredXp > 0 && rew.previousTotalXp < gm.requiredXp && rew.newTotalXp >= gm.requiredXp) {
                ImGui::TextColored(kMint, "NEW GAME MODE UNLOCKED: %s (%llu XP MILESTONE)",
                    gm.displayName.c_str(), static_cast<unsigned long long>(gm.requiredXp));
            }
        }
    }
    if (rew.recorded && (!rew.completedContracts.empty() || !rew.newlyUnlockedCamos.empty() ||
        !rew.newlyUnlockedAchievements.empty() || !rew.weaponLevelUps.empty())) {
        if (!rew.completedContracts.empty()) {
            std::string cList;
            for (size_t i = 0; i < rew.completedContracts.size(); ++i) {
                if (i > 0) cList += ", ";
                cList += rew.completedContracts[i];
            }
            ImGui::TextColored(kMint, "CONTRACTS COMPLETED (+$%u CR, +%u XP): %s",
                rew.contractCredits, rew.contractXp, cList.c_str());
        }
        if (!rew.weaponLevelUps.empty()) {
            ImGui::TextColored(kGold, "WEAPON MASTERY UP: %s", rew.weaponLevelUps.front().c_str());
        }
        if (!rew.newlyUnlockedCamos.empty()) {
            ImGui::TextColored(kAmber, "NEW CAMO UNLOCKED: %s", rew.newlyUnlockedCamos.front().c_str());
        }
        if (!rew.newlyUnlockedAchievements.empty()) {
            ImGui::TextColored(kSky, "ACHIEVEMENT UNLOCKED: %s", rew.newlyUnlockedAchievements.front().c_str());
        }
    }
    if (ctx.isOnline) {
        ImGui::TextDisabled("%s", ctx.backend.Auth().authenticated
            ? "Dedicated match results & contracts synced with backend."
            : "Online match finished (sign in under Career > Online & Leaderboard to link competitive stats).");
    }
    ImGui::Separator();
    ImGui::Spacing();

    if (ImGui::BeginTable("##SummaryStats", 4, ImGuiTableFlags_SizingStretchSame)) {
        ImGui::TableNextRow();
        ImGui::TableSetColumnIndex(0); ImGui::TextDisabled("SCORE"); ImGui::Text("%u", score);
        ImGui::TableSetColumnIndex(1); ImGui::TextDisabled("ELIMINATIONS"); ImGui::Text("%u", kills);
        ImGui::TableSetColumnIndex(2); ImGui::TextDisabled("DEATHS"); ImGui::Text("%u", deaths);
        ImGui::TableSetColumnIndex(3); ImGui::TextDisabled("BEST SCORE"); ImGui::TextColored(kAmber, "%u", ctx.profile.bestScore);
        ImGui::EndTable();
    }

    {
        gameplay::game_modes::MatchMvpSummary mvp{};
        if (!ctx.isOnline) {
            mvp = ctx.localMatch.ComputeMvpSummary();
        } else if (!snap.actors.empty()) {
            const auto* top = &snap.actors.front();
            for (const auto& a : snap.actors) {
                if (a.score > top->score || (a.score == top->score && a.kills > top->kills)) {
                    top = &a;
                }
            }
            mvp.valid = true;
            mvp.mvpName = top->displayName;
            mvp.mvpTeamId = top->teamId;
            mvp.kills = top->kills;
            mvp.deaths = top->deaths;
            mvp.score = top->score;
            mvp.highlightBadge = top->kills >= 3 ? "LETHAL FRAGGER" : "MATCH MVP";
        }
        if (mvp.valid) {
            ImGui::Spacing();
            ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.11f, 0.09f, 0.05f, 0.94f));
            if (ImGui::BeginChild("##MvpHighlightCard", ImVec2(-1.0f, 0.0f),
                    ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY,
                    ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
                DrawBadgePill("MVP SPOTLIGHT", kAmber, ImVec4(0.05f, 0.06f, 0.08f, 1.0f));
                ImGui::SameLine();
                if (ImFont* sf = SubFont()) ImGui::PushFont(sf);
                ImGui::TextColored(kAmber, "%s", mvp.mvpName.c_str());
                if (SubFont()) ImGui::PopFont();
                ImGui::SameLine();
                ImGui::TextColored(kMint, " //  %s", mvp.highlightBadge.c_str());
                ImGui::TextDisabled("%u PTS   |   %u KILLS / %u DEATHS   |   BEST STREAK %u   |   HEADSHOTS %u",
                    mvp.score, mvp.kills, mvp.deaths, mvp.bestKillstreak, mvp.headshots);
                if (mvp.potg.valid || !ctx.theater.potgSummaryText.empty()) {
                    const std::string potgTxt = mvp.potg.valid
                        ? (mvp.potg.playerName + " (" + mvp.potg.weaponName + ") · " +
                           std::to_string(mvp.potg.multiKills) + "x Multi-Kill")
                        : ctx.theater.potgSummaryText;
                    ImGui::TextColored(kMint, "PLAY OF THE GAME: %s", potgTxt.c_str());
                }
            }
            ImGui::EndChild();
            ImGui::PopStyleColor();
        }
    }

    // Top-3 Match Podium Cards (1st Gold / 2nd Silver / 3rd Bronze)
    {
        std::vector<const gameplay::game_modes::ActorSnapshot*> podium;
        podium.reserve(snap.actors.size());
        for (const auto& a : snap.actors) podium.push_back(&a);
        std::sort(podium.begin(), podium.end(), [](const auto* lhs, const auto* rhs) {
            if (lhs->score != rhs->score) return lhs->score > rhs->score;
            if (lhs->kills != rhs->kills) return lhs->kills > rhs->kills;
            return lhs->deaths < rhs->deaths;
        });
        if (!podium.empty()) {
            ImGui::Spacing();
            ImGui::TextColored(kAmber, "%s", engine::core::Localization::Tr("summary.podium", "MATCH PODIUM & MEDALS"));
            const size_t count = std::min<size_t>(3, podium.size());
            static constexpr const char* kPlaceLabels[3] = {"1ST  GOLD", "2ND  SILVER", "3RD  BRONZE"};
            static constexpr ImVec4 kPlaceCols[3] = {
                {0.96f, 0.78f, 0.24f, 1.0f},
                {0.78f, 0.84f, 0.90f, 1.0f},
                {0.82f, 0.54f, 0.30f, 1.0f}
            };
            const auto& pal = ResolveAccessibilityPalette(ctx.profile.colorblindMode);
            if (ImGui::BeginTable("##MatchPodium", static_cast<int>(count), ImGuiTableFlags_SizingStretchSame)) {
                ImGui::TableNextRow();
                for (size_t i = 0; i < count; ++i) {
                    ImGui::TableSetColumnIndex(static_cast<int>(i));
                    const auto* pa = podium[i];
                    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.08f, 0.09f, 0.12f, 0.92f));
                    char cardId[32];
                    std::snprintf(cardId, sizeof(cardId), "##Podium_%zu", i);
                    if (ImGui::BeginChild(cardId, ImVec2(0.0f, 0.0f),
                            ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY,
                            ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
                        ImGui::TextColored(kPlaceCols[i], "%s", kPlaceLabels[i]);
                        ImGui::TextColored(pa->isLocalPlayer ? pal.friendly : kZincText,
                            "%s%s", pa->displayName.c_str(), pa->isLocalPlayer ? " [YOU]" : "");
                        ImGui::TextDisabled("%u PTS  //  %uK / %uD", pa->score, pa->kills, pa->deaths);
                    }
                    ImGui::EndChild();
                    ImGui::PopStyleColor();
                }
                ImGui::EndTable();
            }
        }
    }

    ImGui::Spacing();
    hud.RenderScoreboardTable(snap, ctx.profile.colorblindMode);
    ImGui::Spacing();

    const float avail = ImGui::GetContentRegionAvail().x;
    const bool hasTheaterReplay = ctx.theater.hasClip && static_cast<bool>(ctx.theater.onOpenLastMatchReplay);
    const bool hasPotgReplay = hasTheaterReplay && ctx.theater.hasPotg && static_cast<bool>(ctx.theater.onPlayPotgReplay);
    const int btnCount = 4 + (hasTheaterReplay ? 1 : 0) + (hasPotgReplay ? 1 : 0);
    const int btnCols = (avail < ScaledUiPx(540.0f)) ? 2 : btnCount;
    const float bw = (avail - 6.0f * static_cast<float>(btnCols - 1)) / static_cast<float>(btnCols);
    const float bh = ScaledBtnH(38.0f);
    ImGui::PushStyleColor(ImGuiCol_Button, kAmber);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, kAmberHot);
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.05f, 0.06f, 0.08f, 1.0f));
    if (ImGui::Button(engine::core::Localization::Tr("summary.play_again", "PLAY AGAIN"), ImVec2(bw, bh))) ctx.onStartNewMatch();
    ImGui::PopStyleColor(3);
    int colIdx = 1;
    auto nextSlot = [&]() {
        if ((colIdx % btnCols) != 0) ImGui::SameLine(0.0f, 6.0f);
        ++colIdx;
    };
    if (hasPotgReplay) {
        nextSlot();
        ImGui::PushStyleColor(ImGuiCol_Text, kAmber);
        if (ImGui::Button("PLAY OF THE GAME", ImVec2(bw, bh))) ctx.theater.onPlayPotgReplay();
        ImGui::PopStyleColor();
    }
    if (hasTheaterReplay) {
        nextSlot();
        ImGui::PushStyleColor(ImGuiCol_Text, kMint);
        if (ImGui::Button("WATCH REPLAY", ImVec2(bw, bh))) ctx.theater.onOpenLastMatchReplay();
        ImGui::PopStyleColor();
    }
    nextSlot();
    ImGui::PushStyleColor(ImGuiCol_Text, kAmber);
    if (ImGui::Button("ARMORY", ImVec2(bw, bh))) {
        ctx.returnScreen = UiScreen::MatchSummary;
        ctx.storeFeedback.clear();
        ctx.uiScreen = UiScreen::BuyMenu;
    }
    ImGui::PopStyleColor();
    nextSlot();
    if (ImGui::Button("SETUP", ImVec2(bw, bh))) {
        ctx.returnScreen = UiScreen::MatchSummary;
        ctx.setupTab = SetupTab::Arena;
        ctx.uiScreen = UiScreen::OfflineSetup;
    }
    nextSlot();
    if (ImGui::Button(engine::core::Localization::Tr("pause.main_menu", "MAIN MENU"), ImVec2(bw, bh))) ctx.onEnterTitleScreen();

    ImGui::End();
}

} // namespace game::ui::menus
