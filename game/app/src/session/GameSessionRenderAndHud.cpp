#include "GameSession.hpp"

#include "engine/assets/GltfLoader.hpp"
#include "engine/core/Config.hpp"
#include "engine/core/Localization.hpp"
#include "engine/core/Log.hpp"
#include "engine/core/Vfs.hpp"
#include "engine/networking/ENetTransport.hpp"
#include "engine/physics/PhysicsLayers.hpp"
#include "scene/ActorRenderer.hpp"
#include "scene/WorldPropRenderer.hpp"
#include "ui/widgets/UiTheme.hpp"

#include <SDL3/SDL_mouse.h>
#include <SDL3/SDL_scancode.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <glm/gtc/matrix_transform.hpp>
#include <imgui.h>
#include <nlohmann/json.hpp>

namespace game {

void GameSession::Render(engine::renderer::Renderer& renderer) {
    if (!m_mapConfig.lighting.envHdri.empty() && m_appliedEnvHdri != m_mapConfig.lighting.envHdri) {
        renderer.SetEnvironmentTexture(m_mapConfig.lighting.envHdri);
        m_appliedEnvHdri = m_mapConfig.lighting.envHdri;
    }
    renderer.SetElapsedTime(m_menuOrbitTime);
    const bool thermalActive = !m_freeFlyMode && m_uiScreen == UiScreen::InGame && m_cameraRig.IsThermalEnabled();
    renderer.SetThermalVision(thermalActive);
    renderer.SetSsaoEnabled(m_profile.ssaoEnabled);
    renderer.SetWeatherPreset(static_cast<engine::renderer::WeatherPreset>(
        std::min<uint8_t>(3, m_profile.preferredWeather)));
    const bool hasTacLightAttach = (m_matchSettings.attachments.laserId == "laser_flashlight");
    renderer.SetFlashlight(
        m_flashlightEnabled && !m_freeFlyMode && m_uiScreen == UiScreen::InGame,
        ActiveCamera().Position() + ActiveCamera().Forward() * 0.35f,
        ActiveCamera().Forward(),
        hasTacLightAttach ? 4.8f : 3.4f,
        hasTacLightAttach ? 0.82f : 0.86f);

    gameplay::game_modes::MatchSnapshot snap;
    gameplay::game_modes::MatchWorldView worldView;
    const bool inTheater = (m_uiScreen == UiScreen::Theater && m_theaterClip.IsValid());
    const bool inMapEditor = (m_uiScreen == UiScreen::MapEditor);
    if (inTheater) {
        uint32_t focusId = 0;
        if (!m_theaterClip.actors.empty()) {
            const size_t idx = std::min(m_theaterFocusActorIdx, m_theaterClip.actors.size() - 1);
            focusId = m_theaterClip.actors[idx].actorId;
        }
        snap = m_theaterClip.SampleAtTimeSec(m_theaterTimeSec, focusId);
    } else if (!inMapEditor) {
        if (!m_frameCacheValid) {
            m_cachedSnap = ActiveAuthority().BuildSnapshot();
            m_cachedWorldView = ActiveAuthority().BuildWorldView();
        }
        snap = std::move(m_cachedSnap);
        worldView = std::move(m_cachedWorldView);
        m_frameCacheValid = false;
    }
    const gameplay::game_modes::ActorSnapshot* localSnap = nullptr;
    for (const auto& a : snap.actors) {
        if (a.isLocalPlayer) {
            localSnap = &a;
            break;
        }
    }

    {
        engine::renderer::ScreenPostEffects postFx;
        postFx.vignette = (m_uiScreen == UiScreen::InGame)
            ? (m_viewmodel.AdsBlend() * 0.16f + 0.18f)
            : 0.26f;
        if (m_uiScreen == UiScreen::InGame && localSnap && localSnap->alive) {
            postFx.damageFlash = std::clamp(localSnap->recentDamageTimer / 0.45f, 0.0f, 1.0f);
            postFx.stunWhiteout = std::clamp(worldView.local.flashAlpha, 0.0f, 1.0f);
            if (localSnap->health < 42.0f) {
                postFx.lowHealthDesat = std::clamp((42.0f - localSnap->health) / 36.0f, 0.0f, 1.0f);
            }
        }
        renderer.SetScreenEffects(postFx);
    }

    renderer.ClearDynamicLights();
    const auto dynL = m_vfx.ComputeDominantLight();
    renderer.SetDynamicLight(dynL.active, dynL.position, dynL.color, dynL.intensity, dynL.radius);
    for (const auto& actor : snap.actors) {
        if (actor.alive && actor.isFiring) {
            renderer.AddDynamicLight(actor.position + glm::vec3(0.0f, 1.35f, 0.0f), glm::vec3(1.0f, 0.74f, 0.36f), 2.2f, 6.5f);
        }
    }
    if (worldView.weatherSquallRemainingSec > 0.0f) {
        renderer.SetWeatherPreset(
            worldView.weatherSquallKind == 1u
                ? engine::renderer::WeatherPreset::DesertSandstorm
                : engine::renderer::WeatherPreset::OvercastRain);
    }
    auto frameLight = m_mapLight;
    if (worldView.blackoutRemainingSec > 0.0f) {
        frameLight.intensity *= 0.14f;
        frameLight.ambientColor *= 0.20f;
    }
    renderer.BeginFrame(ActiveCamera(), frameLight);
    renderer.DrawModel(m_arenaModel, glm::mat4(1.0f));
    scene::WorldPropRenderer::RenderMapProps(renderer, m_assets, m_mapConfig, inMapEditor);

    if (inMapEditor) {
        for (const auto& sp : m_mapConfig.spawnPoints) {
            const glm::vec4 sCol = (sp.team == 0u) ? glm::vec4(0.24f, 0.62f, 1.0f, 1.0f) : glm::vec4(1.0f, 0.30f, 0.26f, 1.0f);
            m_vfx.DrawObjectiveBeacon(renderer, sp.position, 0.65f, sCol, m_menuOrbitTime);
        }
        for (const auto& obj : m_mapConfig.objectives) {
            m_vfx.DrawObjectiveBeacon(renderer, obj.position, obj.radius, glm::vec4(0.98f, 0.72f, 0.22f, 1.0f), m_menuOrbitTime);
        }
        if (m_editorHoveredPropIdx >= 0 &&
            static_cast<size_t>(m_editorHoveredPropIdx) < m_mapConfig.customProps.size()) {
            const auto& hp = m_mapConfig.customProps[static_cast<size_t>(m_editorHoveredPropIdx)];
            m_vfx.DrawObjectiveBeacon(
                renderer,
                hp.position,
                std::max(0.65f, std::max(hp.halfExtents.x, hp.halfExtents.z) * hp.scale * 1.15f),
                glm::vec4(1.0f, 0.34f, 0.28f, 1.0f),
                m_menuOrbitTime * 2.2f);
        }
        if (m_editorCursorHit) {
            if (m_editorPalette <= 14) {
                engine::scene::CustomPropPlacement ghost;
                ghost.position = m_editorCursorPos;
                ghost.yawDeg = m_editorPlaceYawDeg;
                ghost.scale = m_editorPlaceScale;
                static constexpr const char* kPaletteTypes[15] = {
                    "barrier", "crate", "cargo_blue", "cargo_red", "fence",
                    "chainlink_fence", "metal_rack", "planter_box", "shrub_hedge",
                    "barrel_explosive", "propane_tank", "fire_extinguisher",
                    "generator", "security_camera", "streetlight"
                };
                ghost.propType = kPaletteTypes[std::clamp(m_editorPalette, 0, 14)];
                scene::WorldPropRenderer::RenderCustomProp(
                    renderer, m_assets, ghost, glm::vec4(0.32f, 0.96f, 0.84f, 1.0f), 0.52f);
                m_vfx.DrawObjectiveBeacon(renderer, m_editorCursorPos, 0.65f * m_editorPlaceScale, glm::vec4(0.32f, 0.96f, 0.84f, 0.8f), m_menuOrbitTime);
            } else {
                const glm::vec4 pCol = (m_editorPalette == 15)
                    ? glm::vec4(0.24f, 0.70f, 1.0f, 1.0f)
                    : ((m_editorPalette == 16) ? glm::vec4(1.0f, 0.34f, 0.30f, 1.0f) : glm::vec4(0.98f, 0.78f, 0.24f, 1.0f));
                m_vfx.DrawObjectiveBeacon(
                    renderer, m_editorCursorPos, (m_editorPalette == 17) ? 4.0f * m_editorPlaceScale : 0.75f, pCol, m_menuOrbitTime);
            }
        }
    } else {
        const bool localAlive = (localSnap != nullptr) && localSnap->alive;
        (void)localAlive;
    }

    const glm::vec4 localCamoTint = gameplay::progression::ResolveWeaponCamoTint(m_profile.equippedCamoId);
    const std::string localCamoTex = gameplay::progression::ResolveWeaponCamoTexture(m_profile.equippedCamoId);
    const auto actorPerspective = inTheater
        ? (m_theaterCamMode == 1 ? gameplay::player::CameraPerspective::FirstPerson
                                 : gameplay::player::CameraPerspective::ThirdPerson)
        : m_cameraRig.Perspective();
    const bool actorFreeFly = inTheater ? (m_theaterCamMode != 1) : m_freeFlyMode;
    scene::ActorRenderer::RenderThirdPersonActors(
        renderer, m_vfx, m_assets, m_viewmodel, snap, ActiveCamera(),
        actorPerspective, actorFreeFly, thermalActive, localCamoTint, localCamoTex, m_menuOrbitTime);

    if (!inTheater && !inMapEditor) {
        scene::WorldPropRenderer::RenderMatchEntities(renderer, m_vfx, m_assets, worldView, snap, m_menuOrbitTime);
    }
    m_vfx.Render(renderer);

    if (!inMapEditor &&
        !m_freeFlyMode &&
        m_uiScreen == UiScreen::InGame &&
        !IsScopeOverlayActive() &&
        m_cameraRig.Perspective() == gameplay::player::CameraPerspective::FirstPerson &&
        localSnap != nullptr && localSnap->alive) {
        auto cat = gameplay::weapons::WeaponCategory::AssaultRifle;
        std::string wepModelPath;
        if (worldView.local.valid && !worldView.local.weaponModelPath.empty()) {
            cat = worldView.local.weaponCategory;
            wepModelPath = worldView.local.weaponModelPath;
        } else if (const auto* def = m_weaponDb.Find(m_matchSettings.startingWeaponId)) {
            cat = def->category;
            wepModelPath = def->modelPath;
        }
        std::string opticModelPath;
        std::string barrelModelPath;
        std::string magModelPath;
        std::string gripModelPath;
        std::string laserModelPath;
        if (const auto* opt = m_attachmentDb.Find(m_matchSettings.attachments.opticId)) opticModelPath = opt->modelPath;
        if (const auto* brl = m_attachmentDb.Find(m_matchSettings.attachments.barrelId)) barrelModelPath = brl->modelPath;
        if (const auto* mag = m_attachmentDb.Find(m_matchSettings.attachments.magazineId)) magModelPath = mag->modelPath;
        if (const auto* grp = m_attachmentDb.Find(m_matchSettings.attachments.gripId)) gripModelPath = grp->modelPath;
        if (const auto* las = m_attachmentDb.Find(m_matchSettings.attachments.laserId)) laserModelPath = las->modelPath;
        std::string throwablePath;
        if (worldView.local.valid) {
            switch (worldView.local.selectedThrowable) {
            case 1: throwablePath = "models/weapons/grenade_smoke.glb"; break;
            case 2: throwablePath = "models/weapons/grenade_flash.glb"; break;
            case 3: throwablePath = "models/weapons/grenade_thermite.glb"; break;
            default: throwablePath = "models/weapons/grenade_frag.glb"; break;
            }
        }
        const bool isAkimbo = worldView.local.valid
            ? (worldView.local.weaponId == "pistol_akimbo")
            : (m_matchSettings.startingWeaponId == "pistol_akimbo");
        m_viewmodel.Render(renderer, ActiveCamera(), cat, wepModelPath, opticModelPath, barrelModelPath, false, throwablePath, magModelPath, gripModelPath, laserModelPath, isAkimbo);
        renderer.ResumeViewmodelPass();
        m_vfx.RenderViewmodelFlashes(renderer);
        renderer.EndViewmodelPass();
    }

}

void GameSession::RenderPreviewScene(engine::renderer::Renderer& renderer) {
    // Called after the menus so hover-driven preview IDs reflect the current frame.
    const bool autoOrbit = !m_armoryPreview.manualOrbitActive;
    const float yawDeg = m_armoryPreview.yawOffsetDeg;
    const float pitchDeg = m_armoryPreview.pitchOffsetDeg;
    const float zoomScale = m_armoryPreview.zoomScale;

    if (m_uiScreen == UiScreen::OfflineSetup) {
        scene::ActorRenderer::RenderMapShowcase(
            renderer, m_assets, m_arenaModel, m_mapConfig, m_menuOrbitTime,
            m_mapPreview.yawOffsetDeg, m_mapPreview.pitchOffsetDeg,
            m_mapPreview.zoomScale, !m_mapPreview.manualOrbitActive);
    } else if (m_uiScreen == UiScreen::BuyMenu && m_storeTab == StoreTab::Operators) {
        scene::ActorRenderer::RenderOperatorShowcase(
            renderer, m_assets, m_previewOperatorId, m_matchSettings.operatorSkinIndex,
            m_menuOrbitTime, yawDeg, pitchDeg, zoomScale, autoOrbit);
    } else if (m_uiScreen == UiScreen::BuyMenu &&
               (m_storeTab == StoreTab::Throwables || m_storeTab == StoreTab::Gear)) {
        scene::ActorRenderer::RenderItemShowcase(
            renderer, m_assets, m_previewItemId,
            m_menuOrbitTime, yawDeg, pitchDeg, zoomScale, autoOrbit);
    } else {
        std::string prevId = m_matchSettings.startingWeaponId;
        if (m_uiScreen != UiScreen::InGame && !m_previewWeaponId.empty()) {
            prevId = m_previewWeaponId;
        } else if (m_uiScreen == UiScreen::InGame) {
            const auto wvPrev = ActiveAuthority().BuildWorldView();
            if (wvPrev.local.valid && !wvPrev.local.weaponId.empty()) {
                prevId = wvPrev.local.weaponId;
            }
        }

        const auto& activeAtt = (m_uiScreen == UiScreen::BuyMenu && m_armoryPreview.hasHoveredAttachments)
            ? m_armoryPreview.hoveredAttachments
            : m_matchSettings.attachments;
        const std::string& activeCamoId = (m_uiScreen == UiScreen::BuyMenu && !m_armoryPreview.hoveredCamoId.empty())
            ? m_armoryPreview.hoveredCamoId
            : m_profile.equippedCamoId;
        const glm::vec4 localCamoTint = gameplay::progression::ResolveWeaponCamoTint(activeCamoId);
        const std::string localCamoTex = gameplay::progression::ResolveWeaponCamoTexture(activeCamoId);
        const auto* previewDef = m_weaponDb.Find(prevId);
        if (m_uiScreen == UiScreen::BuyMenu && m_previewGameView && previewDef) {
            std::string opticPath;
            std::string barrelPath;
            std::string magPath;
            std::string gripPath;
            std::string laserPath;
            if (const auto* opt = m_attachmentDb.Find(activeAtt.opticId)) opticPath = opt->modelPath;
            if (const auto* brl = m_attachmentDb.Find(activeAtt.barrelId)) barrelPath = brl->modelPath;
            if (const auto* mag = m_attachmentDb.Find(activeAtt.magazineId)) magPath = mag->modelPath;
            if (const auto* grp = m_attachmentDb.Find(activeAtt.gripId)) gripPath = grp->modelPath;
            if (const auto* las = m_attachmentDb.Find(activeAtt.laserId)) laserPath = las->modelPath;
            m_viewmodel.SetCamoTint(localCamoTint);
            m_viewmodel.SetCamoTexture(localCamoTex);
            m_viewmodel.RenderGameViewPreview(
                renderer, previewDef->category, previewDef->modelPath, opticPath, barrelPath, magPath, gripPath, laserPath, prevId == "pistol_akimbo");
        } else {
            scene::ActorRenderer::RenderWeaponShowcase(
                renderer, m_viewmodel, m_weaponDb, m_attachmentDb,
                prevId, activeAtt, localCamoTint, localCamoTex,
                m_menuOrbitTime, yawDeg, pitchDeg, zoomScale, autoOrbit);
        }
    }
}

void GameSession::RenderHud(
    float smoothedFps,
    float frameDt,
    const char* backendName,
    SDL_Window* window,
    engine::renderer::Renderer* renderer) {
    if (renderer && (!m_qualityAppliedOnce ||
            static_cast<uint8_t>(renderer->QualitySettings().preset) != m_profile.graphicsPreset)) {
        m_qualityAppliedOnce = true;
        const auto presetEnum = static_cast<engine::renderer::GraphicsQualityPreset>(
            std::min<uint8_t>(3, m_profile.graphicsPreset));
        renderer->ApplyQualitySettings(m_graphicsCatalog.GetPreset(presetEnum));
        renderer->SetSsaoEnabled(m_profile.ssaoEnabled);
        renderer->SetVsync(m_profile.vsync);
    }
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    m_mobileInput.SetAdsToggleMode(m_profile.touchAdsToggle);
    m_mobileInput.UpdateLayout(vp->Size.x, vp->Size.y, m_profile.touchButtonScale);

    gameplay::game_modes::MatchSnapshot snap;
    gameplay::game_modes::MatchWorldView worldView;
    const bool inTheater = (m_uiScreen == UiScreen::Theater && m_theaterClip.IsValid());
    const bool inMapEditor = (m_uiScreen == UiScreen::MapEditor);
    if (inTheater) {
        uint32_t focusId = 0;
        if (!m_theaterClip.actors.empty()) {
            const size_t idx = std::min(m_theaterFocusActorIdx, m_theaterClip.actors.size() - 1);
            focusId = m_theaterClip.actors[idx].actorId;
        }
        snap = m_theaterClip.SampleAtTimeSec(m_theaterTimeSec, focusId);
    } else if (!inMapEditor) {
        if (!m_frameCacheValid) {
            m_cachedSnap = ActiveAuthority().BuildSnapshot();
            m_cachedWorldView = ActiveAuthority().BuildWorldView();
        }
        snap = std::move(m_cachedSnap);
        worldView = std::move(m_cachedWorldView);
        m_frameCacheValid = false;
    }
    m_armoryPreview.hasHoveredAttachments = false;
    m_armoryPreview.hoveredCamoId.clear();
    SessionUiContext ctx{
        m_uiScreen,
        m_returnScreen,
        m_storeTab,
        m_setupTab,
        m_careerTab,
        m_settingsTab,
        m_storeCategoryFilter,
        m_profile,
        m_lastMatchRewards,
        m_matchSettings,
        m_mapConfig,
        m_mapMinimapRects,
        m_allArenaPreviewRects,
        m_weaponDb,
        m_attachmentDb,
        m_throwableDb,
        m_operatorDb,
        m_arenaCatalog,
        m_modeDb,
        m_mutatorDb,
        m_graphicsCatalog,
        m_audio,
        m_actionMapper,
        m_mobileInput,
        m_cameraRig,
        m_match,
        m_remoteMatch,
        worldView,
        m_isOnline,
        m_freeFlyMode,
        IsScopeOverlayActive(),
        m_scoreboardHeld,
        m_openedMenuFromTitle,
        m_killcamRemainingSec,
        m_killcamKillerName,
        m_spectatingActive,
        m_spectatingName,
        m_quickWheelOpen,
        m_quickWheelSector,
        m_chatInputOpen,
        m_chatFocusRequested,
        m_chatComposeChannel,
        m_chatInputBuf,
        sizeof(m_chatInputBuf),
        m_isOnline ? m_remoteMatch.ChatHistory() : m_offlineChatHistory,
        m_localSpeakingTimer > 0.0f,
        m_localSpeakingScope,
        m_localMicRms,
        m_serverHostBuf,
        sizeof(m_serverHostBuf),
        m_serverPort,
        window,
        renderer,
        ActiveCamera(),
        m_previewWeaponId,
        m_previewOperatorId,
        m_previewItemId,
        m_previewGameView,
        m_storeFeedback,
        m_armoryPreview,
        m_mapPreview,
        m_lanScanner,
        m_backend,
        m_backendUrlBuf,
        sizeof(m_backendUrlBuf),
        [this]() {
            gameplay::progression::LocalProfileStore::Save(m_profile);
            m_uiScreen = UiScreen::InGame;
            m_requestMouseCapture = !m_mobileInput.TouchControlsEnabled();
        },
        [this]() {
            FlushUnfinishedMatchStats();
            m_match.RequestRestart();
            m_matchStatsRecorded = false;
            m_killcamActive = false;
            m_killcamRemainingSec = 0.0f;
            m_killcamSkipped = false;
            m_spectatingActive = false;
            m_vfx.Clear();
            m_uiScreen = UiScreen::InGame;
            m_requestMouseCapture = !m_mobileInput.TouchControlsEnabled();
        },
        [this]() {
            gameplay::progression::LocalProfileStore::Save(m_profile);
            StartNewMatch();
        },
        [this]() {
            gameplay::progression::LocalProfileStore::Save(m_profile);
            StartFiringRange();
        },
        [this](const std::string& path) {
            m_mapPreview = ArmoryPreviewState{};
            if (LoadSelectedMap(path) && !m_isOnline && m_mapCpuModel) {
                const auto* modeDef = m_modeDb.Find(m_matchSettings.modeId);
                if (!modeDef && !m_modeDb.All().empty()) modeDef = &m_modeDb.All().front();
                if (modeDef) {
                    m_match.Init(m_matchSettings, m_mapConfig, *m_mapCpuModel, *modeDef, m_weaponDb, &m_attachmentDb);
                }
            }
        },
        [this](const std::string& host, uint16_t port) { ConnectToServer(host, port); },
        [this, window]() { EnterTitleScreen(window); },
        [this]() {
            gameplay::progression::LocalProfileStore::Save(m_profile);
            m_requestQuit = true;
        },
        [this, window](engine::networking::ChatChannel ch, const std::string& rawText) {
            std::string trimmed = rawText;
            while (!trimmed.empty() && trimmed.front() == ' ') trimmed.erase(trimmed.begin());
            while (!trimmed.empty() && trimmed.back() == ' ') trimmed.pop_back();
            if (!trimmed.empty()) {
                if (m_isOnline) {
                    m_remoteMatch.SendChatMessage(ch, trimmed);
                } else {
                    if (m_offlineChatHistory.size() >= 40) {
                        m_offlineChatHistory.erase(m_offlineChatHistory.begin());
                    }
                    m_offlineChatHistory.push_back(gameplay::game_modes::CommChatEntry{
                        1u, 0u, ch, m_profile.playerName, trimmed, 0.0f, true
                    });
                }
            }
            CloseChatInput(window);
        },
        [this, window]() {
            CloseChatInput(window);
        },
        TheaterUiState{
            m_lastMatchReplay.IsValid(),
            m_theaterPlaying,
            m_theaterTimeSec,
            m_theaterClip.durationSec,
            m_theaterSpeed,
            m_theaterCamMode,
            m_theaterFocusActorIdx,
            m_theaterClip.actors.size(),
            (!m_theaterClip.actors.empty() && m_theaterFocusActorIdx < m_theaterClip.actors.size())
                ? m_theaterClip.actors[m_theaterFocusActorIdx].displayName
                : std::string{},
            m_theaterClip.mapName,
            m_theaterClip.modeId,
            m_theaterStatusMsg,
            &m_theaterClip.events,
            &m_theaterSavedList,
            [this]() { RefreshTheaterReplays(); },
            [this](const std::string& p) { StartTheaterPlaybackFromFile(p, m_uiScreen); },
            [this]() { StartTheaterPlaybackFromClip(m_lastMatchReplay, m_uiScreen); },
            [this]() { m_uiScreen = m_theaterReturnScreen; },
            [this](size_t idx) { m_theaterFocusActorIdx = idx; },
            [this](float sec) {
                m_theaterTimeSec = std::clamp(sec, 0.0f, std::max(0.0f, m_theaterClip.durationSec));
            },
            [this](bool play) { m_theaterPlaying = play; },
            [this](float spd) { m_theaterSpeed = spd; },
            [this](int cam) {
                m_theaterCamMode = std::clamp(cam, 0, 2);
                if (m_theaterCamMode == 2 && !m_theaterClip.actors.empty()) {
                    const size_t idx = std::min(m_theaterFocusActorIdx, m_theaterClip.actors.size() - 1);
                    const auto snapNow = m_theaterClip.SampleAtTimeSec(m_theaterTimeSec, m_theaterClip.actors[idx].actorId);
                    if (!snapNow.actors.empty()) {
                        m_theaterCamera.SetPosition(snapNow.actors[0].position + glm::vec3(0.0f, 4.0f, 6.0f));
                        m_theaterCamera.LookAt(snapNow.actors[0].position + glm::vec3(0.0f, 1.2f, 0.0f));
                    }
                }
            },
            m_lastMatchReplay.IsValid() && m_lastMatchPotg.valid,
            m_lastMatchPotg.valid
                ? (m_lastMatchPotg.playerName + " (" + m_lastMatchPotg.weaponName + ") · " +
                   std::to_string(m_lastMatchPotg.multiKills) + "x")
                : std::string{},
            [this]() {
                if (!m_lastMatchReplay.IsValid() || !m_lastMatchPotg.valid) return;
                if (StartTheaterPlaybackFromClip(m_lastMatchReplay, m_uiScreen)) {
                    m_theaterTimeSec = std::clamp(m_lastMatchPotg.startSec, 0.0f, std::max(0.0f, m_theaterClip.durationSec));
                    m_theaterCamMode = 1; // Focus killer POV for Play of the Game
                    m_theaterSpeed = 1.0f;
                    for (size_t i = 0; i < m_theaterClip.actors.size(); ++i) {
                        if (m_theaterClip.actors[i].actorId == m_lastMatchPotg.actorId) {
                            m_theaterFocusActorIdx = i;
                            break;
                        }
                    }
                }
            }
        },
        MapEditorUiState{
            m_editorPalette,
            m_editorPlaceYawDeg,
            m_editorPlaceScale,
            m_editorCursorHit,
            m_editorCursorPos,
            m_mapConfig.customProps.size(),
            m_mapConfig.spawnPoints.size(),
            m_mapConfig.objectives.size(),
            m_editorGridSnapMeters,
            m_editorHeightOffset,
            m_editorCategoryFilter,
            m_editorHoveredPropIdx,
            m_editorHoveredPropLabel,
            m_editorStatusMsg,
            m_editorSavedPath,
            [this]() { StartMapEditor(m_uiScreen); },
            [this](int idx) { m_editorPalette = std::clamp(idx, 0, 17); },
            [this](float yaw) { m_editorPlaceYawDeg = yaw; },
            [this](float sc) { m_editorPlaceScale = std::clamp(sc, 0.5f, 2.0f); },
            [this](float snap) { m_editorGridSnapMeters = std::clamp(snap, 0.0f, 2.0f); },
            [this](float h) { m_editorHeightOffset = std::clamp(h, -2.0f, 6.0f); },
            [this](int cat) { m_editorCategoryFilter = std::clamp(cat, 0, 4); },
            [this]() { PlaceEditorItemAtCursor(); },
            [this]() { DeleteAimedEditorItem(); },
            [this]() { UndoEditorItem(); },
            [this]() {
                m_mapConfig.customProps.clear();
                m_editorUndoStack.clear();
                m_editorHoveredPropIdx = -1;
                m_editorHoveredPropLabel.clear();
                RebuildEditorPhysics();
                m_editorStatusMsg = "Cleared all custom props";
            },
            [this]() { SaveEditedMap(); },
            [this]() {
                m_editorPhysics.Shutdown();
                StartNewMatch();
            },
            [this]() { RebuildEditorNavMesh(); },
            [this](const std::string& path) { SwitchEditorMap(path); },
            [this]() {
                m_editorPhysics.Shutdown();
                m_uiScreen = m_editorReturnScreen;
            }
        },
        [this](uint8_t drillMode) {
            ActiveAuthority().StartFiringRangeDrill(drillMode);
        }
    };

    if (m_uiScreen == UiScreen::InGame) {
        m_hud.RenderInGame(ctx, snap, smoothedFps, backendName);
    } else {
        m_menus.RenderScreen(ctx, m_hud, snap, frameDt, backendName);
    }

    // Only render the offscreen studio preview viewport when a UI screen displaying
    // it is active, saving an entire extra 3D PBR scene pass every gameplay/menu frame.
    const bool needsPreviewRender =
        (m_uiScreen == UiScreen::BuyMenu) ||
        (m_uiScreen == UiScreen::OfflineSetup && m_setupTab == SetupTab::Arena);
    if (renderer && needsPreviewRender) {
        RenderPreviewScene(*renderer);
    }
}

} // namespace game
