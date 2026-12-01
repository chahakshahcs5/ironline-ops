#include "ui/menus/MenuRoutes.hpp"
#include "ui/widgets/UiTheme.hpp"
#include "engine/core/Localization.hpp"

#include <algorithm>
#include <imgui.h>

namespace game::ui::menus {

using namespace game::ui::widgets;

void RenderPauseModal(const SessionUiContext& ctx) {
    const ResponsiveLayout rl = ComputeResponsiveLayout(ctx.mobileInput.TouchControlsEnabled());
    const ImVec2 maxSz = ComputeScreenModalSize(0.82f, 0.86f, 340.0f, 260.0f, rl.margin);
    const float pauseMinW = std::min(maxSz.x, std::max(ScaledUiPx(520.0f), maxSz.x * 0.78f));
    ImGui::SetNextWindowPos(ImVec2(rl.vpSize.x * 0.5f, rl.vpSize.y * 0.5f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSizeConstraints(ImVec2(pauseMinW, 0.0f), maxSz);

    if (!ImGui::Begin("##PauseModal", nullptr,
            ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove)) {
        ImGui::End();
        return;
    }

    HandleTouchDragScroll(rl.isTouchMode);

    const float btnH = ScaledBtnH(rl.isCompactMobile ? 34.0f : 36.0f);

    if (ImFont* sf = SubFont()) ImGui::PushFont(sf);
    ImGui::TextColored(kZincText, "%s", engine::core::Localization::Tr("pause.title", "MATCH PAUSED"));
    if (SubFont()) ImGui::PopFont();
    ImGui::TextDisabled(rl.isTouchMode
        ? "Tap RESUME to return  |  Wallet: $%u CR"
        : "Press ESC to resume  |  Wallet: $%u CR",
        ctx.profile.careerCredits);
    ImGui::Separator();
    ImGui::Spacing();

    ImGui::PushStyleColor(ImGuiCol_Button, kAmber);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, kAmberHot);
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.05f, 0.06f, 0.08f, 1.0f));
    if (ImGui::Button(engine::core::Localization::Tr("pause.resume", "RESUME MATCH"), ImVec2(-1.0f, btnH + 4.0f))) {
        ctx.onResumeMatch();
    }
    ImGui::PopStyleColor(3);

    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.11f, 0.14f, 0.18f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_Text, kAmber);
    if (ImGui::Button(engine::core::Localization::Tr("pause.armory", "TACTICAL ARMORY"), ImVec2(-1.0f, btnH))) {
        ctx.audio.Play2D("audio/cc0/ui_click.wav", engine::audio::AudioBus::UI, 0.65f);
        ctx.returnScreen = UiScreen::PauseMenu;
        ctx.storeFeedback.clear();
        ctx.uiScreen = UiScreen::BuyMenu;
    }
    ImGui::PopStyleColor(2);

    const bool isTps = (ctx.cameraRig.Perspective() == gameplay::player::CameraPerspective::ThirdPerson);
    const char* camLabel = isTps ? "CAMERA: THIRD-PERSON (TPS)" : "CAMERA: FIRST-PERSON (FPS)";
    if (ImGui::Button(camLabel, ImVec2(-1.0f, btnH))) {
        ctx.audio.Play2D("audio/cc0/ui_switch.wav", engine::audio::AudioBus::UI, 0.55f);
        ctx.cameraRig.SetPerspective(
            isTps ? gameplay::player::CameraPerspective::FirstPerson
                  : gameplay::player::CameraPerspective::ThirdPerson);
        ctx.profile.preferThirdPerson = !isTps;
    }

    if (ImGui::Button(engine::core::Localization::Tr("pause.mission_cfg", "MISSION CONFIGURATION"), ImVec2(-1.0f, btnH))) {
        ctx.audio.Play2D("audio/cc0/ui_click.wav", engine::audio::AudioBus::UI, 0.65f);
        ctx.returnScreen = UiScreen::PauseMenu;
        ctx.uiScreen = UiScreen::OfflineSetup;
    }

    if (ImGui::Button(engine::core::Localization::Tr("pause.career", "CAREER & ACHIEVEMENTS"), ImVec2(-1.0f, btnH))) {
        ctx.audio.Play2D("audio/cc0/ui_click.wav", engine::audio::AudioBus::UI, 0.65f);
        ctx.returnScreen = UiScreen::PauseMenu;
        ctx.uiScreen = UiScreen::CareerModal;
    }

    if (ImGui::Button(engine::core::Localization::Tr("pause.settings", "SETTINGS & GYRO"), ImVec2(-1.0f, btnH))) {
        ctx.audio.Play2D("audio/cc0/ui_click.wav", engine::audio::AudioBus::UI, 0.65f);
        ctx.returnScreen = UiScreen::PauseMenu;
        ctx.uiScreen = UiScreen::SettingsModal;
    }

    if (!ctx.isOnline && ctx.mapEditor.onOpenEditor &&
        ImGui::Button("3D ARENA / MAP EDITOR", ImVec2(-1.0f, btnH))) {
        ctx.audio.Play2D("audio/cc0/ui_click.wav", engine::audio::AudioBus::UI, 0.65f);
        ctx.mapEditor.onOpenEditor();
    }

    if (ImGui::Button(engine::core::Localization::Tr("pause.restart", "RESTART MATCH"), ImVec2(-1.0f, btnH))) {
        ctx.onRestartMatch();
    }

    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.18f, 0.08f, 0.10f, 1.0f));
    if (ImGui::Button(engine::core::Localization::Tr("pause.main_menu", "MAIN MENU"), ImVec2(-1.0f, btnH))) {
        ctx.onEnterTitleScreen();
    }
    ImGui::PopStyleColor();

    ImGui::End();
}

} // namespace game::ui::menus
