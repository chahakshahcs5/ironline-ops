#include "ui/menus/MenuRoutes.hpp"
#include "ui/widgets/UiTheme.hpp"

#include <algorithm>
#include <cstdio>
#include <imgui.h>

namespace game::ui::menus {

using namespace game::ui::widgets;

namespace {
void FormatClock(float sec, char* buf, size_t bufSize) {
    const int total = std::max(0, static_cast<int>(sec));
    const int mins = total / 60;
    const int rem = total % 60;
    std::snprintf(buf, bufSize, "%02d:%02d", mins, rem);
}
} // namespace

void RenderTheaterOverlay(const SessionUiContext& ctx) {
    const ResponsiveLayout rl = ComputeResponsiveLayout(ctx.mobileInput.TouchControlsEnabled());
    const float topBarW = ComputeScreenModalSize(0.88f, 0.25f, 320.0f, 80.0f, rl.margin).x;
    ImGui::SetNextWindowPos(ImVec2(rl.vpSize.x * 0.5f, rl.margin), ImGuiCond_Always, ImVec2(0.5f, 0.0f));
    ImGui::SetNextWindowSize(ImVec2(topBarW, 0.0f), ImGuiCond_Always);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.05f, 0.06f, 0.08f, 0.86f));
    if (ImGui::Begin("##TheaterTopBar", nullptr,
            ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_AlwaysAutoResize)) {
        DrawBadgePill("THEATER REPLAY", kAmber, ImVec4(0.05f, 0.06f, 0.08f, 1.0f));
        ImGui::SameLine();
        ImGui::TextColored(kZincText, "%s  //  %s",
            ctx.theater.mapName.empty() ? ctx.mapConfig.displayName.c_str() : ctx.theater.mapName.c_str(),
            ctx.theater.modeId.empty() ? "-" : ctx.theater.modeId.c_str());

        ImGui::SameLine();
        ImGui::Spacing();
        ImGui::SameLine();
        if (ctx.theater.actorCount > 0) {
            if (ImGui::Button("<##PrevOp", ImVec2(ScaledUiPx(28.0f), ScaledBtnH(26.0f)))) {
                const size_t next = (ctx.theater.focusActorIndex == 0)
                    ? (ctx.theater.actorCount - 1)
                    : (ctx.theater.focusActorIndex - 1);
                if (ctx.theater.onSelectActorIndex) ctx.theater.onSelectActorIndex(next);
            }
            ImGui::SameLine();
            ImGui::TextColored(kMint, "%s",
                ctx.theater.focusActorName.empty() ? "Operator" : ctx.theater.focusActorName.c_str());
            ImGui::SameLine();
            if (ImGui::Button(">##NextOp", ImVec2(ScaledUiPx(28.0f), ScaledBtnH(26.0f)))) {
                const size_t next = (ctx.theater.focusActorIndex + 1) % ctx.theater.actorCount;
                if (ctx.theater.onSelectActorIndex) ctx.theater.onSelectActorIndex(next);
            }
            ImGui::SameLine();
        }

        const char* camNames[3] = {"3P CHASE", "1P POV", "FREE CAM"};
        for (int c = 0; c < 3; ++c) {
            if (DrawTabButton(camNames[c], ctx.theater.cameraMode == c, ScaledUiPx(92.0f), 26.0f)) {
                if (ctx.theater.onSetCameraMode) ctx.theater.onSetCameraMode(c);
            }
            ImGui::SameLine();
        }

        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.32f, 0.10f, 0.12f, 0.96f));
        if (ImGui::Button("EXIT THEATER", ImVec2(ScaledUiPx(124.0f), ScaledBtnH(26.0f)))) {
            if (ctx.theater.onExitTheater) ctx.theater.onExitTheater();
        }
        ImGui::PopStyleColor();
        ImGui::TextDisabled("Camera Controls: Hold Right Mouse to orbit/look, WASD + Space/Ctrl to fly in Free Cam.");
    }
    ImGui::End();
    ImGui::PopStyleColor();

    // Bottom cinema transport bar
    const float botBarW = ComputeScreenModalSize(0.88f, 0.25f, 320.0f, 80.0f, rl.margin).x;
    ImGui::SetNextWindowPos(ImVec2(rl.vpSize.x * 0.5f, rl.vpSize.y - rl.margin), ImGuiCond_Always, ImVec2(0.5f, 1.0f));
    ImGui::SetNextWindowSize(ImVec2(botBarW, 0.0f), ImGuiCond_Always);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.05f, 0.06f, 0.08f, 0.90f));
    if (ImGui::Begin("##TheaterTransportBar", nullptr,
            ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_AlwaysAutoResize)) {
        const bool isPlaying = ctx.theater.playing;
        ImGui::PushStyleColor(ImGuiCol_Button, isPlaying ? ImVec4(0.18f, 0.24f, 0.30f, 1.0f) : kAmber);
        ImGui::PushStyleColor(ImGuiCol_Text, isPlaying ? kZincText : ImVec4(0.05f, 0.06f, 0.08f, 1.0f));
        if (ImGui::Button(isPlaying ? "PAUSE" : "PLAY", ImVec2(ScaledUiPx(86.0f), ScaledBtnH(30.0f)))) {
            if (ctx.theater.onSetPlaying) ctx.theater.onSetPlaying(!isPlaying);
        }
        ImGui::PopStyleColor(2);
        ImGui::SameLine();

        const float speeds[4] = {0.25f, 0.5f, 1.0f, 2.0f};
        const char* speedLbls[4] = {"0.25x", "0.5x", "1x", "2x"};
        for (int s = 0; s < 4; ++s) {
            const bool active = std::abs(ctx.theater.speed - speeds[s]) < 0.05f;
            if (DrawTabButton(speedLbls[s], active, ScaledUiPx(58.0f), 28.0f)) {
                if (ctx.theater.onSetSpeed) ctx.theater.onSetSpeed(speeds[s]);
            }
            ImGui::SameLine();
        }

        char curBuf[16];
        char durBuf[16];
        FormatClock(ctx.theater.timeSec, curBuf, sizeof(curBuf));
        FormatClock(ctx.theater.durationSec, durBuf, sizeof(durBuf));
        ImGui::TextColored(kAmber, "%s / %s", curBuf, durBuf);
        ImGui::SameLine();

        const float maxTime = std::max(0.1f, ctx.theater.durationSec);
        float scrubVal = std::clamp(ctx.theater.timeSec, 0.0f, maxTime);
        ImGui::SetNextItemWidth(std::max(140.0f, ImGui::GetContentRegionAvail().x));
        if (ImGui::SliderFloat("##TheaterScrub", &scrubVal, 0.0f, maxTime, "")) {
            if (ctx.theater.onSeekTimeSec) ctx.theater.onSeekTimeSec(scrubVal);
        }

        if (ctx.theater.events && !ctx.theater.events->empty()) {
            ImGui::Spacing();
            ImGui::TextDisabled("JUMP TO EVENT:");
            ImGui::SameLine();
            int shown = 0;
            for (size_t i = 0; i < ctx.theater.events->size() && shown < 8; ++i) {
                const auto& ev = (*ctx.theater.events)[i];
                char tBuf[16];
                FormatClock(ev.timeSec, tBuf, sizeof(tBuf));
                char btnLbl[96];
                std::snprintf(btnLbl, sizeof(btnLbl), "%s %s##EvJump%zu", tBuf, ev.kind.c_str(), i);
                const ImVec4 col = (ev.kind == "headshot") ? kCoral
                    : ((ev.kind == "victory") ? kMint : kAmber);
                ImGui::PushStyleColor(ImGuiCol_Text, col);
                if (ImGui::SmallButton(btnLbl)) {
                    if (ctx.theater.onSeekTimeSec) {
                        ctx.theater.onSeekTimeSec(std::max(0.0f, ev.timeSec - 1.5f));
                    }
                }
                ImGui::PopStyleColor();
                if (ImGui::IsItemHovered() && !ev.label.empty()) {
                    ImGui::SetTooltip("%s", ev.label.c_str());
                }
                ++shown;
                if (i + 1 < ctx.theater.events->size() && shown < 8) {
                    ImGui::SameLine();
                }
            }
        }
    }
    ImGui::End();
    ImGui::PopStyleColor();
}

} // namespace game::ui::menus
