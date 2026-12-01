#include "ui/menus/MenuRoutes.hpp"
#include "ui/widgets/UiTheme.hpp"
#include "engine/core/Localization.hpp"
#include "engine/networking/WebSocketRelay.hpp"

#include <SDL3/SDL_keyboard.h>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <imgui.h>

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif

namespace game::ui::menus {

using namespace game::ui::widgets;

void RenderSettingsModal(
    const SessionUiContext& ctx,
    float frameDt,
    const char* backendName) {
    const ResponsiveLayout rl = ComputeResponsiveLayout(ctx.mobileInput.TouchControlsEnabled());
    const ImVec2 modalSize = ComputeScreenModalSize(0.86f, 0.86f, 320.0f, 240.0f, rl.margin);
    ImGui::SetNextWindowPos(ImVec2(rl.vpSize.x * 0.5f, rl.vpSize.y * 0.5f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(modalSize, ImGuiCond_Always);

    if (!ImGui::Begin("##SettingsModal", nullptr,
            ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize)) {
        ImGui::End();
        return;
    }

    static int s_rebindingAction = -1;
    static bool s_rebindSkipFrame = false;

    if (ImFont* sf = SubFont()) ImGui::PushFont(sf);
    ImGui::TextColored(kZincText, "%s", engine::core::Localization::Tr("settings.title", "SETTINGS"));
    if (SubFont()) ImGui::PopFont();
    const float doneW = std::min(ScaledUiPx(115.0f), modalSize.x * 0.28f);
    ImGui::SameLine(modalSize.x - doneW - 18.0f);
    if (ImGui::Button(engine::core::Localization::Tr("settings.done", "DONE"), ImVec2(doneW, ScaledBtnH(30.0f)))) {
        s_rebindingAction = -1;
        gameplay::progression::LocalProfileStore::Save(ctx.profile);
        ctx.uiScreen = ctx.returnScreen;
    }
    ImGui::Separator();

    const int tabCols = (modalSize.x < 600.0f) ? 2 : 4;
    const float tabW = (modalSize.x - 36.0f - 8.0f * static_cast<float>(tabCols - 1)) / static_cast<float>(tabCols);
    struct SettingsTabDef { SettingsTab tab; const char* lbl; };
    const SettingsTabDef sTabs[4] = {
        {SettingsTab::Controls, engine::core::Localization::Tr("settings.tab.controls", "CONTROLS")},
        {SettingsTab::Video,    engine::core::Localization::Tr("settings.tab.video", "VIDEO & WEATHER")},
        {SettingsTab::Audio,    engine::core::Localization::Tr("settings.tab.audio", "AUDIO MIX")},
        {SettingsTab::Network,  engine::core::Localization::Tr("settings.tab.network", "NETWORK / LAN")},
    };
    for (int i = 0; i < 4; ++i) {
        if (DrawTabButton(sTabs[i].lbl, ctx.settingsTab == sTabs[i].tab, tabW, 30.0f)) {
            ctx.audio.Play2D("audio/cc0/ui_switch.wav", engine::audio::AudioBus::UI, 0.55f);
            ctx.settingsTab = sTabs[i].tab;
        }
        if ((i % tabCols) != (tabCols - 1) && i + 1 < 4) ImGui::SameLine(0.0f, 8.0f);
    }
    ImGui::Separator();
    ImGui::Spacing();

    ImGui::BeginChild("##SettingsBody", ImVec2(0.0f, 0.0f), false);
    HandleTouchDragScroll(rl.isTouchMode);
    if (ctx.settingsTab == SettingsTab::Controls) {
        ctx.actionMapper.Gamepad().RefreshConnection();
        auto ms = ctx.actionMapper.GetSettings();
        bool dirty = false;

        ImGui::TextColored(kMint, "MOBILE TOUCH & GYROSCOPE AIMING");
        {
            static constexpr const char* kTouchModes[3] = {"TOUCH: AUTO", "TOUCH: ON", "TOUCH: OFF"};
            const float modeW = std::max(80.0f, (ImGui::GetContentRegionAvail().x - 16.0f) / 3.0f);
            for (int m = 0; m < 3; ++m) {
                const int8_t val = (m == 0) ? -1 : ((m == 1) ? 1 : 0);
                if (DrawTabButton(kTouchModes[m], ctx.profile.touchControlsOverride == val, modeW, 30.0f)) {
                    ctx.profile.touchControlsOverride = val;
                    ctx.mobileInput.SetTouchOverride(val);
                    gameplay::progression::LocalProfileStore::Save(ctx.profile);
                }
                if (m < 2) ImGui::SameLine(0.0f, 8.0f);
            }
        }
        if (ImGui::Checkbox("Gyroscope Aim", &ctx.profile.gyroEnabled)) {
            ms.gyroEnabled = ctx.profile.gyroEnabled;
            dirty = true;
        }
        ImGui::SameLine();
        if (ImGui::Checkbox("Gyro ADS Only", &ctx.profile.gyroAdsOnly)) {
            ms.gyroAdsOnly = ctx.profile.gyroAdsOnly;
            dirty = true;
        }
        ImGui::SameLine();
        ImGui::TextColored(ctx.mobileInput.HasGyroscope() ? kMint : kZincMuted, "%s",
            ctx.mobileInput.HasGyroscope() ? "[GYRO READY]" : "[NO GYRO SENSOR]");

#ifdef __EMSCRIPTEN__
        if (ImGui::Button("ENABLE WEB MOTION GYRO", ImVec2(std::min(ScaledUiPx(240.0f), ImGui::GetContentRegionAvail().x), ScaledBtnH(28.0f)))) {
            EM_ASM({
                if (typeof window.ironlineRequestGyroPermission === 'function') {
                    window.ironlineRequestGyroPermission();
                }
            });
        }
#endif

        if (ImGui::SliderFloat("Gyro Sensitivity", &ctx.profile.gyroSensitivity, 0.10f, 3.00f, "%.2fx")) {
            ms.gyroSensitivity = ctx.profile.gyroSensitivity;
            dirty = true;
        }
        if (ImGui::SliderFloat("Touch Look Sensitivity", &ctx.profile.touchLookSensitivity, 0.20f, 3.00f, "%.2fx")) {
            ms.touchLookSensitivity = ctx.profile.touchLookSensitivity;
            dirty = true;
        }
        if (ImGui::Checkbox("Tap-to-Toggle ADS (Touch)", &ctx.profile.touchAdsToggle)) {
            ctx.mobileInput.SetAdsToggleMode(ctx.profile.touchAdsToggle);
        }
        ImGui::SliderFloat("Touch HUD Opacity", &ctx.profile.touchHudOpacity, 0.35f, 1.00f, "%.2f");
        ImGui::SliderFloat("Touch Button Scale", &ctx.profile.touchButtonScale, 0.75f, 1.45f, "%.2fx");

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::TextColored(kAmber, "AIM, CAMERA & GAMEPAD");
        if (ImGui::SliderFloat("Mouse Sensitivity", &ms.mouseSensitivity, 0.04f, 0.50f, "%.2f")) {
            ctx.profile.mouseSensitivity = ms.mouseSensitivity;
            dirty = true;
        }
        if (ImGui::SliderFloat("Field of View", &ctx.profile.fovDeg, 60.0f, 110.0f, "%.0f deg")) {
            ctx.cameraRig.SetBaseFovDeg(ctx.profile.fovDeg);
        }
        dirty |= ImGui::Checkbox("Invert Y-Axis", &ms.invertY);
        ImGui::SameLine();
        dirty |= ImGui::Checkbox("Controller Rumble", &ms.gamepadRumble);
        if (dirty) ctx.actionMapper.SetSettings(ms);

        bool thirdPerson = (ctx.cameraRig.Perspective() == gameplay::player::CameraPerspective::ThirdPerson);
        if (ImGui::Checkbox("Third-Person View [V]", &thirdPerson)) {
            ctx.cameraRig.SetPerspective(
                thirdPerson ? gameplay::player::CameraPerspective::ThirdPerson
                            : gameplay::player::CameraPerspective::FirstPerson);
            ctx.profile.preferThirdPerson = thirdPerson;
        }

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::TextColored(kAmber, "RETICLE SHAPE & COLOR");
        static constexpr const char* kChNames[5] = {"CROSS", "DOT", "T-BAR", "RING", "SPRITE"};
        const float chW = std::min(100.0f, (ImGui::GetContentRegionAvail().x - 32.0f) / 5.0f);
        for (int s = 0; s < 5; ++s) {
            const bool sel = ((ctx.profile.crosshairStyle % 5u) == static_cast<uint8_t>(s));
            if (DrawTabButton(kChNames[s], sel, chW, 32.0f)) {
                ctx.profile.crosshairStyle = static_cast<uint8_t>(s);
            }
            if (s < 4) ImGui::SameLine(0.0f, 6.0f);
        }
        ImGui::Spacing();
        static constexpr ImVec4 kSwatches[5] = {
            {0.24f, 0.90f, 0.71f, 1.0f}, {0.96f, 0.96f, 0.98f, 1.0f}, {0.98f, 0.27f, 0.33f, 1.0f},
            {0.90f, 0.72f, 0.26f, 1.0f}, {0.35f, 0.78f, 0.98f, 1.0f}
        };
        static constexpr const char* kSwLabels[5] = {"MINT", "WHITE", "CORAL", "GOLD", "ICE"};
        const float swW = std::min(ScaledUiPx(92.0f), (ImGui::GetContentRegionAvail().x - 28.0f) / 5.0f);
        for (int c = 0; c < 5; ++c) {
            const bool sel = ((ctx.profile.crosshairColorIndex % 5u) == static_cast<uint8_t>(c));
            ImGui::PushStyleColor(ImGuiCol_Button, kSwatches[c]);
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.04f, 0.05f, 0.07f, 1.0f));
            if (ImGui::Button(kSwLabels[c], ImVec2(swW, ScaledBtnH(28.0f)))) {
                ctx.profile.crosshairColorIndex = static_cast<uint8_t>(c);
            }
            if (sel) {
                ImGui::GetWindowDrawList()->AddRect(
                    ImGui::GetItemRectMin(), ImGui::GetItemRectMax(), IM_COL32(255, 255, 255, 255), 0.0f, 0, 2.0f);
            }
            ImGui::PopStyleColor(2);
            if (c < 4) ImGui::SameLine(0.0f, 6.0f);
        }
        ImGui::SliderFloat("Reticle Gap", &ctx.profile.crosshairGap, 2.0f, 16.0f, "%.1f px");
        ImGui::Checkbox("Dynamic Movement Expansion", &ctx.profile.crosshairDynamic);
        ImGui::SliderFloat("Camera Shake Intensity", &ctx.profile.cameraShakeScale, 0.0f, 1.5f, "%.2fx");

        ImGui::Spacing();
        ImGui::TextColored(kAmber, "SCOPE OPTIC RETICLE");
        static constexpr const char* kScopeStyles[5] = {"MIL-DOT", "HOLO RING", "ACOG STADIA", "THERMAL BOX", "XBOW BDC"};
        const float rsW = std::min(ScaledUiPx(124.0f), (ImGui::GetContentRegionAvail().x - 24.0f) / 5.0f);
        for (int rs = 0; rs < 5; ++rs) {
            const bool sel = ((ctx.profile.scopeReticleStyle % 5u) == static_cast<uint8_t>(rs));
            if (DrawTabButton(kScopeStyles[rs], sel, rsW, 30.0f)) {
                ctx.profile.scopeReticleStyle = static_cast<uint8_t>(rs);
            }
            if (rs < 4) ImGui::SameLine(0.0f, 5.0f);
        }

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::TextColored(kMint, "%s",
            engine::core::Localization::Tr("settings.keybinds", "CUSTOM KEY BINDINGS"));
        const float resetW = std::min(ScaledUiPx(198.0f), modalSize.x * 0.44f);
        if (modalSize.x >= 560.0f) ImGui::SameLine(modalSize.x - resetW - 28.0f);
        if (ImGui::Button(
                engine::core::Localization::Tr("settings.reset_keys", "RESET DEFAULT KEYS"),
                ImVec2(resetW, ScaledBtnH(26.0f)))) {
            ctx.actionMapper.ResetDefaultBindings();
            ctx.profile.keyBindings.clear();
            s_rebindingAction = -1;
            ctx.audio.Play2D("audio/cc0/ui_switch.wav", engine::audio::AudioBus::UI, 0.55f);
        }

        if (s_rebindingAction >= 0) {
            if (s_rebindSkipFrame) {
                s_rebindSkipFrame = false;
            } else {
                int numKeys = 0;
                const bool* keys = SDL_GetKeyboardState(&numKeys);
                if ((keys && keys[SDL_SCANCODE_ESCAPE]) || ImGui::IsMouseClicked(ImGuiMouseButton_Right)) {
                    s_rebindingAction = -1;
                } else if (keys) {
                    const int limit = std::min(numKeys, static_cast<int>(SDL_SCANCODE_COUNT));
                    for (int sc = 4; sc < limit; ++sc) {
                        if (!keys[sc]) continue;
                        if (sc == SDL_SCANCODE_ESCAPE || sc == SDL_SCANCODE_CAPSLOCK ||
                            sc == SDL_SCANCODE_NUMLOCKCLEAR || sc == SDL_SCANCODE_SCROLLLOCK ||
                            sc == SDL_SCANCODE_PRINTSCREEN) {
                            continue;
                        }
                        const auto act = static_cast<engine::input::BindableAction>(s_rebindingAction);
                        ctx.actionMapper.SetKeyBinding(act, sc);
                        ctx.profile.keyBindings[engine::input::InputActionMapper::ActionConfigKey(act)] = sc;
                        s_rebindingAction = -1;
                        ctx.audio.Play2D("audio/cc0/ui_switch.wav", engine::audio::AudioBus::UI, 0.55f);
                        break;
                    }
                }
            }
        }

        const int actionCount = static_cast<int>(engine::input::BindableAction::Count);
        const int keyPairCols = (modalSize.x < ScaledUiPx(640.0f)) ? 1 : 2;
        const float keyColW = ScaledUiPx(keyPairCols == 1 ? 135.0f : 145.0f);
        const float keyBtnW = ScaledUiPx(keyPairCols == 1 ? 125.0f : 135.0f);
        if (ImGui::BeginTable("##KeybindTable", keyPairCols * 2, ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_RowBg)) {
            if (keyPairCols == 1) {
                ImGui::TableSetupColumn("ActionA", ImGuiTableColumnFlags_WidthStretch);
                ImGui::TableSetupColumn("KeyA", ImGuiTableColumnFlags_WidthFixed, keyColW);
            } else {
                ImGui::TableSetupColumn("ActionA", ImGuiTableColumnFlags_WidthStretch);
                ImGui::TableSetupColumn("KeyA", ImGuiTableColumnFlags_WidthFixed, keyColW);
                ImGui::TableSetupColumn("ActionB", ImGuiTableColumnFlags_WidthStretch);
                ImGui::TableSetupColumn("KeyB", ImGuiTableColumnFlags_WidthFixed, keyColW);
            }
            for (int i = 0; i < actionCount; i += keyPairCols) {
                ImGui::TableNextRow();
                for (int col = 0; col < keyPairCols; ++col) {
                    const int idx = i + col;
                    ImGui::TableSetColumnIndex(col * 2);
                    if (idx >= actionCount) {
                        ImGui::TextDisabled("");
                        ImGui::TableSetColumnIndex(col * 2 + 1);
                        continue;
                    }
                    const auto act = static_cast<engine::input::BindableAction>(idx);
                    ImGui::TextUnformatted(engine::input::InputActionMapper::ActionDisplayName(act));
                    ImGui::TableSetColumnIndex(col * 2 + 1);
                    const bool listening = (s_rebindingAction == idx);
                    const int32_t curSc = ctx.actionMapper.BoundScancode(act);
                    const char* keyText = listening
                        ? "PRESS KEY"
                        : engine::input::InputActionMapper::ScancodeDisplayName(curSc);
                    char btnId[64];
                    std::snprintf(btnId, sizeof(btnId), "%s##bind_%d", keyText, idx);
                    if (listening) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.85f, 0.35f, 0.20f, 0.90f));
                    if (ImGui::Button(btnId, ImVec2(keyBtnW, ScaledBtnH(24.0f)))) {
                        s_rebindingAction = idx;
                        s_rebindSkipFrame = true;
                    }
                    if (listening) ImGui::PopStyleColor();
                }
            }
            ImGui::EndTable();
        }

    } else if (ctx.settingsTab == SettingsTab::Video) {
        ImGui::TextColored(kAmber, "GRAPHICS QUALITY PRESET");
        int gfxIdx = static_cast<int>(ctx.profile.graphicsPreset);
        static constexpr const char* kLabels[4] = {"LOW", "MEDIUM", "HIGH", "ULTRA"};
        const int gCols = (modalSize.x < 560.0f) ? 2 : 4;
        const float gW = (ImGui::GetContentRegionAvail().x - 8.0f * static_cast<float>(gCols - 1)) / static_cast<float>(gCols);
        for (int i = 0; i < 4; ++i) {
            if (DrawTabButton(kLabels[i], gfxIdx == i, std::min(150.0f, gW), 34.0f)) {
                gfxIdx = i;
                ctx.profile.graphicsPreset = static_cast<uint8_t>(i);
                if (ctx.renderer) {
                    ctx.renderer->ApplyQualitySettings(
                        ctx.graphicsCatalog.GetPreset(static_cast<engine::renderer::GraphicsQualityPreset>(i)));
                }
            }
            if ((i % gCols) != (gCols - 1) && i < 3) ImGui::SameLine(0.0f, 8.0f);
        }

        ImGui::Spacing();
        bool isFs = ctx.profile.fullscreen;
        if (ImGui::Checkbox("Borderless Fullscreen", &isFs)) {
            ctx.profile.fullscreen = isFs;
            if (ctx.window) {
                if (isFs) {
                    SDL_SetWindowBordered(ctx.window, false);
                    SDL_SetWindowFullscreenMode(ctx.window, nullptr);
                    SDL_SetWindowFullscreen(ctx.window, true);
                } else {
                    SDL_SetWindowFullscreen(ctx.window, false);
                    SDL_SetWindowBordered(ctx.window, true);
                    SDL_SetWindowSize(ctx.window, 1280, 720);
                    SDL_SetWindowPosition(ctx.window, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);
                }
            }
        }
        if (modalSize.x >= 520.0f) ImGui::SameLine(0.0f, 16.0f);
        if (ImGui::Checkbox("SSAO Contact Shadows", &ctx.profile.ssaoEnabled)) {
            if (ctx.renderer) {
                ctx.renderer->SetSsaoEnabled(ctx.profile.ssaoEnabled);
            }
        }
        if (modalSize.x >= 720.0f) ImGui::SameLine(0.0f, 16.0f);
        if (ImGui::Checkbox("VSync", &ctx.profile.vsync)) {
            if (ctx.renderer) {
                ctx.renderer->SetVsync(ctx.profile.vsync);
            }
        }

        ImGui::Spacing();
        ImGui::TextColored(kMint, "ATMOSPHERIC WEATHER PRESET");
        const auto& weathers = engine::scene::ArenaCatalog::WeatherOptions();
        const int wCols = (modalSize.x < 640.0f) ? 2 : static_cast<int>(weathers.size());
        const float wBtnW = (ImGui::GetContentRegionAvail().x - 8.0f * static_cast<float>(wCols - 1)) / static_cast<float>(wCols);
        for (size_t w = 0; w < weathers.size(); ++w) {
            const bool sel = (ctx.profile.preferredWeather == weathers[w].index);
            if (DrawTabButton(weathers[w].name, sel, std::min(165.0f, wBtnW), 32.0f)) {
                ctx.profile.preferredWeather = weathers[w].index;
                if (ctx.renderer) {
                    ctx.renderer->SetWeatherPreset(static_cast<engine::renderer::WeatherPreset>(weathers[w].index));
                }
            }
            if ((static_cast<int>(w) % wCols) != (wCols - 1) && w + 1 < weathers.size()) ImGui::SameLine(0.0f, 8.0f);
        }

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::TextColored(kAmber, "%s",
            engine::core::Localization::Tr("settings.colorblind", "COLORBLIND ACCESSIBILITY PALETTE"));
        const int cbCols = (modalSize.x < 600.0f) ? 2 : 4;
        const float cbW = (ImGui::GetContentRegionAvail().x - 8.0f * static_cast<float>(cbCols - 1)) / static_cast<float>(cbCols);
        for (uint8_t cb = 0; cb < 4; ++cb) {
            const auto& cbPal = ResolveAccessibilityPalette(cb);
            if (DrawTabButton(cbPal.name, ctx.profile.colorblindMode == cb, std::min(155.0f, cbW), 32.0f)) {
                ctx.profile.colorblindMode = cb;
                ctx.audio.Play2D("audio/cc0/ui_switch.wav", engine::audio::AudioBus::UI, 0.55f);
            }
            if ((cb % cbCols) != (cbCols - 1) && cb < 3) ImGui::SameLine(0.0f, 8.0f);
        }
        const auto& activePal = ResolveAccessibilityPalette(ctx.profile.colorblindMode);
        ImGui::Spacing();
        DrawBadgePill("FRIENDLY", ImVec4(activePal.friendly.x * 0.25f, activePal.friendly.y * 0.25f, activePal.friendly.z * 0.25f, 1.0f), activePal.friendly);
        ImGui::SameLine();
        DrawBadgePill("HOSTILE", ImVec4(activePal.hostile.x * 0.25f, activePal.hostile.y * 0.25f, activePal.hostile.z * 0.25f, 1.0f), activePal.hostile);
        ImGui::SameLine();
        DrawBadgePill("OBJECTIVE", ImVec4(activePal.objective.x * 0.25f, activePal.objective.y * 0.25f, activePal.objective.z * 0.25f, 1.0f), activePal.objective);

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::TextColored(kMint, "%s",
            engine::core::Localization::Tr("settings.language", "UI LANGUAGE"));
        const auto& langs = engine::core::Localization::SupportedLanguages();
        const int langCols = (modalSize.x < 560.0f) ? 2 : static_cast<int>(langs.size());
        const float langW = (ImGui::GetContentRegionAvail().x - 8.0f * static_cast<float>(langCols - 1)) / static_cast<float>(langCols);
        for (size_t li = 0; li < langs.size(); ++li) {
            const bool activeLang = (ctx.profile.languageCode == langs[li].code);
            if (DrawTabButton(langs[li].name.c_str(), activeLang, std::min(130.0f, langW), 32.0f)) {
                ctx.profile.languageCode = langs[li].code;
                engine::core::Localization::SetLanguage(langs[li].code);
                ctx.audio.Play2D("audio/cc0/ui_switch.wav", engine::audio::AudioBus::UI, 0.55f);
            }
            if ((static_cast<int>(li) % langCols) != (langCols - 1) && li + 1 < langs.size()) ImGui::SameLine(0.0f, 8.0f);
        }

        const auto activeGfx = ctx.graphicsCatalog.GetPreset(
            static_cast<engine::renderer::GraphicsQualityPreset>(std::clamp(gfxIdx, 0, 3)));
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Text("Shadows: %s (%upx)   |   SSAO: %s   |   MSAA: %ux   |   Frame Time: %.2f ms (%s)",
            activeGfx.shadowsEnabled ? "ON" : "OFF", activeGfx.shadowResolution,
            (activeGfx.aoEnabled && ctx.profile.ssaoEnabled) ? "ON" : "OFF",
            activeGfx.msaaSamples, frameDt * 1000.0f, backendName);

    } else if (ctx.settingsTab == SettingsTab::Audio) {
        ImGui::TextColored(kAmber, "AUDIO MIXER");
        auto vols = ctx.audio.Volumes();
        bool vc = false;
        vc |= ImGui::SliderFloat("Master Volume", &vols.master, 0.0f, 1.0f, "%.2f");
        vc |= ImGui::SliderFloat("Effects & Weapons", &vols.effects, 0.0f, 1.0f, "%.2f");
        vc |= ImGui::SliderFloat("Music & Ambience", &vols.music, 0.0f, 1.0f, "%.2f");
        vc |= ImGui::SliderFloat("Voice Chat (VOIP)", &vols.voice, 0.0f, 1.0f, "%.2f");
        vc |= ImGui::SliderFloat("UI Feedback", &vols.ui, 0.0f, 1.0f, "%.2f");
        if (vc) {
            ctx.audio.SetVolumes(vols);
            ctx.profile.masterVolume = vols.master;
            ctx.profile.effectsVolume = vols.effects;
            ctx.profile.musicVolume = vols.music;
            ctx.profile.voiceVolume = vols.voice;
            ctx.profile.uiVolume = vols.ui;
        }

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::TextColored(kMint, "VOICE & TEXT COMMUNICATIONS");
        static constexpr const char* kVoiceModes[3] = {"MUTED", "PUSH-TO-TALK", "OPEN MIC"};
        const float vmW = std::min(ScaledUiPx(156.0f), (ImGui::GetContentRegionAvail().x - 16.0f) / 3.0f);
        for (int vm = 0; vm < 3; ++vm) {
            const bool sel = (ctx.profile.voiceChatMode == static_cast<uint8_t>(vm));
            if (DrawTabButton(kVoiceModes[vm], sel, vmW, 30.0f)) {
                ctx.profile.voiceChatMode = static_cast<uint8_t>(vm);
                if (vm == 0) {
                    ctx.audio.ShutdownVoiceCapture();
                } else if (!ctx.audio.IsVoiceCaptureActive()) {
                    ctx.audio.InitVoiceCapture();
                }
                ctx.remoteMatch.SetVoiceReceiveSettings(vm == 0, ctx.profile.voiceProximityEnabled);
            }
            if (vm < 2) ImGui::SameLine(0.0f, 6.0f);
        }
        ImGui::Spacing();
        if (ImGui::Checkbox("Proximity VOIP (3D Spatial Voice)", &ctx.profile.voiceProximityEnabled)) {
            ctx.remoteMatch.SetVoiceReceiveSettings(ctx.profile.voiceChatMode == 0, ctx.profile.voiceProximityEnabled);
        }
        ImGui::SameLine(0.0f, 16.0f);
        ImGui::Checkbox("Show In-Game Text Chat", &ctx.profile.textChatEnabled);
        if (ctx.profile.voiceChatMode == 2) {
            ImGui::SliderFloat("Open-Mic Gate Threshold", &ctx.profile.micGateThreshold, 0.004f, 0.12f, "%.3f");
        }
        const char* pttSquadKey = engine::input::InputActionMapper::ScancodeDisplayName(
            ctx.actionMapper.BoundScancode(engine::input::BindableAction::PushToTalk));
        const char* pttProxKey = engine::input::InputActionMapper::ScancodeDisplayName(
            ctx.actionMapper.BoundScancode(engine::input::BindableAction::PushToTalkProx));
        const char* tChatKey = engine::input::InputActionMapper::ScancodeDisplayName(
            ctx.actionMapper.BoundScancode(engine::input::BindableAction::TeamChat));
        const char* aChatKey = engine::input::InputActionMapper::ScancodeDisplayName(
            ctx.actionMapper.BoundScancode(engine::input::BindableAction::AllChat));
        ImGui::TextDisabled("Mic Capture: %s   |   Squad PTT [%s] · Prox [%s] · Team [%s] · All [%s]",
            ctx.audio.IsVoiceCaptureActive() ? "ACTIVE (16kHz ADPCM)" : "STANDBY / NO MIC DETECTED",
            pttSquadKey, pttProxKey, tChatKey, aChatKey);

    } else {
        if (!ctx.backend.HasMeasuredRegionsOnce()) {
            ctx.backend.MeasureRegionLatencies();
        }
        RenderBackendAccountPanel(ctx, "SettingsNetwork", false);
        if (ImGui::Button("VIEW LEADERBOARDS & MATCH HISTORY", ImVec2(std::min(ScaledUiPx(280.0f), ImGui::GetContentRegionAvail().x), ScaledBtnH(30.0f)))) {
            ctx.returnScreen = UiScreen::SettingsModal;
            ctx.careerTab = CareerTab::OnlineStats;
            ctx.backend.RefreshAllOnlineData();
            ctx.uiScreen = UiScreen::CareerModal;
        }
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        const int netSplitCols = (modalSize.x < 700.0f) ? 1 : 2;
        if (ImGui::BeginTable("##NetSplit", netSplitCols, ImGuiTableFlags_SizingStretchSame)) {
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);

            ImGui::TextColored(kAmber, "SKILL-BASED MATCHMAKING");
            static int mmModeIdx = 0;
            static int mmRegionIdx = 0;
            static bool mmRankedQueue = false;
            const auto& modes = ctx.modeDb.All();
            if (!modes.empty()) {
                mmModeIdx = std::clamp(mmModeIdx, 0, static_cast<int>(modes.size()) - 1);
                if (ImGui::BeginCombo("Mode##MM", modes[static_cast<size_t>(mmModeIdx)].displayName.c_str())) {
                    for (int i = 0; i < static_cast<int>(modes.size()); ++i) {
                        const bool sel = (i == mmModeIdx);
                        if (ImGui::Selectable(modes[static_cast<size_t>(i)].displayName.c_str(), sel)) {
                            mmModeIdx = i;
                        }
                    }
                    ImGui::EndCombo();
                }
            }
            if (DrawTabButton("CASUAL", !mmRankedQueue, ScaledUiPx(110.0f), 26.0f)) mmRankedQueue = false;
            ImGui::SameLine(0.0f, 6.0f);
            if (DrawTabButton("RANKED (ELO)", mmRankedQueue, ScaledUiPx(130.0f), 26.0f)) mmRankedQueue = true;
            if (ctx.backend.Profile().loaded) {
                ImGui::SameLine(0.0f, 10.0f);
                ImGui::TextColored(kMint, "%s · %u MMR",
                    ctx.backend.Profile().rankTier.c_str(),
                    ctx.backend.Profile().mmr);
            }

            const auto& regions = ctx.backend.Regions();
            if (!regions.empty()) {
                mmRegionIdx = std::clamp(mmRegionIdx, 0, static_cast<int>(regions.size()) - 1);
                const auto& curR = regions[static_cast<size_t>(mmRegionIdx)];
                char curLabel[96];
                if (curR.pingMs >= 0) {
                    std::snprintf(curLabel, sizeof(curLabel), "%s (%d ms · %u srv)",
                        curR.region.c_str(), curR.pingMs, curR.availableServers);
                } else {
                    std::snprintf(curLabel, sizeof(curLabel), "%s (%u srv)",
                        curR.region.c_str(), curR.availableServers);
                }
                if (ImGui::BeginCombo("Region##MM", curLabel)) {
                    for (int i = 0; i < static_cast<int>(regions.size()); ++i) {
                        const auto& r = regions[static_cast<size_t>(i)];
                        char rLbl[96];
                        if (r.pingMs >= 0) {
                            std::snprintf(rLbl, sizeof(rLbl), "%s (%d ms · %u srv)",
                                r.region.c_str(), r.pingMs, r.availableServers);
                        } else {
                            std::snprintf(rLbl, sizeof(rLbl), "%s (%u srv)",
                                r.region.c_str(), r.availableServers);
                        }
                        if (ImGui::Selectable(rLbl, i == mmRegionIdx)) {
                            mmRegionIdx = i;
                        }
                    }
                    ImGui::EndCombo();
                }
            }
            if (ImGui::Button("PING REGIONS", ImVec2(ScaledUiPx(150.0f), ScaledBtnH(28.0f)))) {
                ctx.backend.MeasureRegionLatencies();
            }

            const auto& mm = ctx.backend.Matchmaking();
            const std::string chosenMode = !modes.empty() ? modes[static_cast<size_t>(mmModeIdx)].id : std::string("tdm");
            const std::string chosenRegion = !regions.empty() ? regions[static_cast<size_t>(mmRegionIdx)].region : std::string("global");
            const std::string chosenQueue = mmRankedQueue ? std::string("ranked") : std::string("casual");

            ImGui::Spacing();
            if (!mm.queued) {
                ImGui::PushStyleColor(ImGuiCol_Button, kAmber);
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.05f, 0.06f, 0.08f, 1.0f));
                if (ImGui::Button("FIND MATCH", ImVec2(ScaledUiPx(180.0f), ScaledBtnH(34.0f)))) {
                    ctx.backend.EnqueueMatchmaking(ctx.profile.playerName, chosenMode, chosenRegion, chosenQueue);
                }
                ImGui::PopStyleColor(2);
            } else {
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.26f, 0.09f, 0.11f, 0.96f));
                if (ImGui::Button("CANCEL QUEUE", ImVec2(ScaledUiPx(180.0f), ScaledBtnH(34.0f)))) {
                    ctx.backend.CancelMatchmaking();
                }
                ImGui::PopStyleColor();
            }
            if (!mm.statusMessage.empty()) {
                ImGui::SameLine();
                ImGui::TextColored(mm.isError ? kCoral : (mm.queued ? kAmber : kMint), "%s", mm.statusMessage.c_str());
            }

            const auto& room = ctx.backend.AssignedRoom();
            if (room.assigned) {
                ImGui::Spacing();
                ImGui::BeginChild("##AssignedRoomBox", ImVec2(0.0f, 0.0f),
                    ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY,
                    ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
                DrawBadgePill(room.queueType == "ranked" ? "RANKED MATCH READY" : "MATCH READY",
                    ImVec4(0.07f, 0.12f, 0.10f, 1.0f),
                    room.queueType == "ranked" ? kAmber : kMint);
                ImGui::SameLine();
                ImGui::Text("%s · %s · %s:%u (%zu players)",
                    room.modeId.c_str(), room.region.c_str(), room.serverHost.c_str(), room.serverPort, room.players.size());
                ImGui::TextDisabled("Active Map: %s", room.mapConfigPath.c_str());
                if (!room.teamAssignments.empty()) {
                    std::string alpha, bravo;
                    for (const auto& [pid, team] : room.teamAssignments) {
                        std::string& dst = (team == 0) ? alpha : bravo;
                        if (!dst.empty()) dst += ", ";
                        dst += pid.substr(0, 12);
                    }
                    ImGui::TextDisabled("Draft Teams  |  Alpha: [%s]  vs  Bravo: [%s]",
                        alpha.empty() ? "-" : alpha.c_str(),
                        bravo.empty() ? "-" : bravo.c_str());
                }

                const auto& arenas = ctx.arenaCatalog.Arenas();
                for (size_t i = 0; i < arenas.size(); ++i) {
                    const auto& ar = arenas[i];
                    uint32_t votes = 0;
                    for (const auto& [mp, cnt] : room.mapVoteTally) {
                        if (mp == ar.mapPath) votes = cnt;
                    }
                    char voteLbl[96];
                    std::snprintf(voteLbl, sizeof(voteLbl), "%s (%u)", ar.name.c_str(), votes);
                    if (ImGui::Button(voteLbl, ImVec2(ScaledUiPx(170.0f), ScaledBtnH(26.0f)))) {
                        ctx.backend.VoteRoomMap(ctx.profile.playerName, ar.mapPath);
                    }
                    if ((i % 2) == 0 && i + 1 < arenas.size()) ImGui::SameLine(0.0f, 6.0f);
                }

                ImGui::Spacing();
                ImGui::PushStyleColor(ImGuiCol_Button, kAmber);
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.05f, 0.06f, 0.08f, 1.0f));
                if (ImGui::Button("JOIN ASSIGNED SERVER", ImVec2(-1.0f, ScaledBtnH(34.0f)))) {
                    if (!room.mapConfigPath.empty() && room.mapConfigPath != ctx.matchSettings.mapConfigPath) {
                        ctx.onLoadMap(room.mapConfigPath);
                    }
                    ctx.onConnectServer(room.serverHost, room.serverPort);
                }
                ImGui::PopStyleColor(2);
                ImGui::EndChild();
            }

            if (netSplitCols == 2) ImGui::TableSetColumnIndex(1);
            else { ImGui::TableNextRow(); ImGui::TableSetColumnIndex(0); }

            ImGui::TextColored(kMint, "PARTY & FRIENDS");
            const auto& party = ctx.backend.Party();
            const std::string selfActorId = ctx.backend.EffectiveActorId(ctx.profile.playerName);
            if (!party.inParty) {
                if (ImGui::Button("CREATE PARTY", ImVec2(ScaledUiPx(146.0f), ScaledBtnH(28.0f)))) {
                    ctx.backend.CreateParty(ctx.profile.playerName, ctx.profile.playerName, chosenMode, chosenRegion, chosenQueue);
                }
                static char partyCodeBuf[16] = {};
                ImGui::SameLine();
                ImGui::SetNextItemWidth(ScaledUiPx(104.0f));
                ImGui::InputTextWithHint("##JoinPartyCode", "Code", partyCodeBuf, sizeof(partyCodeBuf));
                ImGui::SameLine();
                if (ImGui::Button("JOIN", ImVec2(ScaledUiPx(76.0f), ScaledBtnH(28.0f))) && partyCodeBuf[0] != '\0') {
                    ctx.backend.JoinParty(partyCodeBuf, ctx.profile.playerName, ctx.profile.playerName);
                    std::memset(partyCodeBuf, 0, sizeof(partyCodeBuf));
                }
            } else {
                const bool amLeader = (party.leaderAccountId == selfActorId);
                bool selfReady = true;
                for (const auto& m : party.members) {
                    if (m.accountId == selfActorId) {
                        selfReady = m.ready;
                        break;
                    }
                }

                ImGui::TextColored(kAmber, "PARTY %s (%zu/5) · %s · %s",
                    party.partyId.c_str(), party.members.size(),
                    party.queueType == "ranked" ? "RANKED" : "CASUAL",
                    party.modeId.c_str());
                ImGui::SameLine();
                if (ImGui::Button("COPY", ImVec2(ScaledUiPx(64.0f), ScaledBtnH(24.0f)))) {
                    ImGui::SetClipboardText(party.partyId.c_str());
                }
                ImGui::SameLine();
                if (ImGui::Button(selfReady ? "UNREADY" : "READY UP", ImVec2(ScaledUiPx(86.0f), ScaledBtnH(24.0f)))) {
                    ctx.backend.SetPartyReady(ctx.profile.playerName, !selfReady);
                }
                if (amLeader) {
                    ImGui::SameLine();
                    if (ImGui::Button("SYNC LOBBY", ImVec2(ScaledUiPx(96.0f), ScaledBtnH(24.0f)))) {
                        ctx.backend.UpdatePartySettings(ctx.profile.playerName, chosenMode, chosenRegion, chosenQueue);
                    }
                }
                ImGui::SameLine();
                if (ImGui::Button("LEAVE", ImVec2(ScaledUiPx(72.0f), ScaledBtnH(24.0f)))) {
                    ctx.backend.LeaveParty(ctx.profile.playerName);
                }

                for (size_t mi = 0; mi < party.members.size(); ++mi) {
                    const auto& m = party.members[mi];
                    const bool isLeader = (m.accountId == party.leaderAccountId);
                    ImGui::BulletText("%s%s · MMR %u · %s",
                        m.displayName.c_str(),
                        isLeader ? " [LEAD]" : "",
                        m.mmr,
                        m.ready ? "[READY]" : "[WAIT]");
                    if (amLeader && !isLeader) {
                        ImGui::SameLine();
                        ImGui::PushID(static_cast<int>(mi));
                        if (ImGui::SmallButton("KICK")) {
                            ctx.backend.KickPartyMember(ctx.profile.playerName, m.accountId);
                        }
                        ImGui::PopID();
                    }
                }

                if (!party.chat.empty()) {
                    ImGui::BeginChild("##PartyChatFeed", ImVec2(0.0f, 68.0f), ImGuiChildFlags_Borders);
                    const size_t startIdx = (party.chat.size() > 6u) ? (party.chat.size() - 6u) : 0u;
                    for (size_t ci = startIdx; ci < party.chat.size(); ++ci) {
                        ImGui::TextWrapped("%s: %s", party.chat[ci].senderName.c_str(), party.chat[ci].text.c_str());
                    }
                    ImGui::EndChild();
                }
                static char partyChatBuf[160] = {};
                ImGui::SetNextItemWidth(ScaledUiPx(210.0f));
                if (ImGui::InputTextWithHint("##PartyChatMsg", "Party lobby chat...",
                        partyChatBuf, sizeof(partyChatBuf), ImGuiInputTextFlags_EnterReturnsTrue) &&
                    partyChatBuf[0] != '\0') {
                    ctx.backend.SendPartyChat(ctx.profile.playerName, ctx.profile.playerName, partyChatBuf);
                    std::memset(partyChatBuf, 0, sizeof(partyChatBuf));
                }
                ImGui::SameLine();
                if (ImGui::Button("SEND##PChat", ImVec2(ScaledUiPx(66.0f), ScaledBtnH(24.0f))) && partyChatBuf[0] != '\0') {
                    ctx.backend.SendPartyChat(ctx.profile.playerName, ctx.profile.playerName, partyChatBuf);
                    std::memset(partyChatBuf, 0, sizeof(partyChatBuf));
                }
            }
            if (!party.statusMessage.empty()) {
                ImGui::TextColored(party.isError ? kCoral : kZincMuted, "%s", party.statusMessage.c_str());
            }

            if (ctx.backend.Auth().authenticated) {
                ImGui::Spacing();
                static char friendNameBuf[64] = {};
                ImGui::SetNextItemWidth(ScaledUiPx(180.0f));
                ImGui::InputTextWithHint("##AddFriendUser", "Friend username", friendNameBuf, sizeof(friendNameBuf));
                ImGui::SameLine();
                if (ImGui::Button("ADD FRIEND", ImVec2(ScaledUiPx(118.0f), ScaledBtnH(26.0f))) && friendNameBuf[0] != '\0') {
                    ctx.backend.AddFriendByUsername(friendNameBuf);
                    std::memset(friendNameBuf, 0, sizeof(friendNameBuf));
                }
                const auto& prof = ctx.backend.Profile();
                if (!prof.friendStatusMessage.empty()) {
                    ImGui::TextColored(prof.friendStatusError ? kCoral : kMint, "%s", prof.friendStatusMessage.c_str());
                }
                for (const auto& f : prof.friends) {
                    ImGui::TextDisabled("  %s · LV %u · MMR %u", f.displayName.c_str(), f.level, f.mmr);
                }
            }

            ImGui::Spacing();
            ImGui::Separator();
            ImGui::Spacing();
            ImGui::TextColored(kAmber, "DEDICATED SERVER & LAN DISCOVERY");
            ctx.lanScanner.Poll();
            if (!ctx.isOnline && ImGui::Button("SCAN LAN SERVERS", ImVec2(ScaledUiPx(198.0f), ScaledBtnH(32.0f)))) {
                ctx.lanScanner.StartScan();
            }
            const auto& found = ctx.lanScanner.Results();
            if (!found.empty()) {
                ImGui::Spacing();
                for (const auto& srv : found) {
                    char rowLbl[128];
                    std::snprintf(rowLbl, sizeof(rowLbl), "JOIN %s (%s · %s · %u/%u)",
                        srv.serverName.c_str(), srv.mapName.c_str(), srv.modeId.c_str(), srv.playerCount, srv.maxPlayers);
                    if (ImGui::Button(rowLbl, ImVec2(-1.0f, ScaledBtnH(28.0f)))) {
                        ctx.onConnectServer(srv.host, srv.gamePort);
                    }
                }
            }
            ImGui::Spacing();
            ImGui::InputText("Server Host IP", ctx.serverHostBuf, ctx.serverHostBufSize);
            ImGui::InputInt("Port", &ctx.serverPort);
            ctx.serverPort = std::clamp(ctx.serverPort, 1024, 65535);
            if (!ctx.isOnline) {
                ImGui::PushStyleColor(ImGuiCol_Button, kAmber);
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.05f, 0.06f, 0.08f, 1.0f));
                if (ImGui::Button("CONNECT TO SERVER", ImVec2(ScaledUiPx(210.0f), ScaledBtnH(34.0f)))) {
                    ctx.onConnectServer(ctx.serverHostBuf, static_cast<uint16_t>(ctx.serverPort));
                }
                ImGui::PopStyleColor(2);
            } else if (ImGui::Button("DISCONNECT", ImVec2(ScaledUiPx(210.0f), ScaledBtnH(34.0f)))) {
                ctx.onStartNewMatch();
            }

            const std::string wsRelayUrl = engine::networking::WebSocketRelayCodec::FormatRelayUrl(
                ctx.backendUrlBuf ? ctx.backendUrlBuf : ctx.profile.backendUrl,
                ctx.serverHostBuf ? ctx.serverHostBuf : "127.0.0.1",
                static_cast<uint16_t>(ctx.serverPort));
            ImGui::Spacing();
            ImGui::TextDisabled("WASM Browser WS-UDP Relay:");
            ImGui::TextColored(kMint, "%s", wsRelayUrl.c_str());

            ImGui::EndTable();
        }
    }
    ImGui::EndChild();
    ImGui::End();
}

} // namespace game::ui::menus
