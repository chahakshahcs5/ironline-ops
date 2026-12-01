#include "ui/menus/MenuRoutes.hpp"
#include "ui/widgets/UiTheme.hpp"
#include "engine/core/Localization.hpp"
#include "gameplay/progression/CareerCatalog.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <imgui.h>
#include <vector>

namespace game::ui::menus {

using namespace game::ui::widgets;

void RenderBackendAccountPanel(
    const SessionUiContext& ctx,
    const char* widgetIdPrefix,
    bool showProfileMetrics) {
    ImGui::PushID(widgetIdPrefix);
    const auto& auth = ctx.backend.Auth();
    const auto& onlineProf = ctx.backend.Profile();

    ImGui::BeginChild("##OnlineAuthBox", ImVec2(0.0f, 0.0f),
        ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY,
        ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);

    DrawBadgePill(
        auth.authenticated ? "ONLINE ACCOUNT" : "BACKEND CONNECTION",
        ImVec4(0.07f, 0.09f, 0.12f, 1.0f),
        auth.authenticated ? kMint : kAmber);
    if (auth.authenticated) {
        ImGui::SameLine();
        ImGui::TextColored(kZincText, "Signed in as %s", auth.username.c_str());
        if (showProfileMetrics && onlineProf.loaded) {
            ImGui::SameLine();
            DrawBadgePill(onlineProf.rankTier.c_str(), ImVec4(0.14f, 0.11f, 0.05f, 1.0f), kAmber);
            ImGui::SameLine();
            ImGui::TextColored(kAmber, "LV %u · %u MMR (PEAK %u) · STREAK %u (BEST %u) · RANKED %uW-%uL",
                onlineProf.level,
                onlineProf.mmr,
                onlineProf.peakMmr,
                onlineProf.winStreak,
                onlineProf.bestWinStreak,
                onlineProf.rankedWins,
                onlineProf.rankedMatches >= onlineProf.rankedWins ? (onlineProf.rankedMatches - onlineProf.rankedWins) : 0u);
        }
    }
    ImGui::Spacing();

    if (ctx.backendUrlBuf && ctx.backendUrlBufSize > 0) {
        const float availW = ImGui::GetContentRegionAvail().x;
        const float applyUrlW = ScaledUiPx(104.0f);
        ImGui::SetNextItemWidth(std::max(180.0f, availW - applyUrlW - 14.0f));
        ImGui::InputText("##BackendUrl", ctx.backendUrlBuf, ctx.backendUrlBufSize);
        ImGui::SameLine();
        if (ImGui::Button("APPLY URL", ImVec2(applyUrlW, ScaledBtnH(26.0f)))) {
            ctx.backend.SetBaseUrl(ctx.backendUrlBuf);
            ctx.profile.backendUrl = ctx.backend.BaseUrl();
            gameplay::progression::LocalProfileStore::Save(ctx.profile);
            ctx.backend.RefreshAllOnlineData();
        }
    }

    if (auth.authenticated) {
        if (!auth.accountId.empty()) {
            ImGui::TextDisabled("Account ID: %s", auth.accountId.c_str());
        }
        if (ImGui::Button("REFRESH STATS", ImVec2(ScaledUiPx(148.0f), ScaledBtnH(30.0f)))) {
            ctx.backend.RefreshAllOnlineData();
        }
        ImGui::SameLine();
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.24f, 0.09f, 0.11f, 0.95f));
        if (ImGui::Button("SIGN OUT", ImVec2(ScaledUiPx(124.0f), ScaledBtnH(30.0f)))) {
            ctx.backend.Logout();
        }
        ImGui::PopStyleColor();
    } else {
        static char userBuf[64] = {};
        static char passBuf[64] = {};
        if (userBuf[0] == '\0' && !ctx.profile.authUsername.empty()) {
            std::snprintf(userBuf, sizeof(userBuf), "%s", ctx.profile.authUsername.c_str());
        }

        const float halfW = std::max(140.0f, (ImGui::GetContentRegionAvail().x - 16.0f) * 0.5f);
        ImGui::SetNextItemWidth(halfW);
        ImGui::InputTextWithHint("##AuthUser", "Username", userBuf, sizeof(userBuf));
        ImGui::SameLine();
        ImGui::SetNextItemWidth(halfW);
        ImGui::InputTextWithHint("##AuthPass", "Password (min 6 chars)", passBuf, sizeof(passBuf),
            ImGuiInputTextFlags_Password);

        ImGui::BeginDisabled(auth.requestInFlight);
        ImGui::PushStyleColor(ImGuiCol_Button, kAmber);
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.05f, 0.06f, 0.08f, 1.0f));
        if (ImGui::Button(auth.requestInFlight ? "CONNECTING..." : "SIGN IN", ImVec2(ScaledUiPx(136.0f), ScaledBtnH(30.0f)))) {
            ctx.backend.SetBaseUrl(ctx.backendUrlBuf ? ctx.backendUrlBuf : ctx.profile.backendUrl);
            ctx.backend.Login(userBuf, passBuf);
            std::memset(passBuf, 0, sizeof(passBuf));
        }
        ImGui::PopStyleColor(2);
        ImGui::SameLine();
        if (ImGui::Button("REGISTER", ImVec2(ScaledUiPx(136.0f), ScaledBtnH(30.0f)))) {
            ctx.backend.SetBaseUrl(ctx.backendUrlBuf ? ctx.backendUrlBuf : ctx.profile.backendUrl);
            ctx.backend.Register(userBuf, passBuf);
            std::memset(passBuf, 0, sizeof(passBuf));
        }
        ImGui::EndDisabled();
    }

    if (!auth.statusMessage.empty()) {
        ImGui::SameLine();
        ImGui::TextColored(auth.isError ? kCoral : (auth.authenticated ? kMint : kAmber),
            "%s", auth.statusMessage.c_str());
    }

    ImGui::EndChild();
    ImGui::PopID();
}

void RenderCareerModal(
    const SessionUiContext& ctx,
    const hud::GameHud& hud,
    const gameplay::game_modes::MatchSnapshot& snap) {
    const ResponsiveLayout rl = ComputeResponsiveLayout(ctx.mobileInput.TouchControlsEnabled());
    const ImVec2 modalSize = ComputeScreenModalSize(0.88f, 0.88f, 320.0f, 240.0f, rl.margin);
    ImGui::SetNextWindowPos(ImVec2(rl.vpSize.x * 0.5f, rl.vpSize.y * 0.5f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(modalSize, ImGuiCond_Always);

    if (!ImGui::Begin("##CareerModal", nullptr,
            ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize)) {
        ImGui::End();
        return;
    }

    const auto rankInfo = gameplay::progression::ComputeRankInfo(ctx.profile.offlineXp);
    const auto& achievements = gameplay::progression::AchievementsCatalog();
    size_t unlockedAchCount = 0;
    for (const auto& ach : achievements) {
        if (std::find(ctx.profile.unlockedAchievements.begin(),
                      ctx.profile.unlockedAchievements.end(),
                      ach.id) != ctx.profile.unlockedAchievements.end()) {
            ++unlockedAchCount;
        }
    }

    // Header
    char rankBadge[32];
    std::snprintf(rankBadge, sizeof(rankBadge), "RANK %u", rankInfo.rank);
    DrawBadgePill(rankBadge, kAmber, ImVec4(0.05f, 0.06f, 0.08f, 1.0f));
    ImGui::SameLine();
    if (ImFont* sf = SubFont()) ImGui::PushFont(sf);
    ImGui::TextColored(kZincText, "%s", modalSize.x < 600.0f ? "CAREER" : engine::core::Localization::Tr("career.title", "CAREER & ACHIEVEMENTS"));
    if (SubFont()) ImGui::PopFont();
    const float closeW = std::min(ScaledUiPx(115.0f), modalSize.x * 0.25f);
    if (modalSize.x >= 600.0f) {
        ImGui::SameLine(std::max(240.0f, modalSize.x - closeW - ScaledUiPx(140.0f)));
        ImGui::TextColored(kAmber, "$%u CR", ctx.profile.careerCredits);
    }
    ImGui::SameLine(modalSize.x - closeW - 16.0f);
    if (ImGui::Button(engine::core::Localization::Tr("career.close", "CLOSE"), ImVec2(closeW, ScaledBtnH(30.0f)))) {
        gameplay::progression::LocalProfileStore::Save(ctx.profile);
        ctx.uiScreen = ctx.returnScreen;
    }
    ImGui::Separator();

    // Tabs (responsive 3-col on mobile, 6x1 on desktop)
    const int tabCols = (modalSize.x < 780.0f) ? 3 : 6;
    const float tabW = (modalSize.x - 40.0f - 8.0f * static_cast<float>(tabCols - 1)) / static_cast<float>(tabCols);
    char achTab[64];
    std::snprintf(achTab, sizeof(achTab), "ACHIEVEMENTS (%zu/%zu)", unlockedAchCount, achievements.size());
    struct CareerTabItem { CareerTab t; const char* lbl; };
    const CareerTabItem cTabs[6] = {
        {CareerTab::Overview, "OVERVIEW & RANK"},
        {CareerTab::WeaponMastery, "WEAPON MASTERY"},
        {CareerTab::Achievements, achTab},
        {CareerTab::Scoreboard, "SCOREBOARD"},
        {CareerTab::OnlineStats, "ONLINE STATS"},
        {CareerTab::Theater, "THEATER REPLAYS"},
    };
    for (int i = 0; i < 6; ++i) {
        if (DrawTabButton(cTabs[i].lbl, ctx.careerTab == cTabs[i].t, tabW, 30.0f)) {
            ctx.audio.Play2D("audio/cc0/ui_switch.wav", engine::audio::AudioBus::UI, 0.55f);
            ctx.careerTab = cTabs[i].t;
            if (cTabs[i].t == CareerTab::OnlineStats) {
                ctx.backend.RefreshAllOnlineData();
            } else if (cTabs[i].t == CareerTab::Theater && ctx.theater.onRefreshReplays) {
                ctx.theater.onRefreshReplays();
            }
        }
        if ((i % tabCols) != (tabCols - 1) && i + 1 < 6) {
            ImGui::SameLine(0.0f, 8.0f);
        }
    }
    ImGui::Separator();
    ImGui::Spacing();

    ImGui::BeginChild("##CareerBody", ImVec2(0.0f, 0.0f), false);
    HandleTouchDragScroll(rl.isTouchMode);
    if (ctx.careerTab == CareerTab::Overview) {
        const int topCols = (modalSize.x < 640.0f) ? 1 : 2;
        if (ImGui::BeginTable("##CareerTop", topCols, ImGuiTableFlags_SizingStretchSame)) {
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            const float halfW = ImGui::GetContentRegionAvail().x;
            ImGui::BeginChild("##CallsignCard", ImVec2(halfW, 0.0f),
                ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY,
                ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
            ImGui::TextDisabled("OPERATOR CALLSIGN (OFFLINE PERSISTENT)");
            static char callsignBuf[32] = {};
            if (callsignBuf[0] == '\0') {
                std::snprintf(callsignBuf, sizeof(callsignBuf), "%s", ctx.profile.playerName.c_str());
            }
            const float saveW = ScaledUiPx(80.0f);
            ImGui::SetNextItemWidth(std::max(100.0f, halfW - saveW - 22.0f));
            ImGui::InputText("##CallsignInput", callsignBuf, sizeof(callsignBuf));
            ImGui::SameLine();
            ImGui::PushStyleColor(ImGuiCol_Button, kAmber);
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.05f, 0.06f, 0.08f, 1.0f));
            if (ImGui::Button("SAVE", ImVec2(saveW, ScaledBtnH(28.0f)))) {
                if (callsignBuf[0] != '\0') {
                    ctx.profile.playerName = callsignBuf;
                    ctx.matchSettings.playerName = callsignBuf;
                    gameplay::progression::LocalProfileStore::Save(ctx.profile);
                    ctx.audio.Play2D("audio/cc0/ui_confirm.wav", engine::audio::AudioBus::UI, 0.72f);
                }
            }
            ImGui::PopStyleColor(2);
            ImGui::TextDisabled("Local non-competitive progression profile.");
            ImGui::EndChild();

            if (topCols == 2) ImGui::TableSetColumnIndex(1);
            else { ImGui::TableNextRow(); ImGui::TableSetColumnIndex(0); }
            const float rightHalfW = ImGui::GetContentRegionAvail().x;
            ImGui::BeginChild("##RankProgressCard", ImVec2(rightHalfW, 0.0f),
                ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY,
                ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
            ImGui::TextColored(kAmber, "RANK %u · %s", rankInfo.rank, rankInfo.title);
            ImGui::SameLine(std::max(160.0f, rightHalfW - 170.0f));
            if (rankInfo.isMaxRank) {
                ImGui::Text("%llu XP (MAX)", static_cast<unsigned long long>(rankInfo.currentXp));
            } else {
                ImGui::Text("%llu / %llu XP",
                    static_cast<unsigned long long>(rankInfo.currentXp),
                    static_cast<unsigned long long>(rankInfo.nextRankXp));
            }
            ImGui::PushStyleColor(ImGuiCol_PlotHistogram, kAmber);
            ImGui::ProgressBar(rankInfo.progressRatio, ImVec2(-1.0f, 18.0f), "");
            ImGui::PopStyleColor();
            const auto divInfo = gameplay::progression::ComputeRankedDivision(ctx.profile.localMmr);
            ImGui::TextColored(kMint, "DIVISION: %s  (%u SR · PEAK %u SR)",
                divInfo.tierName, divInfo.mmr, ctx.profile.peakLocalMmr);
            ImGui::EndChild();
            ImGui::EndTable();
        }

        ImGui::Spacing();
        ImGui::TextColored(kMint, "LIFETIME COMBAT METRICS");
        const float winRate = (ctx.profile.matchesPlayed > 0)
            ? (100.0f * static_cast<float>(ctx.profile.wins) / static_cast<float>(ctx.profile.matchesPlayed))
            : 0.0f;
        const float kd = (ctx.profile.totalDeaths > 0)
            ? (static_cast<float>(ctx.profile.totalKills) / static_cast<float>(ctx.profile.totalDeaths))
            : static_cast<float>(ctx.profile.totalKills);

        struct MetricCard { const char* label; std::string value; };
        const MetricCard cards[8] = {
            {"TOTAL KILLS",      std::to_string(ctx.profile.totalKills)},
            {"TOTAL DEATHS",     std::to_string(ctx.profile.totalDeaths)},
            {"K/D RATIO",        [&] { char b[16]; std::snprintf(b, sizeof(b), "%.2f", kd); return std::string(b); }()},
            {"WIN RATE",         [&] { char b[32]; std::snprintf(b, sizeof(b), "%.0f%% (%u/%u)", winRate, ctx.profile.wins, ctx.profile.matchesPlayed); return std::string(b); }()},
            {"BEST SCORE",       std::to_string(ctx.profile.bestScore)},
            {"WEAPONS OWNED",    std::to_string(ctx.profile.unlockedWeapons.size())},
            {"OPERATORS OWNED",  std::to_string(ctx.profile.unlockedOperators.size())},
            {"WALLET CREDITS",   "$" + std::to_string(ctx.profile.careerCredits)},
        };
        const int metricCols = (modalSize.x < 600.0f) ? 2 : 4;
        if (ImGui::BeginTable("##MetricsGrid", metricCols, ImGuiTableFlags_SizingStretchSame)) {
            for (int i = 0; i < 8; ++i) {
                if ((i % metricCols) == 0) ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(i % metricCols);
                ImGui::BeginChild(cards[i].label, ImVec2(ImGui::GetContentRegionAvail().x, 0.0f),
                    ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY,
                    ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
                ImGui::TextDisabled("%s", cards[i].label);
                if (ImFont* sf = SubFont()) ImGui::PushFont(sf);
                ImGui::TextColored(kZincText, "%s", cards[i].value.c_str());
                if (SubFont()) ImGui::PopFont();
                ImGui::EndChild();
            }
            ImGui::EndTable();
        }

        ImGui::Spacing();
        ImGui::TextColored(kAmber, "ACTIVE ROTATION CONTRACTS (DAILY / WEEKLY / CORE)");
        gameplay::progression::RotateContractsIfNeeded(ctx.profile);
        const int pairCols = (modalSize.x < 640.0f) ? 1 : 2;
        if (ImGui::BeginTable("##ContractsGrid", pairCols, ImGuiTableFlags_SizingStretchSame)) {
            size_t cardIdx = 0;
            for (const auto& st : ctx.profile.activeContracts) {
                const auto* def = gameplay::progression::FindContract(st.id);
                if (!def) continue;
                if ((cardIdx % static_cast<size_t>(pairCols)) == 0) ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(static_cast<int>(cardIdx % static_cast<size_t>(pairCols)));
                ++cardIdx;
                const char* cadenceTag = (def->cadence == gameplay::progression::ContractCadence::Daily)
                    ? "[DAILY] "
                    : (def->cadence == gameplay::progression::ContractCadence::Weekly ? "[WEEKLY] " : "[CORE] ");
                const float colW = ImGui::GetContentRegionAvail().x;
                ImGui::BeginChild(def->id.c_str(), ImVec2(colW, 0.0f),
                    ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY,
                    ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
                ImGui::TextColored(st.completed ? kMint : kZincText, "%s%s", cadenceTag, def->title.c_str());
                ImGui::SameLine(std::max(110.0f, colW - 96.0f));
                ImGui::TextColored(st.completed ? kMint : kAmber, st.completed ? "[COMPLETED]" : "%u / %u",
                    st.progress, def->targetCount);
                ImGui::TextDisabled("%s  (+$%u CR · +%u XP)", def->description.c_str(), def->rewardCredits, def->rewardXp);
                const float frac = static_cast<float>(std::min(st.progress, def->targetCount)) / static_cast<float>(std::max(1u, def->targetCount));
                ImGui::ProgressBar(frac, ImVec2(-1.0f, 8.0f), "");
                ImGui::EndChild();
            }
            ImGui::EndTable();
        }

        ImGui::Spacing();
        ImGui::TextColored(kMint, "XP WORLD & GAME MODE UNLOCK ROADMAP (%llu XP)",
            static_cast<unsigned long long>(ctx.profile.offlineXp));
        const int unlockCols = (modalSize.x < 640.0f) ? 1 : 2;
        if (ImGui::BeginTable("##XpUnlockRoadmap", unlockCols, ImGuiTableFlags_SizingStretchSame)) {
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            ImGui::TextColored(kAmber, "WORLDS / ARENAS");
            for (const auto& ar : ctx.arenaCatalog.Arenas()) {
                const bool unlocked = ar.IsUnlocked(ctx.profile.offlineXp);
                const float frac = (ar.requiredXp > 0)
                    ? std::clamp(static_cast<float>(ctx.profile.offlineXp) / static_cast<float>(ar.requiredXp), 0.0f, 1.0f)
                    : 1.0f;
                char rowBuf[96];
                if (unlocked) {
                    std::snprintf(rowBuf, sizeof(rowBuf), "%s  [UNLOCKED]", ar.name.c_str());
                } else {
                    std::snprintf(rowBuf, sizeof(rowBuf), "%s  (%llu XP)", ar.name.c_str(), static_cast<unsigned long long>(ar.requiredXp));
                }
                const float barH = std::max(ScaledBtnH(22.0f), ImGui::GetTextLineHeight() + 6.0f);
                ImGui::PushStyleColor(ImGuiCol_PlotHistogram, unlocked ? kMint : kAmber);
                ImGui::ProgressBar(frac, ImVec2(-1.0f, barH), rowBuf);
                ImGui::PopStyleColor();
            }
            if (unlockCols == 2) ImGui::TableSetColumnIndex(1);
            else { ImGui::TableNextRow(); ImGui::TableSetColumnIndex(0); }
            ImGui::TextColored(kAmber, "GAME MODES");
            for (const auto& gm : ctx.modeDb.All()) {
                if (gm.requiredXp == 0) continue;
                const bool unlocked = gm.IsUnlocked(ctx.profile.offlineXp);
                const float frac = std::clamp(static_cast<float>(ctx.profile.offlineXp) / static_cast<float>(gm.requiredXp), 0.0f, 1.0f);
                char rowBuf[96];
                if (unlocked) {
                    std::snprintf(rowBuf, sizeof(rowBuf), "%s  [UNLOCKED]", gm.displayName.c_str());
                } else {
                    std::snprintf(rowBuf, sizeof(rowBuf), "%s  (%llu XP)", gm.displayName.c_str(), static_cast<unsigned long long>(gm.requiredXp));
                }
                const float barH = std::max(ScaledBtnH(22.0f), ImGui::GetTextLineHeight() + 6.0f);
                ImGui::PushStyleColor(ImGuiCol_PlotHistogram, unlocked ? kMint : kAmber);
                ImGui::ProgressBar(frac, ImVec2(-1.0f, barH), rowBuf);
                ImGui::PopStyleColor();
            }
            ImGui::EndTable();
        }
    } else if (ctx.careerTab == CareerTab::Achievements) {
        const int achCols = (modalSize.x < 640.0f) ? 1 : 2;
        if (ImGui::BeginTable("##AchGrid", achCols, ImGuiTableFlags_SizingStretchSame)) {
            for (size_t i = 0; i < achievements.size(); ++i) {
                if ((i % static_cast<size_t>(achCols)) == 0) ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(static_cast<int>(i % static_cast<size_t>(achCols)));
                const auto& ach = achievements[i];
                const bool unlocked = std::find(
                    ctx.profile.unlockedAchievements.begin(),
                    ctx.profile.unlockedAchievements.end(),
                    ach.id) != ctx.profile.unlockedAchievements.end();
                const float colW = ImGui::GetContentRegionAvail().x;
                ImGui::PushStyleColor(
                    ImGuiCol_ChildBg,
                    unlocked ? ImVec4(0.14f, 0.11f, 0.06f, 0.96f) : ImVec4(0.07f, 0.08f, 0.10f, 0.90f));
                ImGui::BeginChild(ach.id, ImVec2(colW, 0.0f),
                    ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY,
                    ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
                ImGui::TextColored(unlocked ? kAmber : kZincMuted, "%s", ach.title);
                ImGui::SameLine(std::max(140.0f, colW - 102.0f));
                ImGui::TextColored(unlocked ? kMint : kZincMuted, "%s", unlocked ? "[UNLOCKED]" : "[LOCKED]");
                ImGui::TextWrapped("%s", ach.description);
                ImGui::TextColored(kMint, "Reward: +$%u CR · +%u XP", ach.rewardCredits, ach.rewardXp);
                ImGui::EndChild();
                ImGui::PopStyleColor();
            }
            ImGui::EndTable();
        }
    } else if (ctx.careerTab == CareerTab::WeaponMastery) {
        if (ImFont* sf = SubFont()) ImGui::PushFont(sf);
        ImGui::TextColored(kAmber, "ARMORY WEAPON MASTERY LADDER");
        if (SubFont()) ImGui::PopFont();
        ImGui::TextDisabled("Earn Weapon XP via eliminations (+50 XP), headshots (+35 XP), and damage dealt in combat.");
        ImGui::Spacing();

        std::vector<const gameplay::weapons::WeaponDefinition*> defs;
        for (const auto& [id, def] : ctx.weaponDb.All()) {
            (void)id;
            if (def.category != gameplay::weapons::WeaponCategory::Grenade) {
                defs.push_back(&def);
            }
        }
        std::sort(defs.begin(), defs.end(), [&](const auto* a, const auto* b) {
            const auto itA = ctx.profile.weaponMastery.find(a->id);
            const auto itB = ctx.profile.weaponMastery.find(b->id);
            const uint32_t xpA = (itA != ctx.profile.weaponMastery.end()) ? itA->second.xp : 0u;
            const uint32_t xpB = (itB != ctx.profile.weaponMastery.end()) ? itB->second.xp : 0u;
            if (xpA != xpB) return xpA > xpB;
            return a->displayName < b->displayName;
        });

        if (ImGui::BeginTable("##WeaponMasteryTbl", 6,
                ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) {
            ImGui::TableSetupColumn("WEAPON");
            ImGui::TableSetupColumn("TIER", ImGuiTableColumnFlags_WidthFixed, 132.0f);
            ImGui::TableSetupColumn("PROGRESS", ImGuiTableColumnFlags_WidthFixed, 195.0f);
            ImGui::TableSetupColumn("KILLS", ImGuiTableColumnFlags_WidthFixed, 64.0f);
            ImGui::TableSetupColumn("HEADSHOTS", ImGuiTableColumnFlags_WidthFixed, 82.0f);
            ImGui::TableSetupColumn("DAMAGE", ImGuiTableColumnFlags_WidthFixed, 84.0f);
            ImGui::TableHeadersRow();

            for (const auto* def : defs) {
                const auto it = ctx.profile.weaponMastery.find(def->id);
                const gameplay::progression::WeaponMasteryEntry wm =
                    (it != ctx.profile.weaponMastery.end()) ? it->second : gameplay::progression::WeaponMasteryEntry{};
                const auto info = gameplay::progression::ComputeWeaponMasteryInfo(wm.xp);
                const ImVec4 tierCol = (info.level >= 8) ? kCoral
                    : ((info.level >= 6) ? kGold
                        : ((info.level >= 4) ? kMint
                            : ((info.level >= 2) ? kSky : kZincMuted)));

                ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::TextColored(kZincText, "%s", def->displayName.c_str());
                ImGui::TableSetColumnIndex(1);
                ImGui::TextColored(tierCol, "Lv %u · %s", info.level, info.tierName);
                ImGui::TableSetColumnIndex(2);
                char barBuf[40];
                if (info.isMaxLevel) {
                    std::snprintf(barBuf, sizeof(barBuf), "%u XP (MAX)", info.currentXp);
                } else {
                    std::snprintf(barBuf, sizeof(barBuf), "%u / %u XP", info.currentXp, info.nextLevelXp);
                }
                ImGui::PushStyleColor(ImGuiCol_PlotHistogram, tierCol);
                ImGui::ProgressBar(info.progressRatio, ImVec2(-1.0f, 16.0f), barBuf);
                ImGui::PopStyleColor();
                ImGui::TableSetColumnIndex(3);
                ImGui::Text("%u", wm.kills);
                ImGui::TableSetColumnIndex(4);
                ImGui::Text("%u", wm.headshots);
                ImGui::TableSetColumnIndex(5);
                ImGui::Text("%llu", static_cast<unsigned long long>(wm.damage));
            }
            ImGui::EndTable();
        }
    } else if (ctx.careerTab == CareerTab::Scoreboard) {
        hud.RenderScoreboardTable(snap, ctx.profile.colorblindMode);
    } else if (ctx.careerTab == CareerTab::OnlineStats) {
        if (!ctx.backend.HasFetchedStatsOnce()) {
            ctx.backend.RefreshAllOnlineData();
        }
        RenderBackendAccountPanel(ctx, "CareerOnline", true);
        ImGui::Spacing();

        static bool sortLeaderboardByMmr = false;
        const bool loading = ctx.backend.IsLeaderboardLoading() || ctx.backend.AreMatchesLoading();
        if (ImGui::Button(loading ? "SYNCING..." : "REFRESH STATS & REPLAY REPORTS", ImVec2(std::min(ScaledUiPx(270.0f), ImGui::GetContentRegionAvail().x), ScaledBtnH(30.0f))) && !loading) {
            ctx.backend.RefreshAllOnlineData();
        }
        ImGui::SameLine(0.0f, 8.0f);
        if (DrawTabButton("SCORE RANK", !sortLeaderboardByMmr, ScaledUiPx(110.0f), 28.0f)) {
            sortLeaderboardByMmr = false;
            ctx.backend.FetchLeaderboard(false);
        }
        ImGui::SameLine(0.0f, 6.0f);
        if (DrawTabButton("ELO MMR RANK", sortLeaderboardByMmr, ScaledUiPx(122.0f), 28.0f)) {
            sortLeaderboardByMmr = true;
            ctx.backend.FetchLeaderboard(true);
        }
        if (!ctx.backend.StatsError().empty()) {
            ImGui::SameLine();
            ImGui::TextColored(kCoral, "%s", ctx.backend.StatsError().c_str());
        }
        ImGui::Spacing();

        const auto& oProf = ctx.backend.Profile();
        if (oProf.loaded && (!oProf.modeStats.empty() || !oProf.weaponStats.empty())) {
            ImGui::BeginChild("##PersistentModeWeaponSummary", ImVec2(0.0f, 0.0f),
                ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY);
            ImGui::TextColored(kMint, "PERSISTENT CAREER STATS (%u KILLS · %u HEADSHOTS · %llu DMG · %.1f%% WR)",
                oProf.kills, oProf.headshots, static_cast<unsigned long long>(oProf.damageDealt),
                oProf.matchesPlayed > 0 ? (100.0f * static_cast<float>(oProf.wins) / static_cast<float>(oProf.matchesPlayed)) : 0.0f);
            if (!oProf.modeStats.empty()) {
                std::string mLine = "Modes: ";
                for (size_t i = 0; i < oProf.modeStats.size() && i < 5; ++i) {
                    const auto& ms = oProf.modeStats[i];
                    if (i > 0) mLine += "  |  ";
                    mLine += ms.modeId + " (" + std::to_string(ms.wins) + "W/" + std::to_string(ms.matches) + "M, " + std::to_string(ms.kills) + "K)";
                }
                ImGui::TextDisabled("%s", mLine.c_str());
            }
            if (!oProf.weaponStats.empty()) {
                std::string wLine = "Weapons: ";
                for (size_t i = 0; i < oProf.weaponStats.size() && i < 5; ++i) {
                    const auto& ws = oProf.weaponStats[i];
                    if (i > 0) wLine += "  |  ";
                    wLine += ws.weaponId + " (" + std::to_string(ws.kills) + "K / " + std::to_string(ws.headshots) + "HS)";
                }
                ImGui::TextDisabled("%s", wLine.c_str());
            }
            ImGui::EndChild();
            ImGui::Spacing();
        }

        const int netCols = (modalSize.x < 700.0f) ? 1 : 2;
        if (ImGui::BeginTable("##OnlineStatsSplit", netCols, ImGuiTableFlags_SizingStretchSame)) {
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            ImGui::TextColored(kAmber, sortLeaderboardByMmr ? "RANKED ELO LEADERBOARD" : "GLOBAL LEADERBOARD");
            const auto& lb = ctx.backend.Leaderboard();
            if (lb.empty()) {
                ImGui::TextDisabled("No authoritative match scores recorded yet.");
            } else if (ImGui::BeginTable("##LeaderboardTbl", 8,
                    ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) {
                ImGui::TableSetupColumn("#", ImGuiTableColumnFlags_WidthFixed, 26.0f);
                ImGui::TableSetupColumn("OPERATOR");
                ImGui::TableSetupColumn("TIER", ImGuiTableColumnFlags_WidthFixed, 72.0f);
                ImGui::TableSetupColumn("MMR", ImGuiTableColumnFlags_WidthFixed, 54.0f);
                ImGui::TableSetupColumn("SCORE", ImGuiTableColumnFlags_WidthFixed, 58.0f);
                ImGui::TableSetupColumn("WINS", ImGuiTableColumnFlags_WidthFixed, 44.0f);
                ImGui::TableSetupColumn("K/D", ImGuiTableColumnFlags_WidthFixed, 48.0f);
                ImGui::TableSetupColumn("STRK", ImGuiTableColumnFlags_WidthFixed, 44.0f);
                ImGui::TableHeadersRow();
                for (size_t i = 0; i < lb.size(); ++i) {
                    const auto& e = lb[i];
                    const bool isSelf = !ctx.backend.Auth().accountId.empty() &&
                        e.accountId == ctx.backend.Auth().accountId;
                    ImGui::TableNextRow();
                    const ImVec4 rowCol = isSelf ? kAmber : kZincText;
                    ImGui::TableSetColumnIndex(0); ImGui::TextColored(rowCol, "%zu", i + 1);
                    ImGui::TableSetColumnIndex(1); ImGui::TextColored(rowCol, "%s", e.displayName.c_str());
                    ImGui::TableSetColumnIndex(2); ImGui::TextColored(kMint, "%s", e.rankTier.c_str());
                    ImGui::TableSetColumnIndex(3); ImGui::TextColored(rowCol, "%u", e.mmr);
                    ImGui::TableSetColumnIndex(4); ImGui::TextColored(rowCol, "%u", e.score);
                    ImGui::TableSetColumnIndex(5); ImGui::TextColored(rowCol, "%u", e.wins);
                    ImGui::TableSetColumnIndex(6); ImGui::TextColored(rowCol, "%.2f", e.kdRatio);
                    ImGui::TableSetColumnIndex(7); ImGui::TextColored(rowCol, "%u", e.winStreak);
                }
                ImGui::EndTable();
            }

            if (netCols == 2) ImGui::TableSetColumnIndex(1);
            else { ImGui::TableNextRow(); ImGui::TableSetColumnIndex(0); }
            ImGui::TextColored(kMint, "RECENT MATCH HISTORY");
            const auto& matches = ctx.backend.RecentMatches();
            if (matches.empty()) {
                ImGui::TextDisabled("No dedicated server match history recorded yet.");
            } else if (ImGui::BeginTable("##MatchHistTbl", 5,
                    ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) {
                ImGui::TableSetupColumn("MODE", ImGuiTableColumnFlags_WidthFixed, 68.0f);
                ImGui::TableSetupColumn("QUEUE", ImGuiTableColumnFlags_WidthFixed, 58.0f);
                ImGui::TableSetupColumn("MAP");
                ImGui::TableSetupColumn("PLR", ImGuiTableColumnFlags_WidthFixed, 38.0f);
                ImGui::TableSetupColumn("TOP SCORER");
                ImGui::TableHeadersRow();
                for (const auto& m : matches) {
                    ImGui::TableNextRow();
                    ImGui::TableSetColumnIndex(0); ImGui::Text("%s", m.modeId.c_str());
                    ImGui::TableSetColumnIndex(1); ImGui::TextColored(m.queueType == "ranked" ? kAmber : kZincMuted, "%s", m.queueType.c_str());
                    ImGui::TableSetColumnIndex(2); ImGui::Text("%s", m.mapId.empty() ? "-" : m.mapId.c_str());
                    ImGui::TableSetColumnIndex(3); ImGui::Text("%u", m.participantCount);
                    ImGui::TableSetColumnIndex(4); ImGui::Text("%s", m.topScorer.empty() ? "-" : m.topScorer.c_str());
                }
                ImGui::EndTable();
            }
            ImGui::EndTable();
        }

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();
        if (ImFont* sf = SubFont()) ImGui::PushFont(sf);
        ImGui::TextColored(kCoral, "ANTI-CHEAT REPLAY REVIEW QUEUE");
        if (SubFont()) ImGui::PopFont();
        if (!ctx.backend.AntiCheatStatus().empty()) {
            ImGui::SameLine();
            ImGui::TextDisabled("(%s)", ctx.backend.AntiCheatStatus().c_str());
        }
        const auto& reports = ctx.backend.AntiCheatReports();
        if (reports.empty()) {
            ImGui::TextDisabled("Clean session: no server anti-cheat telemetry flags awaiting replay review.");
        } else {
            for (size_t ri = 0; ri < reports.size() && ri < 6u; ++ri) {
                const auto& r = reports[ri];
                ImGui::PushID(static_cast<int>(ri));
                ImGui::BeginChild("##AcReportCard", ImVec2(0.0f, 0.0f),
                    ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY);
                const ImVec4 stCol = (r.reviewStatus == "cleared") ? kMint
                    : ((r.reviewStatus == "banned" || r.reviewStatus == "flagged") ? kCoral : kAmber);
                DrawBadgePill(r.reviewStatus.c_str(), ImVec4(0.11f, 0.08f, 0.09f, 1.0f), stCol);
                ImGui::SameLine();
                ImGui::Text("%s · %s · %u Warn / %u Crit · %u Replay Frames",
                    r.modeId.c_str(), r.mapId.c_str(), r.warningCount, r.criticalCount, r.replayFrameCount);
                for (const auto& sp : r.suspects) {
                    ImGui::BulletText("%s (Risk %u/100 · %uW/%uC)",
                        sp.displayName.c_str(), sp.riskScore, sp.warningCount, sp.criticalCount);
                }
                if (ctx.backend.Auth().authenticated) {
                    if (ImGui::SmallButton("CLEAR")) ctx.backend.ReviewAntiCheatReport(r.reportId, "cleared");
                    ImGui::SameLine();
                    if (ImGui::SmallButton("FLAG")) ctx.backend.ReviewAntiCheatReport(r.reportId, "flagged");
                    ImGui::SameLine();
                    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.32f, 0.09f, 0.11f, 1.0f));
                    if (ImGui::SmallButton("RESTRICT / BAN")) ctx.backend.ReviewAntiCheatReport(r.reportId, "banned");
                    ImGui::PopStyleColor();
                }
                ImGui::EndChild();
                ImGui::PopID();
            }
        }
    } else if (ctx.careerTab == CareerTab::Theater) {
        if (ImFont* sf = SubFont()) ImGui::PushFont(sf);
        ImGui::TextColored(kAmber, "THEATER MATCH ARCHIVE");
        if (SubFont()) ImGui::PopFont();
        ImGui::TextDisabled("Scrub, orbit, switch 1P POV / 3P Chase / Free Cam, and jump directly to eliminations.");
        ImGui::Spacing();

        if (ImGui::Button("REFRESH ARCHIVE", ImVec2(ScaledUiPx(168.0f), ScaledBtnH(32.0f)))) {
            if (ctx.theater.onRefreshReplays) ctx.theater.onRefreshReplays();
        }
        if (ctx.theater.hasClip) {
            ImGui::SameLine();
            ImGui::PushStyleColor(ImGuiCol_Button, kAmber);
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.05f, 0.06f, 0.08f, 1.0f));
            if (ImGui::Button("WATCH MOST RECENT MATCH", ImVec2(ScaledUiPx(220.0f), ScaledBtnH(32.0f)))) {
                if (ctx.theater.onOpenLastMatchReplay) ctx.theater.onOpenLastMatchReplay();
            }
            ImGui::PopStyleColor(2);
        }
        if (!ctx.theater.statusMsg.empty()) {
            ImGui::SameLine();
            ImGui::TextColored(kAmber, "%s", ctx.theater.statusMsg.c_str());
        }
        ImGui::Spacing();

        const auto* replays = ctx.theater.savedReplays;
        if (!replays || replays->empty()) {
            ImGui::TextDisabled("No archived replays found yet. Complete a match to save an automatic Theater recording.");
        } else if (ImGui::BeginTable("##TheaterSavedTbl", 6,
                ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) {
            ImGui::TableSetupColumn("MAP");
            ImGui::TableSetupColumn("MODE", ImGuiTableColumnFlags_WidthFixed, 92.0f);
            ImGui::TableSetupColumn("DURATION", ImGuiTableColumnFlags_WidthFixed, 86.0f);
            ImGui::TableSetupColumn("HIGHLIGHTS", ImGuiTableColumnFlags_WidthFixed, 88.0f);
            ImGui::TableSetupColumn("RECORDED", ImGuiTableColumnFlags_WidthFixed, 138.0f);
            ImGui::TableSetupColumn("PLAYBACK", ImGuiTableColumnFlags_WidthFixed, 118.0f);
            ImGui::TableHeadersRow();
            for (size_t i = 0; i < replays->size(); ++i) {
                const auto& r = (*replays)[i];
                ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::Text("%s", r.mapName.empty() ? r.mapConfigPath.c_str() : r.mapName.c_str());
                ImGui::TableSetColumnIndex(1);
                ImGui::TextColored(kAmber, "%s", r.modeId.c_str());
                ImGui::TableSetColumnIndex(2);
                ImGui::Text("%.1fs", r.durationSec);
                ImGui::TableSetColumnIndex(3);
                ImGui::Text("%u events", r.eventCount);
                ImGui::TableSetColumnIndex(4);
                ImGui::TextDisabled("%s", r.recordedAt.c_str());
                ImGui::TableSetColumnIndex(5);
                ImGui::PushID(static_cast<int>(i));
                if (ImGui::SmallButton("WATCH REPLAY") && ctx.theater.onOpenReplayFile) {
                    ctx.theater.onOpenReplayFile(r.filePath);
                }
                ImGui::PopID();
            }
            ImGui::EndTable();
        }
    }
    ImGui::EndChild();
    ImGui::End();
}

} // namespace game::ui::menus
