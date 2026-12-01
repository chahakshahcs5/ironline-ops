#include "GameSession.hpp"

#include "engine/assets/GltfLoader.hpp"
#include "engine/core/Config.hpp"
#include "engine/core/Localization.hpp"
#include "engine/core/Log.hpp"
#include "engine/core/Vfs.hpp"
#include "engine/networking/ENetTransport.hpp"
#include "engine/physics/PhysicsLayers.hpp"
#include "gameplay/ai/NavMesh.hpp"
#include "gameplay/progression/CareerCatalog.hpp"
#include "scene/ActorRenderer.hpp"
#include "scene/WorldPropRenderer.hpp"
#include "ui/widgets/UiTheme.hpp"

#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_keyboard.h>
#include <SDL3/SDL_mouse.h>
#include <SDL3/SDL_scancode.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <glm/gtc/matrix_transform.hpp>
#include <imgui.h>
#include <nlohmann/json.hpp>

namespace game {

void GameSession::EnterTitleScreen(SDL_Window* window) {
    CloseChatInput(window);
    FlushUnfinishedMatchStats();
    if (!m_savedPreRangeModeId.empty()) {
        m_matchSettings.modeId = m_savedPreRangeModeId;
        m_matchSettings.botCount = m_savedPreRangeBotCount;
        m_savedPreRangeModeId.clear();
    }
    m_uiScreen = UiScreen::TitleScreen;
    m_returnScreen = UiScreen::TitleScreen;
    m_openedMenuFromTitle = true;
    m_requestMouseCapture = false;
    m_mobileInput.ClearHeldTouchStates();
    m_menuCamera.SetPerspective(58.0f, 0.05f, 500.0f);
    if (window) {
        SDL_SetWindowRelativeMouseMode(window, false);
    }
}

void GameSession::OpenBuyMenu(SDL_Window* window) {
    m_returnScreen = UiScreen::InGame;
    m_storeTab = StoreTab::Weapons;
    m_storeFeedback.clear();
    m_armoryPreview = ArmoryPreviewState{};
    if (m_previewWeaponId.empty()) m_previewWeaponId = m_matchSettings.startingWeaponId;
    m_uiScreen = UiScreen::BuyMenu;
    m_requestMouseCapture = false;
    m_mobileInput.ClearHeldTouchStates();
    if (window) SDL_SetWindowRelativeMouseMode(window, false);
}

void GameSession::OpenArsenalMenu(SDL_Window* window) {
    m_returnScreen = UiScreen::InGame;
    m_storeTab = StoreTab::Gunsmith;
    m_storeFeedback.clear();
    m_armoryPreview = ArmoryPreviewState{};
    if (m_previewWeaponId.empty()) m_previewWeaponId = m_matchSettings.startingWeaponId;
    m_uiScreen = UiScreen::BuyMenu;
    m_requestMouseCapture = false;
    m_mobileInput.ClearHeldTouchStates();
    if (window) SDL_SetWindowRelativeMouseMode(window, false);
}

void GameSession::OpenMatchSetupMenu(SDL_Window* window) {
    m_returnScreen = UiScreen::TitleScreen;
    m_setupTab = SetupTab::Arena;
    m_uiScreen = UiScreen::OfflineSetup;
    m_requestMouseCapture = false;
    m_mobileInput.ClearHeldTouchStates();
    if (window) SDL_SetWindowRelativeMouseMode(window, false);
}

void GameSession::ForceWeapon(const std::string& weaponId) {
    if (weaponId.empty()) return;
    m_matchSettings.startingWeaponId = weaponId;
    m_previewWeaponId = weaponId;
    if (!m_isOnline) m_match.SetLocalWeapon(weaponId);
    else m_remoteMatch.SendSetWeapon(weaponId);
}

void GameSession::ForceFirstPerson() {
    m_cameraRig.SetPerspective(gameplay::player::CameraPerspective::FirstPerson);
}

void GameSession::ForceThirdPerson() {
    m_cameraRig.SetPerspective(gameplay::player::CameraPerspective::ThirdPerson);
}

void GameSession::TogglePauseMenu(SDL_Window* window) {
    CloseChatInput(window);
    if (m_uiScreen == UiScreen::InGame) {
        m_openedMenuFromTitle = false;
        m_returnScreen = UiScreen::InGame;
        m_uiScreen = UiScreen::PauseMenu;
        m_mobileInput.ClearHeldTouchStates();
        if (window) SDL_SetWindowRelativeMouseMode(window, false);
    } else if (m_uiScreen == UiScreen::OfflineSetup ||
               m_uiScreen == UiScreen::BuyMenu ||
               m_uiScreen == UiScreen::CareerModal ||
               m_uiScreen == UiScreen::SettingsModal) {
        if (m_returnScreen == UiScreen::InGame) {
            m_uiScreen = UiScreen::InGame;
            m_requestMouseCapture = !m_mobileInput.TouchControlsEnabled();
        } else {
            m_uiScreen = m_returnScreen;
        }
    } else if (m_uiScreen == UiScreen::PauseMenu) {
        m_uiScreen = UiScreen::InGame;
        m_openedMenuFromTitle = false;
        m_requestMouseCapture = !m_mobileInput.TouchControlsEnabled();
    } else if (m_uiScreen == UiScreen::Theater) {
        m_uiScreen = m_theaterReturnScreen;
    } else if (m_uiScreen == UiScreen::MapEditor) {
        m_uiScreen = m_editorReturnScreen;
    }
}

void GameSession::CloseChatInput(SDL_Window* window) {
    if (!m_chatInputOpen) return;
    m_chatInputOpen = false;
    m_chatFocusRequested = false;
    std::memset(m_chatInputBuf, 0, sizeof(m_chatInputBuf));
    if (window) {
        SDL_StopTextInput(window);
    }
    if (m_uiScreen == UiScreen::InGame) {
        m_requestMouseCapture = !m_mobileInput.TouchControlsEnabled();
    }
}

bool GameSession::ConsumeMouseCaptureRequest() {
    const bool req = m_requestMouseCapture;
    m_requestMouseCapture = false;
    return req;
}

bool GameSession::ConsumeQuitRequest() {
    const bool req = m_requestQuit;
    m_requestQuit = false;
    return req;
}

bool GameSession::ToggleFreeFlyCamera() {
    m_freeFlyMode = !m_freeFlyMode;
    if (m_freeFlyMode) {
        m_freeFlyCamera.SetPosition(m_cameraRig.RenderCamera().Position());
        m_freeFlyCamera.SetOrientation(
            m_cameraRig.RenderCamera().YawDeg(),
            m_cameraRig.RenderCamera().PitchDeg());
    }
    return m_freeFlyMode;
}

void GameSession::ProcessInputEvent(const SDL_Event& event, SDL_Window* window) {
    m_actionMapper.Gamepad().ProcessEvent(event);
    if (!IsMenuOpen() || event.type == SDL_EVENT_SENSOR_UPDATE) {
        m_mobileInput.ProcessEvent(event);
    } else if (event.type == SDL_EVENT_FINGER_DOWN) {
        engine::input::MobileSensorAndTouch::SetExternalTouchDetected(true);
        if (m_mobileInput.TouchOverride() == -1 && !m_mobileInput.TouchControlsEnabled()) {
            m_mobileInput.SetTouchOverride(-1);
        }
    }

    if (m_actionMapper.Gamepad().ConsumePausePressed() || m_mobileInput.ConsumePausePressed()) {
        TogglePauseMenu(window);
    }
    if (!IsMenuOpen() && m_mobileInput.ConsumeArmoryPressed()) {
        OpenBuyMenu(window);
    }
    if (!IsMenuOpen() && !m_isOnline && m_match.IsFiringRange() &&
        event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat) {
        if (event.key.scancode == SDL_SCANCODE_F6) m_match.StartFiringRangeDrill(1u);
        else if (event.key.scancode == SDL_SCANCODE_F7) m_match.StartFiringRangeDrill(2u);
        else if (event.key.scancode == SDL_SCANCODE_F8) m_match.StartFiringRangeDrill(3u);
    }
}

void GameSession::AccumulateFrameInput(
    const engine::input::InputState& input,
    SDL_Window* window,
    float frameDt) {
    if (!m_freeFlyMode && m_uiScreen == UiScreen::InGame && !m_chatInputOpen) {
        float touchYaw = 0.0f;
        float touchPitch = 0.0f;
        m_mobileInput.ConsumeTouchLookDelta(touchYaw, touchPitch);

        if (m_quickWheelOpen) {
            m_quickWheelVecX += input.MouseDeltaX() + touchYaw * 2.5f;
            m_quickWheelVecY += input.MouseDeltaY() - touchPitch * 2.5f;
            return;
        }

        const SDL_DisplayOrientation orientation = window
            ? SDL_GetCurrentDisplayOrientation(SDL_GetDisplayForWindow(window))
            : SDL_ORIENTATION_UNKNOWN;
        const auto& mapperCfg = m_actionMapper.GetSettings();
        const bool isAds = m_mobileInput.TouchState().adsHeld ||
            input.IsMouseButtonDown(engine::input::MouseButton::Right);

        float gyroYaw = 0.0f;
        float gyroPitch = 0.0f;
        m_mobileInput.SampleGyroDelta(
            std::clamp(frameDt, 0.001f, 0.1f),
            orientation,
            mapperCfg.gyroEnabled,
            mapperCfg.gyroAdsOnly,
            isAds,
            gyroYaw,
            gyroPitch);

        m_actionMapper.AccumulateFrameLook(input, gyroYaw, gyroPitch, touchYaw, touchPitch);
    }
}

void GameSession::RecordCompletedMatchStats(const gameplay::game_modes::MatchSnapshot& snap) {
    if (m_matchStatsRecorded) return;
    m_matchStatsRecorded = true;

    if (!m_isOnline && snap.modeId != "firing_range") {
        m_lastMatchPotg = m_match.PlayOfTheGame();
        auto clip = m_match.BuildTheaterReplayClip();
        if (clip.IsValid()) {
            m_lastMatchReplay = std::move(clip);
            const std::string fileName = "match_" + std::to_string(std::time(nullptr)) + ".json";
            const std::string fullPath = (std::filesystem::path(TheaterReplaysDirectory()) / fileName).string();
            if (gameplay::game_modes::TheaterReplayClip::SaveToFile(fullPath, m_lastMatchReplay)) {
                m_theaterStatusMsg = "Saved replay to archive";
            }
            RefreshTheaterReplays();
        }
    }

    for (const auto& a : snap.actors) {
        if (!a.isLocalPlayer) continue;
        bool won = false;
        if (snap.teamBased) {
            won = (snap.winningTeam == static_cast<int32_t>(a.teamId));
        } else {
            won = (snap.winnerActorId == a.actorId);
        }
        const auto& tel = m_match.LocalTelemetry();
        gameplay::progression::MatchTelemetrySummary summary;
        summary.kills = a.kills;
        summary.deaths = a.deaths;
        summary.score = a.score;
        summary.headshots = tel.headshots;
        summary.shotgunKills = tel.shotgunKills;
        summary.explosiveOrEmpHits = tel.explosiveOrEmpHits;
        summary.traversalActs = tel.traversalActs;
        summary.won = won;
        summary.isFiringRange = (snap.modeId == "firing_range");
        for (const auto& [wid, wTel] : tel.weaponStats) {
            summary.weaponStats[wid] = gameplay::progression::WeaponMatchStats{
                wTel.kills, wTel.headshots, wTel.damage
            };
        }
        m_lastMatchRewards = gameplay::progression::ApplyPostMatchRewards(m_profile, summary);
        gameplay::progression::LocalProfileStore::Save(m_profile);

        if (m_backend.Auth().authenticated) {
            std::vector<game::network::OnlineContractSyncEntry> syncRows;
            syncRows.reserve(m_profile.activeContracts.size());
            for (const auto& c : m_profile.activeContracts) {
                syncRows.push_back(game::network::OnlineContractSyncEntry{
                    c.id, c.progress, c.completed, c.claimed
                });
            }
            m_backend.SyncContracts(
                m_lastMatchRewards.contractCredits,
                m_lastMatchRewards.contractXp,
                syncRows);
        }
        break;
    }
}

void GameSession::FlushUnfinishedMatchStats() {
    if (m_matchStatsRecorded) return;
    if (m_isOnline) return;
    if (m_match.IsFiringRange()) return;
    if (const auto* lp = m_match.LocalPlayer()) {
        const auto& tel = m_match.LocalTelemetry();
        if (lp->kills == 0 && lp->deaths == 0 && tel.weaponStats.empty()) {
            return;
        }
        m_matchStatsRecorded = true;
        m_profile.totalKills += lp->kills;
        m_profile.totalDeaths += lp->deaths;
        m_profile.offlineXp += static_cast<uint64_t>(lp->kills) * 50ull;
        m_profile.level = gameplay::progression::ComputeRankInfo(m_profile.offlineXp).rank;
        for (const auto& [wid, wTel] : tel.weaponStats) {
            if (wid.empty()) continue;
            auto& entry = m_profile.weaponMastery[wid];
            const uint32_t gainedXp = wTel.kills * 50u + wTel.headshots * 35u +
                static_cast<uint32_t>(std::max(0.0f, wTel.damage) * 0.45f);
            entry.kills += wTel.kills;
            entry.headshots += wTel.headshots;
            entry.damage += static_cast<uint64_t>(std::max(0.0f, wTel.damage));
            entry.xp += gainedXp;
        }
        gameplay::progression::LocalProfileStore::Save(m_profile);
    }
}

std::string GameSession::TheaterReplaysDirectory() const {
    if (char* pref = SDL_GetPrefPath("IronlineOps", "IronlineOps")) {
        const std::filesystem::path p = std::filesystem::path(pref) / "replays";
        SDL_free(pref);
        return p.string();
    }
    return gameplay::game_modes::TheaterReplayClip::DefaultReplaysDirectory();
}

void GameSession::RefreshTheaterReplays() {
    m_theaterSavedList = gameplay::game_modes::TheaterReplayClip::ListSavedReplays(TheaterReplaysDirectory());
}

bool GameSession::StartTheaterPlaybackFromClip(
    gameplay::game_modes::TheaterReplayClip clip,
    UiScreen returnScreen) {
    if (!clip.IsValid()) {
        m_theaterStatusMsg = "Replay has no recorded frames";
        return false;
    }
    if (!clip.mapConfigPath.empty() && clip.mapConfigPath != m_matchSettings.mapConfigPath) {
        LoadSelectedMap(clip.mapConfigPath);
    }
    m_theaterClip = std::move(clip);
    m_theaterReturnScreen = returnScreen;
    m_theaterPlaying = true;
    m_theaterTimeSec = 0.0f;
    m_theaterSpeed = 1.0f;
    m_theaterCamMode = 0;
    m_theaterOrbitYawOffsetDeg = 0.0f;
    m_theaterOrbitPitchDeg = 16.0f;
    m_theaterFocusActorIdx = 0;
    for (size_t i = 0; i < m_theaterClip.actors.size(); ++i) {
        if (m_theaterClip.actors[i].isLocalPlayer) {
            m_theaterFocusActorIdx = i;
            break;
        }
    }
    m_theaterCamera.SetPerspective(m_profile.fovDeg, 0.05f, 500.0f);
    m_theaterCamera.SetPosition(glm::vec3(0.0f, 6.0f, 12.0f));
    m_theaterCamera.LookAt(glm::vec3(0.0f, 1.2f, 0.0f));
    m_theaterStatusMsg.clear();
    m_requestMouseCapture = false;
    m_uiScreen = UiScreen::Theater;
    return true;
}

bool GameSession::StartTheaterPlaybackFromFile(const std::string& filePath, UiScreen returnScreen) {
    gameplay::game_modes::TheaterReplayClip clip;
    if (!gameplay::game_modes::TheaterReplayClip::LoadFromFile(filePath, clip)) {
        m_theaterStatusMsg = "Failed to load replay file";
        return false;
    }
    return StartTheaterPlaybackFromClip(std::move(clip), returnScreen);
}

namespace {
bool IsDynamicEditorPropType(const std::string& propType) {
    return propType == "barrel_explosive" ||
           propType == "propane_tank" ||
           propType == "fire_extinguisher" ||
           propType == "generator" ||
           propType == "security_camera";
}

engine::scene::CustomPropPlacement MakeCustomPropForPalette(
    int palette,
    const glm::vec3& pos,
    float yawDeg,
    float scale) {
    engine::scene::CustomPropPlacement cp;
    cp.position = pos;
    cp.yawDeg = yawDeg;
    cp.scale = std::clamp(scale, 0.5f, 2.0f);
    switch (palette) {
    case 1: cp.propType = "crate"; cp.halfExtents = glm::vec3(0.52f, 0.44f, 0.52f); cp.surfaceType = 2; break;
    case 2: cp.propType = "cargo_blue"; cp.halfExtents = glm::vec3(1.22f, 1.18f, 2.40f); cp.surfaceType = 1; break;
    case 3: cp.propType = "cargo_red"; cp.halfExtents = glm::vec3(1.22f, 1.18f, 2.40f); cp.surfaceType = 1; break;
    case 4: cp.propType = "fence"; cp.halfExtents = glm::vec3(1.15f, 0.82f, 0.22f); cp.surfaceType = 1; break;
    case 5: cp.propType = "chainlink_fence"; cp.halfExtents = glm::vec3(1.20f, 1.02f, 0.14f); cp.surfaceType = 1; break;
    case 6: cp.propType = "metal_rack"; cp.halfExtents = glm::vec3(0.95f, 0.98f, 0.36f); cp.surfaceType = 1; break;
    case 7: cp.propType = "planter_box"; cp.halfExtents = glm::vec3(0.90f, 0.42f, 0.55f); cp.surfaceType = 0; break;
    case 8: cp.propType = "shrub_hedge"; cp.halfExtents = glm::vec3(0.95f, 0.68f, 0.50f); cp.surfaceType = 3; break;
    case 9: cp.propType = "barrel_explosive"; cp.halfExtents = glm::vec3(0.38f, 0.56f, 0.38f); cp.surfaceType = 1; break;
    case 10: cp.propType = "propane_tank"; cp.halfExtents = glm::vec3(0.28f, 0.55f, 0.28f); cp.surfaceType = 1; break;
    case 11: cp.propType = "fire_extinguisher"; cp.halfExtents = glm::vec3(0.24f, 0.45f, 0.24f); cp.surfaceType = 1; break;
    case 12: cp.propType = "generator"; cp.halfExtents = glm::vec3(0.60f, 0.65f, 0.45f); cp.surfaceType = 1; break;
    case 13: cp.propType = "security_camera"; cp.halfExtents = glm::vec3(0.26f, 0.26f, 0.26f); cp.surfaceType = 1; break;
    case 14: cp.propType = "streetlight"; cp.halfExtents = glm::vec3(0.24f, 2.40f, 0.24f); cp.surfaceType = 1; break;
    default: cp.propType = "barrier"; cp.halfExtents = glm::vec3(1.15f, 0.55f, 0.45f); cp.surfaceType = 0; break;
    }
    return cp;
}
} // namespace

std::string GameSession::CustomMapsDirectory() const {
    if (char* pref = SDL_GetPrefPath("IronlineOps", "IronlineOps")) {
        const std::filesystem::path p = std::filesystem::path(pref) / "custom_maps";
        SDL_free(pref);
        return p.string();
    }
    return engine::scene::MapConfig::DefaultCustomMapsDirectory();
}

void GameSession::RebuildEditorPhysics() {
    m_editorPhysics.Shutdown();
    if (!m_mapCpuModel) return;
    if (!m_editorPhysics.Init()) return;
    m_editorPhysics.CreateStaticCollidersFromModel(*m_mapCpuModel);
    for (const auto& cp : m_mapConfig.customProps) {
        if (IsDynamicEditorPropType(cp.propType)) continue;
        const float sc = std::clamp(cp.scale, 0.25f, 4.0f);
        const glm::vec3 he = glm::max(glm::vec3(0.15f), cp.halfExtents * sc);
        const glm::vec3 center = cp.position + glm::vec3(0.0f, he.y, 0.0f);
        const glm::quat q = glm::angleAxis(glm::radians(cp.yawDeg), glm::vec3(0.0f, 1.0f, 0.0f));
        m_editorPhysics.CreateBoxBody(he, center, q, engine::physics::Layers::StaticWorld, true, cp.surfaceType);
    }
}

void GameSession::RebuildEditorNavMesh() {
    if (!m_mapCpuModel) {
        m_editorStatusMsg = "NavMesh rebuild failed (no arena geometry)";
        return;
    }
    gameplay::ai::NavMesh navTest;
    if (navTest.BuildFromModel(*m_mapCpuModel, m_mapConfig.navmesh)) {
        m_editorStatusMsg = "NavMesh rebuilt: " + std::to_string(navTest.PolyCount()) + " polys";
    } else {
        m_editorStatusMsg = "NavMesh rebuild failed";
    }
}

void GameSession::StartMapEditor(UiScreen returnScreen) {
    m_editorReturnScreen = returnScreen;
    m_editorCursorHit = false;
    m_editorPrevLmbDown = false;
    m_editorHoveredPropIdx = -1;
    m_editorHoveredPropLabel.clear();
    m_editorHeightOffset = 0.0f;
    m_editorStatusMsg.clear();
    m_editorCamera.SetPerspective(62.0f, 0.05f, 500.0f);
    const glm::vec3 center = (m_mapConfig.boundsMin + m_mapConfig.boundsMax) * 0.5f;
    m_editorCamera.SetPosition(glm::vec3(center.x, 12.0f, center.z + 14.0f));
    m_editorCamera.LookAt(glm::vec3(center.x, 0.5f, center.z));
    RebuildEditorPhysics();
    m_requestMouseCapture = false;
    m_uiScreen = UiScreen::MapEditor;
}

void GameSession::DeleteAimedEditorItem() {
    if (m_editorHoveredPropIdx < 0 ||
        static_cast<size_t>(m_editorHoveredPropIdx) >= m_mapConfig.customProps.size()) {
        return;
    }
    const std::string removedType = m_mapConfig.customProps[static_cast<size_t>(m_editorHoveredPropIdx)].propType;
    m_mapConfig.customProps.erase(m_mapConfig.customProps.begin() + m_editorHoveredPropIdx);
    m_editorHoveredPropIdx = -1;
    m_editorHoveredPropLabel.clear();
    RebuildEditorPhysics();
    m_editorStatusMsg = "Deleted " + removedType;
}

void GameSession::SwitchEditorMap(const std::string& mapPath) {
    if (!LoadSelectedMap(mapPath)) {
        m_editorStatusMsg = "Failed to switch arena";
        return;
    }
    m_profile.preferredMapPath = mapPath;
    m_editorUndoStack.clear();
    m_editorHoveredPropIdx = -1;
    m_editorHoveredPropLabel.clear();
    const glm::vec3 center = (m_mapConfig.boundsMin + m_mapConfig.boundsMax) * 0.5f;
    m_editorCamera.SetPosition(glm::vec3(center.x, 12.0f, center.z + 14.0f));
    m_editorCamera.LookAt(glm::vec3(center.x, 0.5f, center.z));
    RebuildEditorPhysics();
    m_editorStatusMsg = "Editing " + m_mapConfig.displayName;
}

void GameSession::PlaceEditorItemAtCursor() {
    if (!m_editorCursorHit) return;
    if (m_editorPalette <= 14) {
        const auto cp = MakeCustomPropForPalette(m_editorPalette, m_editorCursorPos, m_editorPlaceYawDeg, m_editorPlaceScale);
        m_mapConfig.customProps.push_back(cp);
        m_editorUndoStack.push_back(EditorUndoKind::Prop);
        if (m_editorPhysics.IsInitialized() && !IsDynamicEditorPropType(cp.propType)) {
            const float sc = std::clamp(cp.scale, 0.25f, 4.0f);
            const glm::vec3 he = glm::max(glm::vec3(0.15f), cp.halfExtents * sc);
            const glm::vec3 center = cp.position + glm::vec3(0.0f, he.y, 0.0f);
            const glm::quat q = glm::angleAxis(glm::radians(cp.yawDeg), glm::vec3(0.0f, 1.0f, 0.0f));
            m_editorPhysics.CreateBoxBody(he, center, q, engine::physics::Layers::StaticWorld, true, cp.surfaceType);
        }
        m_editorStatusMsg = "Placed " + cp.propType;
    } else if (m_editorPalette == 15 || m_editorPalette == 16) {
        engine::scene::SpawnPoint sp;
        sp.team = (m_editorPalette == 15) ? 0u : 1u;
        sp.position = m_editorCursorPos + glm::vec3(0.0f, 0.1f, 0.0f);
        sp.yawDeg = m_editorPlaceYawDeg;
        m_mapConfig.spawnPoints.push_back(sp);
        m_editorUndoStack.push_back(EditorUndoKind::Spawn);
        m_editorStatusMsg = (sp.team == 0u) ? "Placed Blue Spawn" : "Placed Red Spawn";
    } else if (m_editorPalette == 17) {
        engine::scene::ObjectiveMarker obj;
        obj.id = "custom_obj_" + std::to_string(m_mapConfig.objectives.size() + 1);
        obj.name = "Zone " + std::to_string(m_mapConfig.objectives.size() + 1);
        obj.position = m_editorCursorPos;
        obj.radius = 4.0f * std::clamp(m_editorPlaceScale, 0.5f, 2.0f);
        m_mapConfig.objectives.push_back(std::move(obj));
        m_editorUndoStack.push_back(EditorUndoKind::Objective);
        m_editorStatusMsg = "Placed Objective Zone";
    }
}

void GameSession::UndoEditorItem() {
    if (!m_editorUndoStack.empty()) {
        const auto kind = m_editorUndoStack.back();
        m_editorUndoStack.pop_back();
        if (kind == EditorUndoKind::Prop && !m_mapConfig.customProps.empty()) {
            m_mapConfig.customProps.pop_back();
            RebuildEditorPhysics();
            m_editorStatusMsg = "Undid custom prop";
        } else if (kind == EditorUndoKind::Spawn && !m_mapConfig.spawnPoints.empty()) {
            m_mapConfig.spawnPoints.pop_back();
            m_editorStatusMsg = "Undid spawn point";
        } else if (kind == EditorUndoKind::Objective && !m_mapConfig.objectives.empty()) {
            m_mapConfig.objectives.pop_back();
            m_editorStatusMsg = "Undid objective";
        }
    } else if (!m_mapConfig.customProps.empty()) {
        m_mapConfig.customProps.pop_back();
        RebuildEditorPhysics();
        m_editorStatusMsg = "Removed last custom prop";
    }
}

void GameSession::SaveEditedMap() {
    const std::string baseId = m_mapConfig.id.empty() ? "custom_arena" : m_mapConfig.id;
    const std::filesystem::path savePath = std::filesystem::path(CustomMapsDirectory()) / (baseId + "_custom.json");
    if (engine::scene::MapConfig::SaveToFile(savePath.string(), m_mapConfig)) {
        m_editorSavedPath = savePath.string();
        m_matchSettings.mapConfigPath = m_editorSavedPath;
        m_profile.preferredMapPath = m_editorSavedPath;
        gameplay::progression::LocalProfileStore::Save(m_profile);
        m_editorStatusMsg = "Saved: " + savePath.filename().string();
    } else {
        m_editorStatusMsg = "Save failed";
    }
}

bool GameSession::IsScopeOverlayActive() const {
    if (m_freeFlyMode || m_uiScreen != UiScreen::InGame) return false;
    if (m_cameraRig.Perspective() != gameplay::player::CameraPerspective::FirstPerson) return false;
    if (m_viewmodel.AdsBlend() <= 0.72f) return false;
    const auto wv = ActiveAuthority().BuildWorldView();
    if (!wv.local.valid || !wv.local.alive || wv.local.isReloading) return false;
    if (wv.local.weaponCategory == gameplay::weapons::WeaponCategory::SniperRifle) return true;
    if (wv.local.scopeMaxZoomX > 2.5f && m_cameraRig.CurrentZoomX() > 2.5f) return true;
    return wv.local.activeSlot == 0 &&
        (m_matchSettings.attachments.opticId == "optic_acog" ||
         m_matchSettings.attachments.opticId == "optic_sniper_12x");
}


} // namespace game
