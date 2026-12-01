#include "GameSession.hpp"

#include "engine/assets/GltfLoader.hpp"
#include "engine/audio/VoiceCodec.hpp"
#include "engine/core/Config.hpp"
#include "engine/core/Localization.hpp"
#include "engine/core/Log.hpp"
#include "engine/core/Vfs.hpp"
#include "engine/networking/ENetTransport.hpp"
#include "engine/physics/PhysicsLayers.hpp"
#include "scene/ActorRenderer.hpp"
#include "scene/WorldPropRenderer.hpp"
#include "ui/widgets/UiTheme.hpp"

#include <SDL3/SDL_keyboard.h>
#include <SDL3/SDL_mouse.h>
#include <SDL3/SDL_scancode.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <glm/gtc/matrix_transform.hpp>
#include <imgui.h>
#include <nlohmann/json.hpp>

namespace game {

void GameSession::UpdateTheaterPlayback(const engine::input::InputState& input, float frameDt) {
    const float maxDur = std::max(0.0f, m_theaterClip.durationSec);
    if (m_theaterPlaying && maxDur > 0.0f) {
        m_theaterTimeSec += frameDt * std::clamp(m_theaterSpeed, 0.1f, 4.0f);
        if (m_theaterTimeSec >= maxDur) {
            m_theaterTimeSec = maxDur;
            m_theaterPlaying = false;
        }
    }

    uint32_t focusId = 0;
    if (!m_theaterClip.actors.empty()) {
        if (m_theaterFocusActorIdx >= m_theaterClip.actors.size()) {
            m_theaterFocusActorIdx = 0;
        }
        focusId = m_theaterClip.actors[m_theaterFocusActorIdx].actorId;
    }

    const auto snap = m_theaterClip.SampleAtTimeSec(m_theaterTimeSec, focusId);
    const gameplay::game_modes::ActorSnapshot* focused = nullptr;
    for (const auto& a : snap.actors) {
        if (a.actorId == focusId || (!focused && a.isLocalPlayer)) {
            focused = &a;
        }
    }
    if (!focused && !snap.actors.empty()) {
        focused = &snap.actors.front();
    }

    m_theaterCamera.SetPerspective(m_profile.fovDeg, 0.05f, 500.0f);
    if (m_theaterCamMode == 2) {
        if (input.IsMouseButtonDown(engine::input::MouseButton::Right)) {
            m_theaterCamera.SetOrientation(
                m_theaterCamera.YawDeg() + input.MouseDeltaX() * 0.16f,
                std::clamp(m_theaterCamera.PitchDeg() - input.MouseDeltaY() * 0.16f, -85.0f, 85.0f));
        }
        glm::vec3 move(0.0f);
        if (input.IsKeyDown(SDL_SCANCODE_W)) move += m_theaterCamera.Forward();
        if (input.IsKeyDown(SDL_SCANCODE_S)) move -= m_theaterCamera.Forward();
        if (input.IsKeyDown(SDL_SCANCODE_D)) move += m_theaterCamera.Right();
        if (input.IsKeyDown(SDL_SCANCODE_A)) move -= m_theaterCamera.Right();
        if (input.IsKeyDown(SDL_SCANCODE_SPACE)) move += glm::vec3(0.0f, 1.0f, 0.0f);
        if (input.IsKeyDown(SDL_SCANCODE_LCTRL)) move -= glm::vec3(0.0f, 1.0f, 0.0f);
        if (glm::dot(move, move) > 1e-5f) {
            const float spd = input.IsKeyDown(SDL_SCANCODE_LSHIFT) ? 18.0f : 9.5f;
            m_theaterCamera.SetPosition(m_theaterCamera.Position() + glm::normalize(move) * spd * frameDt);
        }
        return;
    }

    if (!focused) return;

    if (m_theaterCamMode == 1) {
        const float eyeH = focused->isProne ? 0.35f : (focused->isCrouching ? 1.05f : 1.54f);
        m_theaterCamera.SetPosition(focused->position + glm::vec3(0.0f, eyeH, 0.0f));
        m_theaterCamera.SetOrientation(focused->yawDeg, focused->pitchDeg);
        return;
    }

    if (input.IsMouseButtonDown(engine::input::MouseButton::Right)) {
        m_theaterOrbitYawOffsetDeg += input.MouseDeltaX() * 0.22f;
        m_theaterOrbitPitchDeg = std::clamp(m_theaterOrbitPitchDeg + input.MouseDeltaY() * 0.18f, -25.0f, 65.0f);
    }
    const float yawRad = glm::radians(focused->yawDeg + m_theaterOrbitYawOffsetDeg);
    const float pitchRad = glm::radians(m_theaterOrbitPitchDeg);
    const glm::vec3 lookTarget = focused->position + glm::vec3(0.0f, 1.35f, 0.0f);
    const float dist = 4.2f;
    const glm::vec3 camOffset(
        -std::cos(yawRad) * std::cos(pitchRad) * dist,
        std::sin(pitchRad) * dist + 0.55f,
        -std::sin(yawRad) * std::cos(pitchRad) * dist);
    m_theaterCamera.SetPosition(lookTarget + camOffset);
    m_theaterCamera.LookAt(lookTarget);
}

void GameSession::UpdateMapEditor(const engine::input::InputState& input, float frameDt) {
    m_editorCamera.SetPerspective(62.0f, 0.05f, 500.0f);
    if (input.IsMouseButtonDown(engine::input::MouseButton::Right)) {
        m_editorCamera.SetOrientation(
            m_editorCamera.YawDeg() + input.MouseDeltaX() * 0.16f,
            std::clamp(m_editorCamera.PitchDeg() - input.MouseDeltaY() * 0.16f, -85.0f, 85.0f));
    }

    glm::vec3 move(0.0f);
    if (input.IsKeyDown(SDL_SCANCODE_W)) move += m_editorCamera.Forward();
    if (input.IsKeyDown(SDL_SCANCODE_S)) move -= m_editorCamera.Forward();
    if (input.IsKeyDown(SDL_SCANCODE_D)) move += m_editorCamera.Right();
    if (input.IsKeyDown(SDL_SCANCODE_A)) move -= m_editorCamera.Right();
    if (input.IsKeyDown(SDL_SCANCODE_SPACE)) move += glm::vec3(0.0f, 1.0f, 0.0f);
    if (input.IsKeyDown(SDL_SCANCODE_LCTRL)) move -= glm::vec3(0.0f, 1.0f, 0.0f);
    if (glm::dot(move, move) > 1e-5f) {
        const float spd = input.IsKeyDown(SDL_SCANCODE_LSHIFT) ? 20.0f : 11.0f;
        m_editorCamera.SetPosition(m_editorCamera.Position() + glm::normalize(move) * spd * frameDt);
    }

    const bool typing = ImGui::GetCurrentContext() && ImGui::GetIO().WantTextInput;
    if (!typing) {
        if (input.WasKeyPressed(SDL_SCANCODE_R)) {
            m_editorPlaceYawDeg = std::fmod(m_editorPlaceYawDeg + 45.0f, 360.0f);
        }
        if (input.WasKeyPressed(SDL_SCANCODE_Q)) {
            m_editorPlaceYawDeg = std::fmod(m_editorPlaceYawDeg + 345.0f, 360.0f);
        }
        if (input.WasKeyPressed(SDL_SCANCODE_E)) {
            m_editorPlaceYawDeg = std::fmod(m_editorPlaceYawDeg + 15.0f, 360.0f);
        }
        if (input.WasKeyPressed(SDL_SCANCODE_G)) {
            if (m_editorGridSnapMeters < 0.1f) m_editorGridSnapMeters = 0.5f;
            else if (m_editorGridSnapMeters < 0.8f) m_editorGridSnapMeters = 1.0f;
            else m_editorGridSnapMeters = 0.0f;
            m_editorStatusMsg = (m_editorGridSnapMeters > 0.1f)
                ? ("Grid Snap: " + std::string(m_editorGridSnapMeters > 0.8f ? "1.0m" : "0.5m"))
                : "Grid Snap: OFF";
        }
        if (input.WasKeyPressed(SDL_SCANCODE_RIGHTBRACKET)) {
            m_editorHeightOffset = std::clamp(m_editorHeightOffset + 0.5f, -2.0f, 6.0f);
        }
        if (input.WasKeyPressed(SDL_SCANCODE_LEFTBRACKET)) {
            m_editorHeightOffset = std::clamp(m_editorHeightOffset - 0.5f, -2.0f, 6.0f);
        }
        if (input.WasKeyPressed(SDL_SCANCODE_X) || input.WasKeyPressed(SDL_SCANCODE_BACKSPACE)) {
            DeleteAimedEditorItem();
        }
    }

    m_editorCursorHit = false;
    m_editorHoveredPropIdx = -1;
    m_editorHoveredPropLabel.clear();
    const glm::vec3 rayOrigin = m_editorCamera.Position();
    const glm::vec3 rayDir = m_editorCamera.Forward();
    if (m_editorPhysics.IsInitialized()) {
        const auto hit = m_editorPhysics.Raycast(rayOrigin, rayDir, 120.0f);
        if (hit.hit) {
            m_editorCursorHit = true;
            m_editorCursorPos = hit.point;
        }
    }
    if (!m_editorCursorHit && rayDir.y < -0.02f) {
        const float t = -rayOrigin.y / rayDir.y;
        if (t > 0.5f && t < 120.0f) {
            m_editorCursorHit = true;
            m_editorCursorPos = rayOrigin + rayDir * t;
        }
    }
    if (m_editorCursorHit) {
        m_editorCursorPos.x = std::clamp(m_editorCursorPos.x, m_mapConfig.boundsMin.x - 1.0f, m_mapConfig.boundsMax.x + 1.0f);
        m_editorCursorPos.z = std::clamp(m_editorCursorPos.z, m_mapConfig.boundsMin.z - 1.0f, m_mapConfig.boundsMax.z + 1.0f);
        m_editorRawHitPos = m_editorCursorPos;

        float bestDist = 1.65f;
        for (size_t i = 0; i < m_mapConfig.customProps.size(); ++i) {
            const auto& cp = m_mapConfig.customProps[i];
            const float dXZ = glm::length(glm::vec2(cp.position.x - m_editorRawHitPos.x, cp.position.z - m_editorRawHitPos.z));
            const float dY = std::abs((cp.position.y + cp.halfExtents.y * 0.5f) - m_editorRawHitPos.y);
            if (dXZ <= 1.65f && dY <= 2.4f && dXZ < bestDist) {
                bestDist = dXZ;
                m_editorHoveredPropIdx = static_cast<int>(i);
                m_editorHoveredPropLabel = cp.propType;
            }
        }

        if (m_editorGridSnapMeters > 0.05f) {
            m_editorCursorPos.x = std::round(m_editorCursorPos.x / m_editorGridSnapMeters) * m_editorGridSnapMeters;
            m_editorCursorPos.z = std::round(m_editorCursorPos.z / m_editorGridSnapMeters) * m_editorGridSnapMeters;
        }
        m_editorCursorPos.y = std::clamp(m_editorCursorPos.y + m_editorHeightOffset, -2.0f, 12.0f);
    }

    const bool lmbDown = input.IsMouseButtonDown(engine::input::MouseButton::Left);
    const bool uiCapturedMouse = ImGui::GetCurrentContext() && ImGui::GetIO().WantCaptureMouse;
    if (lmbDown && !m_editorPrevLmbDown && !uiCapturedMouse && m_editorCursorHit) {
        PlaceEditorItemAtCursor();
    }
    m_editorPrevLmbDown = lmbDown;
}

void GameSession::Update(const engine::input::InputState& input, SDL_Window* window, float frameDt) {
    m_menuOrbitTime += frameDt;
    m_backend.Poll();
    m_backend.TickPeriodicPolling(frameDt);
    if (m_backend.ConsumeAuthDirty()) {
        const auto& auth = m_backend.Auth();
        m_profile.backendUrl = m_backend.BaseUrl();
        m_profile.authAccountId = auth.accountId;
        m_profile.authUsername = auth.username;
        m_profile.authToken = auth.token;
        m_profile.authRefreshToken = auth.refreshToken;
        if (auth.authenticated && !auth.username.empty()) {
            m_profile.playerName = auth.username;
            m_matchSettings.playerName = auth.username;
        }
        gameplay::progression::LocalProfileStore::Save(m_profile);
    }

    if (m_freeFlyMode) {
        m_freeFlyCamera.UpdateFreeFly(input, frameDt);
        return;
    }

    if (m_uiScreen == UiScreen::BuyMenu) {
        const bool typingInUi = ImGui::GetCurrentContext() && ImGui::GetIO().WantTextInput;
        const auto armorySc = static_cast<SDL_Scancode>(
            m_actionMapper.BoundScancode(engine::input::BindableAction::Armory));
        if (!typingInUi && input.WasKeyPressed(armorySc)) {
            if (m_returnScreen == UiScreen::InGame) {
                m_uiScreen = UiScreen::InGame;
                m_requestMouseCapture = true;
            } else {
                m_uiScreen = m_returnScreen;
            }
        }
        if (m_returnScreen == UiScreen::InGame) {
            m_simClock.Accumulate(frameDt);
            while (m_simClock.ConsumeStep()) {
                engine::input::PlayerInputCmd idleCmd{};
                ActiveAuthority().SubmitLocalInput(idleCmd);
                ActiveAuthority().Step(m_simClock.FixedDt());
            }
        }
        return;
    }

    if (m_uiScreen == UiScreen::Theater) {
        UpdateTheaterPlayback(input, frameDt);
        return;
    }

    if (m_uiScreen == UiScreen::MapEditor) {
        UpdateMapEditor(input, frameDt);
        return;
    }

    if (m_uiScreen != UiScreen::InGame) {
        const float angle = m_menuOrbitTime * 0.16f + 0.55f;
        m_menuCamera.SetPerspective(52.0f, 0.05f, 500.0f);
        m_menuCamera.SetPosition(glm::vec3(std::cos(angle) * 13.6f, 3.85f, std::sin(angle) * 13.6f));
        m_menuCamera.LookAt(glm::vec3(0.0f, 1.55f, 0.0f));
        return;
    }

    if (m_hitstopTimer > 0.0f) {
        m_hitstopTimer = std::max(0.0f, m_hitstopTimer - frameDt);
    }
    const float effectiveDt = (m_hitstopTimer > 0.0f) ? (frameDt * 0.22f) : frameDt;
    m_simClock.Accumulate(effectiveDt);
    const float fixedDt = m_simClock.FixedDt();
    bool firstSubstep = true;
    bool holdBreathReq = false;
    float leanReq = 0.0f;
    bool touchKillcamSkip = false;
    m_scoreboardHeld = !m_chatInputOpen && (input.IsKeyDown(static_cast<SDL_Scancode>(
        m_actionMapper.BoundScancode(engine::input::BindableAction::Scoreboard))) ||
        (m_mobileInput.TouchControlsEnabled() && m_mobileInput.TouchState().scoreboardToggled));
    m_cameraRig.SetBaseFovDeg(m_profile.fovDeg);

    if (!m_chatInputOpen && m_profile.textChatEnabled) {
        const auto teamChatSc = static_cast<SDL_Scancode>(
            m_actionMapper.BoundScancode(engine::input::BindableAction::TeamChat));
        const auto allChatSc = static_cast<SDL_Scancode>(
            m_actionMapper.BoundScancode(engine::input::BindableAction::AllChat));
        const bool openTeam = (teamChatSc > 0 && input.WasKeyPressed(teamChatSc));
        const bool openAll = (allChatSc > 0 && input.WasKeyPressed(allChatSc));
        if (openTeam || openAll) {
            m_chatInputOpen = true;
            m_chatFocusRequested = true;
            m_chatComposeChannel = openTeam
                ? engine::networking::ChatChannel::Team
                : engine::networking::ChatChannel::All;
            std::memset(m_chatInputBuf, 0, sizeof(m_chatInputBuf));
            if (window) {
                SDL_SetWindowRelativeMouseMode(window, false);
                SDL_StartTextInput(window);
            }
        }
    }

    while (m_simClock.ConsumeStep()) {
        if (m_chatInputOpen) {
            engine::input::PlayerInputCmd idleCmd{};
            idleCmd.sequenceId = ++m_inputSeq;
            idleCmd.tickIndex = static_cast<uint32_t>(m_simClock.TickIndex());
            ActiveAuthority().SubmitLocalInput(idleCmd);
            ActiveAuthority().Step(fixedDt);
            continue;
        }
        auto cmd = m_actionMapper.SampleTickCommand(
            input,
            ++m_inputSeq,
            static_cast<uint32_t>(m_simClock.TickIndex()),
            fixedDt);
        if (!firstSubstep) {
            cmd.firePressed = false;
            cmd.jumpPressed = false;
            cmd.reloadPressed = false;
            cmd.throwGrenadePressed = false;
            cmd.weaponSlot = 0;
            cmd.switchPerspectivePressed = false;
            cmd.buyMenuPressed = false;
            cmd.cycleThrowablePressed = false;
            cmd.useEquipmentPressed = false;
            cmd.thermalTogglePressed = false;
            cmd.zoomStepDelta = 0;
            cmd.inspectPressed = false;
            cmd.flashlightPressed = false;
            cmd.interactPressed = false;
            cmd.pingPressed = false;
            cmd.deployGadgetPressed = false;
            cmd.scorestreakSlot = 0;
            cmd.squadOrderSlot = 0;
            cmd.quickChatSlot = 0;
        }
        firstSubstep = false;
        holdBreathReq = holdBreathReq || cmd.holdBreathHeld;
        leanReq = cmd.leanInput;

        // Defer tap ping so holding P / MMB opens the 6-sector Quick-Chat Radial Wheel.
        cmd.pingPressed = false;
        if (cmd.pingHeld) {
            m_quickWheelHoldSec += fixedDt;
            if (!m_quickWheelOpen && m_quickWheelHoldSec >= 0.16f) {
                m_quickWheelOpen = true;
                m_quickWheelVecX = 0.0f;
                m_quickWheelVecY = 0.0f;
                m_quickWheelSector = 0;
            }
            if (m_quickWheelOpen) {
                const float magSq = m_quickWheelVecX * m_quickWheelVecX + m_quickWheelVecY * m_quickWheelVecY;
                if (magSq > 16.0f) {
                    float ang = std::atan2(m_quickWheelVecX, -m_quickWheelVecY);
                    if (ang < 0.0f) ang += 6.2831853f;
                    m_quickWheelSector = static_cast<int>(std::floor((ang + 3.14159265f / 6.0f) / (6.2831853f / 6.0f))) % 6;
                }
            }
        } else if (m_quickWheelHoldSec > 0.0f) {
            if (m_quickWheelOpen && m_quickWheelSector >= 0 && m_quickWheelSector < 6) {
                cmd.quickChatSlot = static_cast<uint8_t>(m_quickWheelSector + 1);
            } else {
                cmd.pingPressed = true;
            }
            m_quickWheelOpen = false;
            m_quickWheelHoldSec = 0.0f;
            m_quickWheelVecX = 0.0f;
            m_quickWheelVecY = 0.0f;
            m_quickWheelSector = -1;
        }

        if (cmd.buyMenuPressed) {
            OpenBuyMenu(window);
            return;
        }
        if (cmd.inspectPressed) {
            m_viewmodel.TriggerInspectAnim();
        }
        if (cmd.flashlightPressed) {
            if (ActiveAuthority().BuildWorldView().local.tacticalBatteryLocked && !m_flashlightEnabled) {
                m_audio.Play2D("audio/dry_fire.wav", engine::audio::AudioBus::UI, 0.50f);
            } else {
                m_flashlightEnabled = !m_flashlightEnabled;
                m_audio.Play2D("audio/pickup.wav", engine::audio::AudioBus::UI, 0.40f);
            }
        }
        if (cmd.zoomStepDelta != 0) {
            m_cameraRig.StepZoom(cmd.zoomStepDelta);
        }
        if (cmd.thermalTogglePressed) {
            if (ActiveAuthority().BuildWorldView().local.tacticalBatteryLocked && !m_cameraRig.IsThermalEnabled()) {
                m_audio.Play2D("audio/dry_fire.wav", engine::audio::AudioBus::UI, 0.50f);
            } else {
                m_cameraRig.ToggleThermal();
            }
        }

        if (m_mobileInput.TouchControlsEnabled()) {
            const auto& ts = m_mobileInput.TouchState();
            cmd.moveForward = std::clamp(cmd.moveForward + ts.moveY, -1.0f, 1.0f);
            cmd.moveRight = std::clamp(cmd.moveRight + ts.moveX, -1.0f, 1.0f);
            cmd.sprintHeld = cmd.sprintHeld || ts.sprintHeld;
            cmd.fireHeld = cmd.fireHeld || ts.fireHeld;
            cmd.firePressed = cmd.firePressed || ts.firePressed;
            cmd.adsHeld = cmd.adsHeld || ts.adsHeld;
            cmd.jumpHeld = cmd.jumpHeld || ts.jumpHeld;
            cmd.jumpPressed = cmd.jumpPressed || ts.jumpPressed;
            cmd.crouchHeld = cmd.crouchHeld || ts.crouchToggled;
            cmd.reloadPressed = cmd.reloadPressed || ts.reloadPressed;
            cmd.throwGrenadePressed = cmd.throwGrenadePressed || ts.throwGrenadePressed;
            cmd.throwGrenadeHeld = cmd.throwGrenadeHeld || ts.throwGrenadeHeld;
            cmd.abilityPressed = cmd.abilityPressed || ts.abilityPressed;
            cmd.useEquipmentPressed = cmd.useEquipmentPressed || ts.useEquipmentPressed;
            cmd.interactPressed = cmd.interactPressed || ts.interactPressed;
            cmd.interactHeld = cmd.interactHeld || ts.interactHeld;
            if (ts.zoomPressed) {
                cmd.zoomStepDelta = 1;
            }
            if (ts.switchPerspectivePressed) {
                cmd.switchPerspectivePressed = true;
            }
            if (ts.weaponCycleDelta != 0) {
                cmd.weaponCycleDelta = ts.weaponCycleDelta;
            }
            if (ts.jumpPressed || ts.firePressed) {
                touchKillcamSkip = true;
            }
            m_mobileInput.ClearOneShotTouchButtons();
        }
        if (cmd.switchPerspectivePressed) {
            m_cameraRig.ToggleFpsTps();
            m_profile.preferThirdPerson = (m_cameraRig.Perspective() == gameplay::player::CameraPerspective::ThirdPerson);
        }
        ActiveAuthority().SubmitLocalInput(cmd);
        ActiveAuthority().Step(fixedDt);

        {
            const float rPitch = ActiveAuthority().LocalRecoilPitchDeg();
            const float rYaw = ActiveAuthority().LocalRecoilYawDeg();
            if (rPitch != 0.0f || rYaw != 0.0f) {
                m_cameraRig.AddRecoilImpulse(rPitch, rYaw);
            }
            if (ActiveAuthority().ConsumeLocalShotShake()) {
                m_cameraRig.AddCameraShake(0.16f * m_profile.cameraShakeScale);
                const auto wvShot = ActiveAuthority().BuildWorldView();
                if (wvShot.local.valid && wvShot.local.weaponCategory == gameplay::weapons::WeaponCategory::Melee) {
                    m_viewmodel.TriggerMeleeSwing();
                } else {
                    m_viewmodel.TriggerRecoilKick();
                }
                if (m_actionMapper.GetSettings().gamepadRumble) {
                    m_actionMapper.Gamepad().TriggerRumble(0.40f, 0.25f, 70u);
                }
            }
            const float landImpact = ActiveAuthority().ConsumeLocalLandingImpact();
            if (landImpact > 0.1f) {
                m_viewmodel.TriggerLandingDip(landImpact);
                m_cameraRig.AddCameraShake(std::clamp(landImpact * 0.025f, 0.05f, 0.28f) * m_profile.cameraShakeScale);
            }
            if (ActiveAuthority().ConsumeLocalKillImpact()) {
                m_hitstopTimer = 0.032f;
                m_cameraRig.AddCameraShake(0.24f * m_profile.cameraShakeScale);
            }
        }

        // Death collapse easing followed by Instant Replay Killcam (offline) & Teammate Spectate.
        const auto loopSnap = ActiveAuthority().BuildSnapshot();
        const gameplay::game_modes::ActorSnapshot* deadSnap = nullptr;
        for (const auto& a : loopSnap.actors) {
            if (a.isLocalPlayer) {
                deadSnap = &a;
                break;
            }
        }
        if (deadSnap && !deadSnap->alive) {
            if (touchKillcamSkip || input.WasKeyPressed(static_cast<SDL_Scancode>(
                    m_actionMapper.BoundScancode(engine::input::BindableAction::Jump)))) {
                m_killcamSkipped = true;
            }
            const auto& clip = m_match.LastKillcamClip();
            constexpr float kDeathCollapseSec = 0.90f;
            constexpr float kKillcamEndSec = 4.30f;
            if (deadSnap->deathElapsedSec < kDeathCollapseSec) {
                const float u = std::clamp(deadSnap->deathElapsedSec / 0.45f, 0.0f, 1.0f);
                const float fallT = u * u * (3.0f - 2.0f * u);
                const glm::vec3 basePos = deadSnap->position;
                const float yawRad = glm::radians(deadSnap->yawDeg);
                const glm::vec3 fwd(std::cos(yawRad), 0.0f, std::sin(yawRad));
                const glm::vec3 eye = basePos + glm::vec3(0.0f, glm::mix(1.52f, 0.28f, fallT), 0.0f) - fwd * (0.45f * fallT);
                const glm::vec3 lookTarget = (glm::length(deadSnap->lastAttackerPos - basePos) > 0.25f)
                    ? (deadSnap->lastAttackerPos + glm::vec3(0.0f, 1.25f, 0.0f))
                    : (basePos + fwd * 6.0f + glm::vec3(0.0f, glm::mix(1.4f, 2.2f, fallT), 0.0f));
                m_killcamCamera.SetPerspective(72.0f, 0.05f, 500.0f);
                m_killcamCamera.SetPosition(eye);
                m_killcamCamera.LookAt(lookTarget);
                m_killcamActive = true;
                m_killcamRemainingSec = 0.0f;
                m_spectatingActive = false;
            } else if (!m_isOnline && !m_killcamSkipped && clip.valid && !clip.frames.empty() &&
                deadSnap->deathElapsedSec < kKillcamEndSec) {
                m_killcamRemainingSec = kKillcamEndSec - deadSnap->deathElapsedSec;
                m_killcamKillerName = clip.killerName;
                m_spectatingActive = false;

                const float t = std::clamp((deadSnap->deathElapsedSec - kDeathCollapseSec) / (kKillcamEndSec - kDeathCollapseSec), 0.0f, 1.0f);
                const size_t fIdx = std::min(
                    clip.frames.size() - 1,
                    static_cast<size_t>(t * static_cast<float>(clip.frames.size())));
                const auto& rFrame = clip.frames[fIdx];
                const gameplay::game_modes::ReplayActorPose* killerPose = nullptr;
                for (const auto& rp : rFrame.actors) {
                    if (rp.actorId == clip.killerActorId) {
                        killerPose = &rp;
                        break;
                    }
                }
                if (killerPose) {
                    const float eyeH = killerPose->isProne ? 0.34f : (killerPose->isCrouching ? 1.15f : 1.62f);
                    const glm::vec3 eye = killerPose->position + glm::vec3(0.0f, eyeH, 0.0f);
                    const float yawRad = glm::radians(killerPose->yawDeg);
                    const float pitchRad = glm::radians(killerPose->pitchDeg);
                    const float cp = std::cos(pitchRad);
                    const glm::vec3 fwd = glm::normalize(glm::vec3(
                        std::cos(yawRad) * cp, std::sin(pitchRad), std::sin(yawRad) * cp));
                    m_killcamCamera.SetPerspective(64.0f, 0.05f, 500.0f);
                    m_killcamCamera.SetPosition(eye);
                    m_killcamCamera.LookAt(eye + fwd * 12.0f);
                    m_killcamActive = true;
                }
            } else {
                m_killcamRemainingSec = 0.0f;
                std::vector<const gameplay::game_modes::ActorSnapshot*> candidates;
                for (const auto& a : loopSnap.actors) {
                    if (!a.alive || a.isLocalPlayer) continue;
                    if (!loopSnap.teamBased || a.teamId == deadSnap->teamId) {
                        candidates.push_back(&a);
                    }
                }
                if (candidates.empty()) {
                    for (const auto& a : loopSnap.actors) {
                        if (a.alive && !a.isLocalPlayer) {
                            candidates.push_back(&a);
                        }
                    }
                }
                if (!candidates.empty()) {
                    size_t curIdx = 0;
                    for (size_t i = 0; i < candidates.size(); ++i) {
                        if (candidates[i]->actorId == m_spectateActorId) {
                            curIdx = i;
                            break;
                        }
                    }
                    if (input.WasKeyPressed(static_cast<SDL_Scancode>(
                            m_actionMapper.BoundScancode(engine::input::BindableAction::LeanRight)))) {
                        curIdx = (curIdx + 1u) % candidates.size();
                    } else if (input.WasKeyPressed(static_cast<SDL_Scancode>(
                            m_actionMapper.BoundScancode(engine::input::BindableAction::LeanLeft)))) {
                        curIdx = (curIdx + candidates.size() - 1u) % candidates.size();
                    }
                    const auto* target = candidates[curIdx];
                    m_spectateActorId = target->actorId;
                    m_spectatingName = target->displayName;
                    m_spectatingActive = true;
                    const float yawRad = glm::radians(target->yawDeg);
                    const glm::vec3 fwd(std::cos(yawRad), 0.0f, std::sin(yawRad));
                    const glm::vec3 focus = target->position + glm::vec3(0.0f, 1.45f, 0.0f);
                    m_killcamCamera.SetPerspective(65.0f, 0.05f, 500.0f);
                    m_killcamCamera.SetPosition(focus - fwd * 2.75f + glm::vec3(0.0f, 0.85f, 0.0f));
                    m_killcamCamera.LookAt(focus + fwd * 6.0f);
                    m_killcamActive = true;
                } else {
                    m_killcamActive = false;
                    m_spectatingActive = false;
                }
            }
        } else {
            m_killcamActive = false;
            m_killcamRemainingSec = 0.0f;
            m_killcamSkipped = false;
            m_spectatingActive = false;
            m_spectateActorId = 0;
            m_spectatingName.clear();
            m_killcamKillerName.clear();
        }
    }

    const auto worldView = ActiveAuthority().BuildWorldView();
    if (worldView.local.valid && worldView.local.tacticalBatteryLocked) {
        m_flashlightEnabled = false;
        m_cameraRig.SetThermalEnabled(false);
    }
    if (!m_isOnline) {
        m_match.SetLocalBatteryUsage(m_flashlightEnabled, m_cameraRig.IsThermalEnabled());
    }
    const auto snap = ActiveAuthority().BuildSnapshot();
    const gameplay::game_modes::ActorSnapshot* localActorSnap = nullptr;
    for (const auto& a : snap.actors) {
        if (a.isLocalPlayer) {
            localActorSnap = &a;
            break;
        }
    }

    const gameplay::player::CharacterController* activeController = nullptr;
    if (m_isOnline) {
        activeController = &m_remoteMatch.PredictedCharacter();
    } else if (const auto* local = m_match.LocalPlayer()) {
        activeController = &local->controller;
    }

    if (activeController != nullptr) {
        m_cameraRig.SetAdsFovDeg(worldView.local.valid ? worldView.local.adsFovDeg : 52.0f);
        m_cameraRig.SetScopeLimits(1.0f, worldView.local.valid ? worldView.local.scopeMaxZoomX : 1.0f);
        const engine::physics::PhysicsWorld* activePhysics =
            m_isOnline ? &m_remoteMatch.Physics() : &m_match.Physics();
        const bool isAdsNow = worldView.local.valid && worldView.local.isAds;
        m_cameraRig.Update(*activeController, activePhysics, isAdsNow, frameDt, holdBreathReq, leanReq);
        m_actionMapper.SetLookSensitivityScale(m_cameraRig.ZoomSensitivityMultiplier());

        m_audioDispatcher.Dispatch(ActiveAuthority(), activePhysics, m_audio, ActiveCamera());
        m_vfxDispatcher.Dispatch(
            ActiveAuthority(), worldView, m_vfx, m_viewmodel, m_cameraRig,
            m_matchSettings.attachments, ActiveCamera(), m_freeFlyMode);

        if (localActorSnap && localActorSnap->alive && localActorSnap->health <= 25.0f) {
            m_heartbeatTimer -= frameDt;
            if (m_heartbeatTimer <= 0.0f) {
                m_heartbeatTimer = 1.05f;
                m_audio.Play2D("audio/heartbeat_low.wav", engine::audio::AudioBus::Effects, 0.55f);
            }
        } else {
            m_heartbeatTimer = 0.0f;
        }
    } else {
        m_heartbeatTimer = 0.0f;
    }

    const auto weather = static_cast<engine::renderer::WeatherPreset>(std::min<uint8_t>(3, m_profile.preferredWeather));
    const int8_t desiredAmbient = (weather != engine::renderer::WeatherPreset::Daylight) ? 1 : 0;
    if (desiredAmbient != m_activeAmbientState) {
        m_activeAmbientState = desiredAmbient;
        if (desiredAmbient == 1) {
            m_audio.SetAmbientLoop("audio/ambient_wind.wav", 0.28f);
        } else {
            m_audio.StopAmbientLoop();
        }
    }
    const bool isSnowSquall =
        (worldView.weatherSquallRemainingSec > 0.0f && worldView.weatherSquallKind == 2u) ||
        (m_mapConfig.id == "arctic_outpost" && weather == engine::renderer::WeatherPreset::OvercastRain);
    const auto activeWeather = (worldView.weatherSquallRemainingSec > 0.0f && worldView.weatherSquallKind == 1u)
        ? engine::renderer::WeatherPreset::DesertSandstorm
        : ((worldView.weatherSquallRemainingSec > 0.0f && worldView.weatherSquallKind != 1u)
            ? engine::renderer::WeatherPreset::OvercastRain
            : weather);
    m_vfx.UpdateWeather(activeWeather, ActiveCamera().Position(), frameDt, isSnowSquall);
    engine::renderer::VfxRenderer::RaycastFn vfxRay = [this](
        const glm::vec3& origin, const glm::vec3& dir, float maxDist, glm::vec3& outPt, glm::vec3& outNrm) {
        const auto& phys = m_isOnline ? m_remoteMatch.Physics() : m_match.Physics();
        const auto hit = phys.Raycast(
            origin, dir, maxDist,
            (1u << engine::physics::Layers::StaticWorld) | (1u << engine::physics::Layers::DynamicProp));
        if (!hit.hit) return false;
        outPt = hit.point;
        outNrm = hit.normal;
        return true;
    };
    m_vfx.Update(frameDt, vfxRay);

    for (auto& msg : m_offlineChatHistory) {
        msg.ageSec += frameDt;
    }
    if (m_localSpeakingTimer > 0.0f) {
        m_localSpeakingTimer = std::max(0.0f, m_localSpeakingTimer - frameDt);
    }
    if (m_openMicTailTimer > 0.0f) {
        m_openMicTailTimer = std::max(0.0f, m_openMicTailTimer - frameDt);
    }
    if (m_isOnline) {
        m_remoteMatch.SetVoiceReceiveSettings(m_profile.voiceChatMode == 0, m_profile.voiceProximityEnabled);
        if (m_remoteMatch.IsConnected() && m_profile.voiceChatMode != 0) {
            if (!m_voiceCaptureInitAttempted) {
                m_voiceCaptureInitAttempted = true;
                m_audio.InitVoiceCapture();
            }
            std::vector<int16_t> capChunk;
            if (m_audio.DrainCapturedVoiceSamples(capChunk) > 0) {
                m_voiceCaptureAccum.insert(m_voiceCaptureAccum.end(), capChunk.begin(), capChunk.end());
                if (m_voiceCaptureAccum.size() > engine::audio::kVoiceFrameSamples * 5u) {
                    const size_t drop = m_voiceCaptureAccum.size() - engine::audio::kVoiceFrameSamples * 5u;
                    m_voiceCaptureAccum.erase(m_voiceCaptureAccum.begin(), m_voiceCaptureAccum.begin() + drop);
                }
            }

            const auto pttSquadSc = static_cast<SDL_Scancode>(
                m_actionMapper.BoundScancode(engine::input::BindableAction::PushToTalk));
            const auto pttProxSc = static_cast<SDL_Scancode>(
                m_actionMapper.BoundScancode(engine::input::BindableAction::PushToTalkProx));
            const bool squadHeld = !m_chatInputOpen && pttSquadSc > 0 && input.IsKeyDown(pttSquadSc);
            const bool proxHeld = !m_chatInputOpen && m_profile.voiceProximityEnabled && pttProxSc > 0 && input.IsKeyDown(pttProxSc);
            const bool openMic = (m_profile.voiceChatMode == 2);

            while (m_voiceCaptureAccum.size() >= engine::audio::kVoiceFrameSamples) {
                const float rms = engine::audio::VoiceCodec::ComputeRmsLevel(
                    m_voiceCaptureAccum.data(), engine::audio::kVoiceFrameSamples);
                if (openMic && rms >= m_profile.micGateThreshold) {
                    m_openMicTailTimer = 0.32f;
                }
                const bool shouldTx = proxHeld || squadHeld || (openMic && m_openMicTailTimer > 0.0f);
                if (shouldTx) {
                    const auto scope = proxHeld
                        ? engine::networking::VoiceScope::Proximity
                        : engine::networking::VoiceScope::Squad;
                    m_remoteMatch.SendVoiceFrame(scope, m_voiceCaptureAccum.data(), engine::audio::kVoiceFrameSamples);
                    m_localSpeakingTimer = 0.25f;
                    m_localSpeakingScope = scope;
                    m_localMicRms = rms;
                }
                m_voiceCaptureAccum.erase(
                    m_voiceCaptureAccum.begin(),
                    m_voiceCaptureAccum.begin() + static_cast<ptrdiff_t>(engine::audio::kVoiceFrameSamples));
            }
        } else {
            m_voiceCaptureAccum.clear();
        }
        m_audio.UpdateVoicePlayback(frameDt);
    }

    {
        const bool isAds = worldView.local.valid && worldView.local.isAds;
        const bool isReloading = worldView.local.valid && worldView.local.isReloading;
        const float reloadProgress = worldView.local.valid ? worldView.local.reloadProgress : 0.0f;
        const bool isSprinting = activeController ? activeController->IsSprinting() : false;
        const float planarSpeed = activeController ? activeController->PlanarSpeed() : 0.0f;
        const bool isGrounded = activeController ? activeController->IsGrounded() : false;
        const std::string wepKey = (worldView.local.valid && !worldView.local.weaponId.empty())
            ? worldView.local.weaponId
            : m_matchSettings.startingWeaponId;
        m_viewmodel.SetCamoTint(gameplay::progression::ResolveWeaponCamoTint(m_profile.equippedCamoId));
        m_viewmodel.SetCamoTexture(gameplay::progression::ResolveWeaponCamoTexture(m_profile.equippedCamoId));
        m_viewmodel.SetCookedGrenadeState(
            worldView.local.valid && worldView.local.isCookingGrenade,
            worldView.local.valid ? worldView.local.grenadeCookRatio : 0.0f);
        m_viewmodel.Update(
            frameDt, isAds, isReloading, reloadProgress, isSprinting, planarSpeed, isGrounded,
            wepKey, input, m_cameraRig.LeanAlpha(), m_cameraRig.IsHoldingBreath());
    }

    if (!m_isOnline && m_match.IsFiringRange()) {
        const auto& fr = worldView.firingRange;
        if (fr.drillRunning) {
            m_drillResultRecorded = false;
        } else if (fr.drillCompleted && !m_drillResultRecorded) {
            m_drillResultRecorded = true;
            static constexpr const char* kKeys[4] = {"free", "flick_30s", "strafe_30s", "precision_45s"};
            const std::string key = kKeys[std::min<uint8_t>(fr.drillMode, 3u)];
            auto& best = m_profile.rangeDrillBestScores[key];
            if (fr.drillScore > best) {
                best = fr.drillScore;
            }
            gameplay::progression::LocalProfileStore::Save(m_profile);
        }
    }

    if (snap.phase == gameplay::game_modes::MatchPhase::Finished) {
        const bool wasRecorded = m_matchStatsRecorded;
        if (!m_isOnline) {
            RecordCompletedMatchStats(snap);
        } else if (!m_matchStatsRecorded) {
            m_matchStatsRecorded = true;
            m_backend.RefreshAllOnlineData();
        }
        if (!wasRecorded && m_matchStatsRecorded) {
            bool localWon = false;
            if (localActorSnap) {
                localWon = snap.teamBased
                    ? (snap.winningTeam >= 0 && static_cast<uint32_t>(snap.winningTeam) == localActorSnap->teamId)
                    : (snap.winnerActorId == localActorSnap->actorId);
            }
            m_audio.Play2D(
                localWon ? "audio/vo/vo_you_win.wav" : "audio/vo/vo_you_lose.wav",
                engine::audio::AudioBus::UI, 0.78f);
        }
        m_uiScreen = UiScreen::MatchSummary;
        if (window) SDL_SetWindowRelativeMouseMode(window, false);
    }
}


} // namespace game
