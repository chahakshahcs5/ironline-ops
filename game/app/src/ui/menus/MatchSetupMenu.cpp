#include "gameplay/progression/CareerCatalog.hpp"
#include "ui/menus/MenuRoutes.hpp"
#include "ui/widgets/MapCard.hpp"
#include "ui/widgets/PreviewViewport.hpp"
#include "ui/widgets/UiTheme.hpp"

#include <algorithm>
#include <cstdio>
#include <imgui.h>

namespace game::ui::menus {

using namespace game::ui::widgets;

void RenderMatchSetupModal(const SessionUiContext& ctx) {
    const ResponsiveLayout rl = ComputeResponsiveLayout(ctx.mobileInput.TouchControlsEnabled());
    const ImVec2 modalSize = ComputeScreenModalSize(0.90f, 0.88f, 320.0f, 240.0f, rl.margin);
    ImGui::SetNextWindowPos(ImVec2(rl.vpSize.x * 0.5f, rl.vpSize.y * 0.5f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(modalSize, ImGuiCond_Always);

    if (!ImGui::Begin("##MissionSetupModal", nullptr,
            ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize)) {
        ImGui::End();
        return;
    }

    const uint64_t playerXp = ctx.profile.offlineXp;
    const auto rankInfo = gameplay::progression::ComputeRankInfo(playerXp);
    // Header
    if (ImFont* sf = SubFont()) ImGui::PushFont(sf);
    ImGui::TextColored(kZincText, modalSize.x < 600.0f ? "MISSION SETUP" : "MISSION CONFIGURATION");
    if (SubFont()) ImGui::PopFont();
    if (modalSize.x >= 760.0f) {
        ImGui::SameLine();
        ImGui::TextColored(kAmber, "  //  RK %u (%s) · %llu XP  —  Earn XP in matches to unlock Worlds & Modes",
            rankInfo.rank, rankInfo.title, static_cast<unsigned long long>(playerXp));
    }
    const float closeW = std::min(ScaledUiPx(115.0f), modalSize.x * 0.25f);
    ImGui::SameLine(modalSize.x - closeW - 18.0f);
    if (ImGui::Button("CLOSE", ImVec2(closeW, ScaledBtnH(30.0f)))) {
        gameplay::progression::LocalProfileStore::Save(ctx.profile);
        ctx.uiScreen = ctx.returnScreen;
    }
    ImGui::Separator();

    // 4 Category Tabs (2x2 on narrow mobile portrait)
    char arenaTabLbl[32];
    char modeTabLbl[32];
    std::snprintf(arenaTabLbl, sizeof(arenaTabLbl), "ARENA (%zu)", ctx.arenaCatalog.Arenas().size());
    std::snprintf(modeTabLbl, sizeof(modeTabLbl), "MODES (%zu)", ctx.modeDb.All().size());
    const int tabCols = (modalSize.x < 620.0f) ? 2 : 4;
    const float tabW = (modalSize.x - 36.0f - 8.0f * static_cast<float>(tabCols - 1)) / static_cast<float>(tabCols);
    struct SetupTabDef { SetupTab t; const char* lbl; };
    const SetupTabDef sTabs[4] = {
        {SetupTab::Arena, arenaTabLbl},
        {SetupTab::GameMode, modeTabLbl},
        {SetupTab::Weather, "WEATHER (4)"},
        {SetupTab::Squad, "SQUAD & BOTS"},
    };
    for (int i = 0; i < 4; ++i) {
        if (DrawTabButton(sTabs[i].lbl, ctx.setupTab == sTabs[i].t, tabW, 30.0f)) {
            ctx.audio.Play2D("audio/cc0/ui_switch.wav", engine::audio::AudioBus::UI, 0.55f);
            ctx.setupTab = sTabs[i].t;
        }
        if ((i % tabCols) != (tabCols - 1) && i + 1 < 4) ImGui::SameLine(0.0f, 8.0f);
    }
    ImGui::Separator();

    const float footerReserve = (modalSize.x < 640.0f) ? 88.0f : 62.0f;
    const float bodyH = std::max(140.0f, modalSize.y - ImGui::GetCursorPosY() - footerReserve);
    ImGui::BeginChild("##SetupBody", ImVec2(0.0f, bodyH), false);
    HandleTouchDragScroll(rl.isTouchMode);
    const float availW = ImGui::GetContentRegionAvail().x;
    const bool stacked = (availW < 720.0f);
    const float leftW = stacked ? availW : (availW * 0.56f);

    const bool arenaFitsNoScroll = !stacked && (ctx.setupTab == SetupTab::Arena) && (ctx.arenaCatalog.Arenas().size() <= 9);
    ImGui::BeginChild("##SetupSelectorCol", ImVec2(leftW, stacked ? 0.0f : bodyH),
        stacked ? ImGuiChildFlags_AutoResizeY : 0,
        arenaFitsNoScroll ? (ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse) : 0);
    HandleTouchDragScroll(rl.isTouchMode);
    if (ctx.setupTab == SetupTab::Arena) {
        const auto& arenas = ctx.arenaCatalog.Arenas();
        const int aCols = (leftW >= 460.0f) ? 3 : ((leftW >= 300.0f) ? 2 : 1);
        const int rows = static_cast<int>((arenas.size() + static_cast<size_t>(aCols) - 1u) / static_cast<size_t>(aCols));
        const float cardW = (leftW - 8.0f * static_cast<float>(aCols - 1) - (arenaFitsNoScroll ? 2.0f : 12.0f)) / static_cast<float>(aCols);
        const float cardH = arenaFitsNoScroll
            ? std::max(115.0f, std::floor((bodyH - 8.0f * static_cast<float>(std::max(0, rows - 1)) - 4.0f) / static_cast<float>(std::max(1, rows))))
            : ScaledUiPx(156.0f);
        for (size_t i = 0; i < arenas.size(); ++i) {
            const auto& ar = arenas[i];
            const bool sel = (ctx.matchSettings.mapConfigPath == ar.mapPath);
            const bool unlocked = ar.IsUnlocked(playerXp);
            const auto rectIt = ctx.allArenaPreviewRects.find(ar.id);
            const ArenaPreviewRectSet* rectPtr = (rectIt != ctx.allArenaPreviewRects.end()) ? &rectIt->second : nullptr;
            if (DrawMapThumbnailCard(
                    ar.id.c_str(), ar.name.c_str(), ar.description.c_str(),
                    ar.environmentTag.c_str(), static_cast<int>(ar.biomeIndex), sel, ImVec2(cardW, cardH),
                    rectPtr, unlocked, playerXp, ar.requiredXp)) {
                if (unlocked) {
                    ctx.audio.Play2D("audio/cc0/ui_click.wav", engine::audio::AudioBus::UI, 0.65f);
                    ctx.profile.preferredMapPath = ar.mapPath;
                    ctx.onLoadMap(ar.mapPath);
                } else {
                    ctx.audio.Play2D("audio/dry_fire.wav", engine::audio::AudioBus::UI, 0.50f);
                }
            }
            if ((static_cast<int>(i) % aCols) != (aCols - 1) && i + 1 < arenas.size()) ImGui::SameLine(0.0f, 8.0f);
        }
    } else if (ctx.setupTab == SetupTab::GameMode) {
        const auto& modes = ctx.modeDb.All();
        const int mCols = (leftW < 420.0f) ? 1 : 2;
        if (ImGui::BeginTable("##ModesGrid", mCols, ImGuiTableFlags_SizingStretchSame)) {
            for (size_t i = 0; i < modes.size(); ++i) {
                if ((i % static_cast<size_t>(mCols)) == 0) ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(static_cast<int>(i % static_cast<size_t>(mCols)));
                const auto& m = modes[i];
                const bool sel = (m.id == ctx.matchSettings.modeId);
                const bool unlocked = m.IsUnlocked(playerXp);
                const float cellW = ImGui::GetContentRegionAvail().x;
                ImGui::PushStyleColor(ImGuiCol_ChildBg,
                    !unlocked ? ImVec4(0.055f, 0.06f, 0.08f, 0.85f)
                              : (sel ? ImVec4(0.14f, 0.11f, 0.06f, 0.96f) : ImVec4(0.07f, 0.08f, 0.10f, 0.92f)));
                ImGui::BeginChild(m.id.c_str(), ImVec2(cellW, 0.0f),
                    ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY,
                    ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
                if (ImFont* sf = SubFont()) ImGui::PushFont(sf);
                ImGui::TextColored(!unlocked ? kCoral : (sel ? kAmber : kZincText), "%s", m.displayName.c_str());
                if (SubFont()) ImGui::PopFont();
                ImGui::TextDisabled("%s · Limit %u · %.0fs",
                    m.teamBased ? "TEAM" : "FFA", m.scoreLimit, m.durationSeconds);
                if (!unlocked) {
                    const float xpFrac = (m.requiredXp > 0)
                        ? std::clamp(static_cast<float>(playerXp) / static_cast<float>(m.requiredXp), 0.0f, 1.0f)
                        : 0.0f;
                    char lockBtn[64];
                    std::snprintf(lockBtn, sizeof(lockBtn), "LOCKED · %llu / %llu XP",
                        static_cast<unsigned long long>(std::min(playerXp, m.requiredXp)),
                        static_cast<unsigned long long>(m.requiredXp));
                    ImGui::PushStyleColor(ImGuiCol_PlotHistogram, kAmber);
                    const float lockBarH = std::max(ScaledBtnH(26.0f), ImGui::GetTextLineHeight() + 6.0f);
                    ImGui::ProgressBar(xpFrac, ImVec2(-1.0f, lockBarH), lockBtn);
                    ImGui::PopStyleColor();
                } else {
                    ImGui::PushStyleColor(ImGuiCol_Button, sel ? kAmber : ImVec4(0.13f, 0.15f, 0.19f, 1.0f));
                    ImGui::PushStyleColor(ImGuiCol_Text, sel ? ImVec4(0.05f, 0.06f, 0.08f, 1.0f) : kZincText);
                    if (ImGui::Button(sel ? "SELECTED" : "SELECT MODE", ImVec2(-1.0f, ScaledBtnH(26.0f)))) {
                        ctx.audio.Play2D("audio/cc0/ui_click.wav", engine::audio::AudioBus::UI, 0.65f);
                        ctx.matchSettings.modeId = m.id;
                        ctx.profile.preferredModeId = m.id;
                    }
                    ImGui::PopStyleColor(2);
                }
                ImGui::EndChild();
                ImGui::PopStyleColor();
            }
            ImGui::EndTable();
        }
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::TextColored(kMint, "MUTATOR PLAYLIST");
        if (!ctx.backend.Mutators().featuredId.empty() && ctx.backend.Mutators().loaded) {
            ImGui::SameLine();
            ImGui::TextDisabled("Weekly Featured: %s", ctx.backend.Mutators().featuredId.c_str());
        }
        const auto& pls = ctx.mutatorDb.All();
        const float pW = (leftW - 24.0f) / std::max<size_t>(1, pls.size());
        for (size_t i = 0; i < pls.size(); ++i) {
            const auto& pl = pls[i];
            const bool pSel = (ctx.matchSettings.mutatorPlaylistId == pl.id);
            if (DrawTabButton(pl.name.c_str(), pSel, pW, 30.0f)) {
                ctx.audio.Play2D("audio/cc0/ui_switch.wav", engine::audio::AudioBus::UI, 0.55f);
                ctx.matchSettings.mutatorPlaylistId = pl.id;
                ctx.matchSettings.mutatorFlags = pl.flags;
                ctx.matchSettings.mutatorGravityScale = pl.gravityScale;
                ctx.matchSettings.mutatorDamageScale = pl.damageScale;
                ctx.matchSettings.mutatorSpeedScale = pl.speedScale;
                ctx.profile.preferredMutatorId = pl.id;
                ctx.profile.customMutatorFlags = pl.flags;
            }
            if (i + 1 < pls.size()) ImGui::SameLine(0.0f, 6.0f);
        }
    } else if (ctx.setupTab == SetupTab::Weather) {
        const auto& weathers = engine::scene::ArenaCatalog::WeatherOptions();
        const int wCols = (leftW < 420.0f) ? 1 : 2;
        if (ImGui::BeginTable("##WeatherGrid", wCols, ImGuiTableFlags_SizingStretchSame)) {
            for (size_t i = 0; i < weathers.size(); ++i) {
                if ((i % static_cast<size_t>(wCols)) == 0) ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(static_cast<int>(i % static_cast<size_t>(wCols)));
                const auto& w = weathers[i];
                const bool sel = (ctx.profile.preferredWeather == w.index);
                const float cellW = ImGui::GetContentRegionAvail().x;
                ImGui::PushStyleColor(ImGuiCol_ChildBg, sel ? ImVec4(0.14f, 0.11f, 0.06f, 0.96f) : ImVec4(0.07f, 0.08f, 0.10f, 0.92f));
                ImGui::BeginChild(w.id, ImVec2(cellW, 0.0f),
                    ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY,
                    ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
                DrawBadgePill(w.tag, ImVec4(w.swatchColor.r * 0.35f, w.swatchColor.g * 0.35f, w.swatchColor.b * 0.35f, 1.0f), kZincText);
                ImGui::SameLine();
                if (ImFont* sf = SubFont()) ImGui::PushFont(sf);
                ImGui::TextColored(sel ? kAmber : kZincText, "%s", w.name);
                if (SubFont()) ImGui::PopFont();
                ImGui::TextWrapped("%s", w.description);
                ImGui::Spacing();
                ImGui::PushStyleColor(ImGuiCol_Button, sel ? kAmber : ImVec4(0.13f, 0.15f, 0.19f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_Text, sel ? ImVec4(0.05f, 0.06f, 0.08f, 1.0f) : kZincText);
                if (ImGui::Button(sel ? "ACTIVE WEATHER" : "APPLY WEATHER", ImVec2(-1.0f, ScaledBtnH(28.0f)))) {
                    ctx.audio.Play2D("audio/cc0/ui_switch.wav", engine::audio::AudioBus::UI, 0.55f);
                    ctx.profile.preferredWeather = w.index;
                    if (ctx.renderer) {
                        ctx.renderer->SetWeatherPreset(static_cast<engine::renderer::WeatherPreset>(w.index));
                    }
                }
                ImGui::PopStyleColor(2);
                ImGui::EndChild();
                ImGui::PopStyleColor();
            }
            ImGui::EndTable();
        }
    } else {
        ImGui::TextColored(kAmber, "AI COMBATANT DIFFICULTY");
        static constexpr const char* kDiffs[4] = {"EASY", "NORMAL", "HARD", "EXPERT"};
        const float dW = (leftW - 28.0f) * 0.25f;
        for (int d = 0; d < 4; ++d) {
            const bool sel = (static_cast<int>(ctx.matchSettings.botDifficulty) == d);
            if (DrawTabButton(kDiffs[d], sel, dW, 34.0f)) {
                ctx.matchSettings.botDifficulty = static_cast<gameplay::ai::BotDifficulty>(d);
                ctx.profile.preferredDifficulty = static_cast<uint8_t>(d);
            }
            if (d < 3) ImGui::SameLine(0.0f, 6.0f);
        }

        ImGui::Spacing();
        ImGui::Spacing();
        ImGui::TextColored(kAmber, "BOT SQUAD SIZE");
        const float nW = (leftW - 44.0f) / 9.0f;
        for (int n = 1; n <= 9; ++n) {
            char nb[8];
            std::snprintf(nb, sizeof(nb), "%d", n);
            const bool sel = (ctx.matchSettings.botCount == static_cast<uint32_t>(n));
            if (DrawTabButton(nb, sel, nW, 34.0f)) {
                ctx.matchSettings.botCount = static_cast<uint32_t>(n);
                ctx.profile.preferredBotCount = ctx.matchSettings.botCount;
            }
            if (n < 9) ImGui::SameLine(0.0f, 4.0f);
        }

        ImGui::Spacing();
        ImGui::Spacing();
        ImGui::TextColored(kMint, "EQUIPPED OPERATOR");
        const auto* op = ctx.operatorDb.Find(ctx.profile.equippedOperatorId);
        if (op) {
            ImGui::Text("%s (%s)  |  %.0f HP  |  %.0f AP  |  %.0f%% SPD",
                op->name.c_str(), op->role.c_str(), op->maxHealth, op->maxArmor, op->speedMult * 100.0f);
        }
        if (ImGui::Button("CHANGE OPERATOR / WEAPON IN ARMORY", ImVec2(-1.0f, ScaledBtnH(32.0f)))) {
            ctx.storeTab = StoreTab::Operators;
            ctx.uiScreen = UiScreen::BuyMenu;
        }
    }
    ImGui::EndChild();

    if (!stacked) ImGui::SameLine(0.0f, 12.0f);
    else ImGui::Spacing();

    // Right / Stacked Column: Live 3D Arena Diorama (fits cleanly without scrollbar on desktop)
    ImGui::BeginChild("##SetupPreviewCol", ImVec2(stacked ? availW : 0.0f, stacked ? 0.0f : bodyH),
        stacked ? ImGuiChildFlags_AutoResizeY : 0,
        stacked ? 0 : (ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse));
    const float rW = ImGui::GetContentRegionAvail().x;
    const float lineH = ImGui::GetTextLineHeightWithSpacing();
    const float reservedBelowMap = lineH * 5.2f + (ctx.mapEditor.onOpenEditor ? ScaledBtnH(34.0f) : 0.0f) + 26.0f;
    const float mapH = stacked
        ? std::clamp(rW * 0.56f, 180.0f, 340.0f)
        : std::clamp(std::min(bodyH - reservedBelowMap, rW * 0.65f), 170.0f, 540.0f);
    ImGui::TextColored(kMint, "LIVE 3D ARENA DIORAMA  //  %s", ctx.mapConfig.displayName.c_str());
    const float rstW = ScaledUiPx(86.0f);
    if (rW > 300.0f) {
        ImGui::SameLine(std::max(180.0f, rW - rstW));
        if (ImGui::Button("RESET 3D##MapRst", ImVec2(rstW, ScaledBtnH(22.0f)))) {
            ctx.mapPreview = ArmoryPreviewState{};
        }
    }
    DrawMapShowcaseViewport(ctx, rW, mapH);
    ImGui::Spacing();
    if (const auto* arena = ctx.arenaCatalog.FindByPath(ctx.matchSettings.mapConfigPath)) {
        ImGui::TextColored(kAmber, "%s", arena->environmentTag.c_str());
        ImGui::TextWrapped("%s", arena->description.c_str());
    }
    if (ctx.mapEditor.onOpenEditor) {
        ImGui::Spacing();
        if (ImGui::Button("OPEN 3D ARENA EDITOR", ImVec2(-1.0f, ScaledBtnH(30.0f)))) {
            ctx.audio.Play2D("audio/cc0/ui_click.wav", engine::audio::AudioBus::UI, 0.65f);
            ctx.mapEditor.onOpenEditor();
        }
    }
    ImGui::EndChild();

    ImGui::EndChild();

    // Footer Live Summary & Deploy CTA
    ImGui::Separator();
    const auto* activeMode = ctx.modeDb.Find(ctx.matchSettings.modeId);
    const auto* activeMut = ctx.mutatorDb.Find(ctx.matchSettings.mutatorPlaylistId);
    const auto& activeWeather = engine::scene::ArenaCatalog::FindWeather(ctx.profile.preferredWeather);
    static constexpr const char* kDiffNames[4] = {"Easy", "Normal", "Hard", "Expert"};
    ImGui::TextColored(kAmber, "%s", ctx.mapConfig.displayName.c_str());
    ImGui::SameLine();
    ImGui::Text(" / %s%s%s / %s / %s · %u Bots",
        activeMode ? activeMode->displayName.c_str() : ctx.matchSettings.modeId.c_str(),
        (activeMut && activeMut->flags != 0u) ? " [" : "",
        (activeMut && activeMut->flags != 0u) ? activeMut->name.c_str() : "",
        activeWeather.name,
        kDiffNames[static_cast<size_t>(ctx.matchSettings.botDifficulty) % 4u],
        ctx.matchSettings.botCount);

    const float footerBtnW = ScaledUiPx(290.0f);
    if (modalSize.x >= 680.0f) {
        ImGui::SameLine(std::max(220.0f, modalSize.x - footerBtnW));
    }
    const float backW = modalSize.x < 680.0f ? (modalSize.x - 42.0f) * 0.36f : ScaledUiPx(100.0f);
    const float deployW = modalSize.x < 680.0f ? (modalSize.x - 42.0f) * 0.64f : ScaledUiPx(165.0f);
    if (ImGui::Button("BACK", ImVec2(backW, ScaledBtnH(34.0f)))) {
        gameplay::progression::LocalProfileStore::Save(ctx.profile);
        ctx.uiScreen = ctx.returnScreen;
    }
    ImGui::SameLine();
    ImGui::PushStyleColor(ImGuiCol_Button, kAmber);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, kAmberHot);
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.05f, 0.06f, 0.08f, 1.0f));
    if (ImGui::Button("DEPLOY MATCH", ImVec2(deployW, ScaledBtnH(34.0f)))) {
        ctx.audio.Play2D("audio/cc0/ui_confirm.wav", engine::audio::AudioBus::UI, 0.78f);
        gameplay::progression::LocalProfileStore::Save(ctx.profile);
        ctx.onStartNewMatch();
    }
    ImGui::PopStyleColor(3);

    ImGui::End();
}

} // namespace game::ui::menus
