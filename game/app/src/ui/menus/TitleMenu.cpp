#include "ui/menus/MenuRoutes.hpp"
#include "ui/widgets/UiTheme.hpp"
#include "engine/core/Localization.hpp"
#include "gameplay/progression/CareerCatalog.hpp"

#include <algorithm>
#include <cstdio>
#include <imgui.h>

namespace game::ui::menus {

using namespace game::ui::widgets;

void RenderTitleMenu(const SessionUiContext& ctx) {
    const ResponsiveLayout rl = ComputeResponsiveLayout(ctx.mobileInput.TouchControlsEnabled());
    const ImVec2 vpSize = rl.vpSize;
    ImDrawList* bg = ImGui::GetBackgroundDrawList();

    const float uiScale = rl.scale;
    const float pad = (rl.isCompactMobile && uiScale <= 1.05f) ? 12.0f : 24.0f * std::max(1.0f, uiScale);
    const float maxHeroW = std::max(260.0f, vpSize.x - pad * 2.0f);
    const float heroW = rl.isPortrait
        ? maxHeroW
        : std::min(maxHeroW, std::min(620.0f * std::max(1.0f, uiScale), std::max(380.0f, vpSize.x * 0.48f)));

    bg->AddRectFilledMultiColor(
        ImVec2(0.0f, 0.0f),
        ImVec2(vpSize.x * (rl.isPortrait ? 1.0f : 0.68f), vpSize.y),
        IM_COL32(9, 11, 15, 224),
        IM_COL32(9, 11, 15, rl.isPortrait ? 200 : 0),
        IM_COL32(9, 11, 15, rl.isPortrait ? 200 : 0),
        IM_COL32(9, 11, 15, 224));
    bg->AddRectFilledMultiColor(
        ImVec2(0.0f, std::max(0.0f, vpSize.y - 68.0f)),
        vpSize,
        IM_COL32(9, 11, 15, 0),
        IM_COL32(9, 11, 15, 0),
        IM_COL32(9, 11, 15, 175),
        IM_COL32(9, 11, 15, 175));

    const float slabPadX = rl.isCompactMobile ? 8.0f : 16.0f * std::max(1.0f, uiScale);
    const float heroY = rl.isCompactMobile
        ? 30.0f
        : std::clamp(vpSize.y * 0.045f, 26.0f, 64.0f);
    const float footerH = rl.isCompactMobile ? 28.0f : std::max(30.0f, ImGui::GetTextLineHeight() + 12.0f);
    DrawChamferedSlab(
        bg,
        ImVec2(std::max(4.0f, pad - slabPadX), std::max(4.0f, heroY - 18.0f)),
        ImVec2(std::min(vpSize.x - 4.0f, pad + heroW + slabPadX), vpSize.y - footerH - 8.0f),
        14.0f, IM_COL32(10, 12, 17, 150), IM_COL32(245, 158, 11, 52));
    bg->AddRectFilled(
        ImVec2(std::max(4.0f, pad - slabPadX), std::max(4.0f, heroY - 18.0f)),
        ImVec2(std::max(8.0f, pad - slabPadX + 4.0f), std::max(28.0f, heroY + 12.0f)),
        kU32Amber);

    const auto* arena = ctx.arenaCatalog.FindByPath(ctx.matchSettings.mapConfigPath);
    const auto* mode = ctx.modeDb.Find(ctx.matchSettings.modeId);
    const auto& weather = engine::scene::ArenaCatalog::FindWeather(ctx.profile.preferredWeather);
    const auto* op = ctx.operatorDb.Find(ctx.profile.equippedOperatorId);
    const auto* wep = ctx.weaponDb.Find(ctx.matchSettings.startingWeaponId);
    const auto rankInfo = gameplay::progression::ComputeRankInfo(ctx.profile.offlineXp);

    static constexpr const char* kDiffNames[4] = {"Easy", "Normal", "Hard", "Expert"};
    const char* diffLabel = kDiffNames[static_cast<size_t>(ctx.matchSettings.botDifficulty) % 4u];

    ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f), ImGuiCond_Always);
    ImGui::SetNextWindowSize(vpSize, ImGuiCond_Always);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0, 0, 0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(pad, rl.isCompactMobile ? 8.0f : (uiScale > 1.25f ? 14.0f : 22.0f)));
    if (ImGui::Begin("##TitleScreenCanvas", nullptr,
            ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove)) {

        HandleTouchDragScroll(rl.isTouchMode);

        DrawBadgePill(
            arena ? arena->environmentTag.c_str() : "TACTICAL SECTOR",
            ImVec4(0.07f, 0.08f, 0.11f, 0.92f),
            kAmber);

        char statusRight[192];
        const char* onlineTag = ctx.backend.Auth().authenticated ? "ONLINE" : "OFFLINE";
        const std::string& displayName = ctx.backend.Auth().authenticated
            ? ctx.backend.Auth().username
            : ctx.profile.playerName;
        if (ctx.profile.bestScore > 0) {
            std::snprintf(statusRight, sizeof(statusRight), "%s (%s) · RK %u · $%u CR · BEST %u",
                displayName.c_str(), onlineTag, rankInfo.rank, ctx.profile.careerCredits, ctx.profile.bestScore);
        } else {
            std::snprintf(statusRight, sizeof(statusRight), "%s (%s) · RK %u · $%u CR",
                displayName.c_str(), onlineTag, rankInfo.rank, ctx.profile.careerCredits);
        }
        const float rightW = ImGui::CalcTextSize(statusRight).x + 28.0f;
        if (!rl.isPortrait && vpSize.x - pad * 2.0f > rightW + 220.0f) {
            ImGui::SameLine(std::max(220.0f, vpSize.x - pad - rightW));
        }
        DrawBadgePill(statusRight, ImVec4(0.07f, 0.08f, 0.11f, 0.92f),
            ctx.backend.Auth().authenticated ? kMint : kZincText);

        const float bodyMaxH = std::max(180.0f, vpSize.y - ImGui::GetCursorPosY() - footerH - 12.0f);
        ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.0f, 0.0f, 0.0f, 0.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(6.0f, rl.isCompactMobile ? 4.0f : std::clamp(4.5f * uiScale, 4.0f, 7.0f)));
        ImGui::BeginChild("##HeroBlock", ImVec2(heroW, bodyMaxH), 0,
            rl.isCompactMobile ? 0 : (ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse));
        HandleTouchDragScroll(rl.isTouchMode);

        ImGui::TextColored(kAmber, "%s", engine::core::Localization::Tr("menu.title_sub", "BASTION PROTOCOL  //  TACTICAL FPS"));
        const ImVec2 ruleMin = ImGui::GetCursorScreenPos();
        ImGui::GetWindowDrawList()->AddRectFilled(
            ruleMin, ImVec2(ruleMin.x + heroW * 0.6f, ruleMin.y + 2.0f), kU32Amber);
        ImGui::Dummy(ImVec2(0.0f, rl.isCompactMobile ? 2.0f : 4.0f));
        if (ImFont* hf = HeroFont()) ImGui::PushFont(hf);
        ImGui::TextColored(kZincText, "IRONLINE OPS");
        if (HeroFont()) ImGui::PopFont();
        if ((!rl.isCompactMobile && vpSize.y >= 740.0f) || vpSize.y > 460.0f) {
            ImGui::TextWrapped("%s", arena ? arena->description.c_str() : "Modular cross-platform tactical combat arena.");
        }

        const float innerW = std::max(220.0f, ImGui::GetContentRegionAvail().x - 4.0f);
        ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.055f, 0.062f, 0.082f, 0.90f));
        ImGui::BeginChild("##DeploymentCard", ImVec2(innerW, 0.0f),
            ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY,
            ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
        ImGui::TextColored(kZincMuted, "%s", engine::core::Localization::Tr("menu.active_deployment", "ACTIVE DEPLOYMENT"));
        const float cfgBtnW = std::min(168.0f * uiScale, innerW * 0.52f);
        ImGui::SameLine(std::max(130.0f, innerW - cfgBtnW - 14.0f));
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.10f, 0.11f, 0.15f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_Text, kAmber);
        if (ImGui::Button(engine::core::Localization::Tr("menu.configure_mission", "CONFIGURE"), ImVec2(cfgBtnW, std::max(24.0f, 26.0f * uiScale)))) {
            ctx.audio.Play2D("audio/cc0/ui_click.wav", engine::audio::AudioBus::UI, 0.65f);
            ctx.returnScreen = UiScreen::TitleScreen;
            ctx.setupTab = SetupTab::Arena;
            ctx.uiScreen = UiScreen::OfflineSetup;
        }
        ImGui::PopStyleColor(2);
        ImGui::Separator();

        if (ImGui::BeginTable("##DeployGrid", 2, ImGuiTableFlags_SizingStretchSame)) {
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            ImGui::TextDisabled("ARENA (%zu)", ctx.arenaCatalog.Arenas().size());
            ImGui::TextColored(kZincText, "%s", arena ? arena->name.c_str() : ctx.mapConfig.displayName.c_str());
            ImGui::TableSetColumnIndex(1);
            ImGui::TextDisabled("MODE (%zu)", ctx.modeDb.All().size());
            ImGui::TextColored(kZincText, "%s", mode ? mode->displayName.c_str() : ctx.matchSettings.modeId.c_str());

            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            ImGui::TextDisabled("WEATHER");
            ImGui::TextColored(kZincText, "%s", weather.name);
            ImGui::TableSetColumnIndex(1);
            ImGui::TextDisabled("SQUAD");
            ImGui::TextColored(kAmber, "%s · %u Bots", diffLabel, ctx.matchSettings.botCount);

            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            ImGui::TextDisabled("OPERATOR");
            ImGui::TextColored(kMint, "%s", op ? op->name.c_str() : "Vanguard");
            ImGui::TableSetColumnIndex(1);
            ImGui::TextDisabled("PRIMARY");
            ImGui::TextColored(kZincText, "%s", wep ? wep->displayName.c_str() : ctx.matchSettings.startingWeaponId.c_str());
            ImGui::EndTable();
        }
        {
            const engine::scene::ArenaDefinition* nextWorld = nullptr;
            for (const auto& ar : ctx.arenaCatalog.Arenas()) {
                if (!ar.IsUnlocked(ctx.profile.offlineXp)) {
                    if (!nextWorld || ar.requiredXp < nextWorld->requiredXp) {
                        nextWorld = &ar;
                    }
                }
            }
            char xpBarLbl[96];
            if (nextWorld) {
                std::snprintf(xpBarLbl, sizeof(xpBarLbl), "RANK %u · %llu XP  —  Next World: %s (%llu XP)",
                    rankInfo.rank,
                    static_cast<unsigned long long>(ctx.profile.offlineXp),
                    nextWorld->name.c_str(),
                    static_cast<unsigned long long>(nextWorld->requiredXp));
            } else {
                std::snprintf(xpBarLbl, sizeof(xpBarLbl), "RANK %u (%s) · %llu XP  —  All Worlds Unlocked",
                    rankInfo.rank, rankInfo.title, static_cast<unsigned long long>(ctx.profile.offlineXp));
            }
            const float prog = nextWorld && nextWorld->requiredXp > 0
                ? std::clamp(static_cast<float>(ctx.profile.offlineXp) / static_cast<float>(nextWorld->requiredXp), 0.0f, 1.0f)
                : rankInfo.progressRatio;
            ImGui::TextColored(kAmber, "%s", xpBarLbl);
            ImGui::PushStyleColor(ImGuiCol_PlotHistogram, kAmber);
            ImGui::ProgressBar(prog, ImVec2(-1.0f, 7.0f), "");
            ImGui::PopStyleColor();
        }
        ImGui::EndChild();
        ImGui::PopStyleColor();

        const float playH = std::clamp(40.0f * uiScale, 36.0f, 52.0f);
        const float playGap = 8.0f;
        const float playW = std::floor((innerW - playGap) * 0.62f);
        const float rangeW = std::max(80.0f, innerW - playW - playGap);

        ImGui::PushStyleColor(ImGuiCol_Button, kAmber);
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, kAmberHot);
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.05f, 0.06f, 0.08f, 1.0f));
        if (ImFont* sf = SubFont()) ImGui::PushFont(sf);
        if (ImGui::Button(engine::core::Localization::Tr("menu.play_match", "PLAY MATCH"), ImVec2(playW, playH))) {
            ctx.audio.Play2D("audio/cc0/ui_confirm.wav", engine::audio::AudioBus::UI, 0.78f);
            ctx.onStartNewMatch();
        }
        ImGui::PopStyleColor(3);

        ImGui::SameLine(0.0f, playGap);
        ImGui::PushStyleColor(ImGuiCol_Button, kMint);
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.28f, 0.92f, 0.68f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.05f, 0.06f, 0.08f, 1.0f));
        if (ImGui::Button("FIRING RANGE", ImVec2(rangeW, playH))) {
            ctx.audio.Play2D("audio/cc0/ui_confirm.wav", engine::audio::AudioBus::UI, 0.78f);
            if (ctx.onStartFiringRange) {
                ctx.onStartFiringRange();
            }
        }
        if (SubFont()) ImGui::PopFont();
        ImGui::PopStyleColor(3);

        ImGui::Spacing();
        const int btnCols = (innerW < 380.0f) ? 2 : 3;
        const float colBtnW = (innerW - 6.0f * static_cast<float>(btnCols - 1)) / static_cast<float>(btnCols);
        const float navBtnH = std::clamp(34.0f * uiScale, 30.0f, 44.0f);
        const float subBtnH = std::clamp(31.0f * uiScale, 28.0f, 40.0f);

        struct NavAction { const char* label; int kind; };
        const NavAction actions[6] = {
            {engine::core::Localization::Tr("menu.armory", "TACTICAL ARMORY"), 0},
            {engine::core::Localization::Tr("menu.career", "CAREER & RANKS"), 1},
            {engine::core::Localization::Tr("menu.settings", "SETTINGS"), 2},
            {engine::core::Localization::Tr("menu.multiplayer", "MULTIPLAYER"), 3},
            {ctx.backend.Auth().authenticated
                ? engine::core::Localization::Tr("menu.leaderboards", "LEADERBOARDS")
                : engine::core::Localization::Tr("menu.online_signin", "ONLINE SIGN IN"), 4},
            {engine::core::Localization::Tr("menu.exit", "EXIT GAME"), 5},
        };
        for (int i = 0; i < 6; ++i) {
            if (i == 5) {
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.22f, 0.08f, 0.10f, 0.92f));
            } else {
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.085f, 0.095f, 0.125f, 0.94f));
            }
            const float bh = (i < 3) ? navBtnH : subBtnH;
            if (ImGui::Button(actions[i].label, ImVec2(colBtnW, bh))) {
                ctx.audio.Play2D("audio/cc0/ui_click.wav", engine::audio::AudioBus::UI, 0.65f);
                if (actions[i].kind == 0) {
                    ctx.returnScreen = UiScreen::TitleScreen;
                    ctx.storeTab = StoreTab::Weapons;
                    ctx.storeFeedback.clear();
                    ctx.uiScreen = UiScreen::BuyMenu;
                } else if (actions[i].kind == 1) {
                    ctx.returnScreen = UiScreen::TitleScreen;
                    ctx.careerTab = CareerTab::Overview;
                    ctx.uiScreen = UiScreen::CareerModal;
                } else if (actions[i].kind == 2) {
                    ctx.returnScreen = UiScreen::TitleScreen;
                    ctx.settingsTab = SettingsTab::Controls;
                    ctx.uiScreen = UiScreen::SettingsModal;
                } else if (actions[i].kind == 3) {
                    ctx.returnScreen = UiScreen::TitleScreen;
                    ctx.settingsTab = SettingsTab::Network;
                    ctx.uiScreen = UiScreen::SettingsModal;
                } else if (actions[i].kind == 4) {
                    ctx.returnScreen = UiScreen::TitleScreen;
                    ctx.careerTab = CareerTab::OnlineStats;
                    ctx.backend.RefreshAllOnlineData();
                    ctx.uiScreen = UiScreen::CareerModal;
                } else {
                    ctx.onQuit();
                }
            }
            ImGui::PopStyleColor();
            if ((i % btnCols) != (btnCols - 1) && i + 1 < 6) {
                ImGui::SameLine(0.0f, 6.0f);
            }
        }

        ImGui::PopStyleVar();
        ImGui::EndChild();
        ImGui::PopStyleColor();

        const char* footerHint = rl.isTouchMode
            ? "Left Thumb Move/Sprint · Right Swipe Look · Gyro Aim · Fire/ADS/Jump/Crouch · Top-Right Menu"
            : "WASD Move · Q/E Lean · RMB Aim · Scroll/Z Zoom · G Throw · F C4 · X Plate · V FPS/TPS · TAB Scores · B Armory";
        ImGui::TextColored(kZincMuted, "%s", footerHint);
    }
    ImGui::End();
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor();
}

} // namespace game::ui::menus
