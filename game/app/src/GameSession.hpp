#pragma once

#include "assets/AssetLibrary.hpp"
#include "audio/MatchAudioDispatcher.hpp"
#include "engine/assets/ModelData.hpp"
#include "engine/audio/AudioEngine.hpp"
#include "engine/ecs/SimulationClock.hpp"
#include "engine/input/InputActions.hpp"
#include "engine/input/InputState.hpp"
#include "engine/input/MobileInput.hpp"
#include "engine/networking/ServerDiscovery.hpp"
#include "engine/physics/PhysicsWorld.hpp"
#include "engine/renderer/GraphicsSettings.hpp"
#include "engine/renderer/Mesh.hpp"
#include "engine/renderer/Renderer.hpp"
#include "engine/renderer/VfxRenderer.hpp"
#include "engine/scene/ArenaCatalog.hpp"
#include "engine/scene/MapConfig.hpp"
#include "gameplay/game_modes/GameModeConfig.hpp"
#include "gameplay/game_modes/LocalMatchSession.hpp"
#include "gameplay/game_modes/RemoteClientAuthority.hpp"
#include "gameplay/game_modes/TheaterReplay.hpp"
#include "gameplay/player/FirstPersonViewmodel.hpp"
#include "gameplay/player/OperatorCatalog.hpp"
#include "gameplay/player/PlayerCameraRig.hpp"
#include "gameplay/progression/LocalProfile.hpp"
#include "gameplay/weapons/ThrowablesCatalog.hpp"
#include "gameplay/weapons/WeaponAttachments.hpp"
#include "gameplay/weapons/WeaponConfig.hpp"
#include "network/BackendClient.hpp"
#include "ui/GameUiTypes.hpp"
#include "ui/hud/GameHud.hpp"
#include "ui/menus/GameMenus.hpp"
#include "vfx/MatchVfxDispatcher.hpp"

#include <SDL3/SDL_video.h>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace game {

/// Coordinates client match lifecycle, simulation stepping, camera/viewmodel, and modular subsystems.
class GameSession {
public:
    bool Init(const std::string& mapConfigPath = "maps/training_compound.json");
    bool BeginBoot(engine::renderer::Renderer* renderer, const std::string& mapConfigPath = "maps/training_compound.json");
    /// Advances one staged boot step; returns true when all boot stages are finished.
    bool StepBoot();
    [[nodiscard]] bool IsBootComplete() const { return m_bootComplete; }
    void RenderBootSplash(engine::renderer::Renderer& renderer, float frameDt);
    void Shutdown(engine::renderer::Renderer* renderer = nullptr);

    void ProcessInputEvent(const SDL_Event& event, SDL_Window* window);
    void AccumulateFrameInput(const engine::input::InputState& input, SDL_Window* window, float frameDt);
    void Update(const engine::input::InputState& input, SDL_Window* window, float frameDt);
    void Render(engine::renderer::Renderer& renderer);
    void RenderPreviewScene(engine::renderer::Renderer& renderer);
    void RenderHud(
        float smoothedFps,
        float frameDt,
        const char* backendName,
        SDL_Window* window,
        engine::renderer::Renderer* renderer = nullptr);

    void EnterTitleScreen(SDL_Window* window);
    void OpenBuyMenu(SDL_Window* window);
    void SetBackendUrlOverride(const std::string& url) { m_backendUrlOverride = url; }
    void SetStoreTab(StoreTab tab) { m_storeTab = tab; }
    void SetPreviewGameView(bool enabled) { m_previewGameView = enabled; }
    void SetPreviewItem(const std::string& itemId) { m_previewItemId = itemId; }
    void OpenArsenalMenu(SDL_Window* window);
    void OpenMatchSetupMenu(SDL_Window* window);
    void ForceWeapon(const std::string& weaponId);
    void ForceFirstPerson();
    void ForceThirdPerson();
    void TogglePauseMenu(SDL_Window* window);
    void CloseChatInput(SDL_Window* window);
    [[nodiscard]] bool ConsumeMouseCaptureRequest();
    [[nodiscard]] bool ConsumeQuitRequest();
    [[nodiscard]] bool ToggleFreeFlyCamera();
    [[nodiscard]] bool IsMenuOpen() const { return m_uiScreen != UiScreen::InGame; }
    [[nodiscard]] bool IsChatInputActive() const { return m_chatInputOpen; }
    [[nodiscard]] bool IsTouchModeActive() const { return m_mobileInput.TouchControlsEnabled(); }
    [[nodiscard]] engine::input::MobileSensorAndTouch& MobileInput() { return m_mobileInput; }
    [[nodiscard]] const engine::renderer::Camera& ActiveCamera() const {
        if (m_freeFlyMode) return m_freeFlyCamera;
        if (m_uiScreen == UiScreen::Theater) return m_theaterCamera;
        if (m_uiScreen == UiScreen::MapEditor) return m_editorCamera;
        if (m_uiScreen == UiScreen::TitleScreen) return m_menuCamera;
        if (m_killcamActive) return m_killcamCamera;
        return m_cameraRig.RenderCamera();
    }

private:
    bool LoadSelectedMap(const std::string& mapConfigPath);
    bool StartNewMatch();
    bool StartFiringRange();
    [[nodiscard]] bool IsScopeOverlayActive() const;
    bool ConnectToServer(const std::string& host, uint16_t port);
    void DisconnectFromServer();
    gameplay::game_modes::IGameAuthority& ActiveAuthority();
    const gameplay::game_modes::IGameAuthority& ActiveAuthority() const;
    void RecordCompletedMatchStats(const gameplay::game_modes::MatchSnapshot& snap);
    void FlushUnfinishedMatchStats();
    [[nodiscard]] std::string TheaterReplaysDirectory() const;
    void RefreshTheaterReplays();
    bool StartTheaterPlaybackFromClip(gameplay::game_modes::TheaterReplayClip clip, UiScreen returnScreen);
    bool StartTheaterPlaybackFromFile(const std::string& filePath, UiScreen returnScreen);
    void UpdateTheaterPlayback(const engine::input::InputState& input, float frameDt);
    [[nodiscard]] std::string CustomMapsDirectory() const;
    void RebuildEditorPhysics();
    void RebuildEditorNavMesh();
    void StartMapEditor(UiScreen returnScreen);
    void PlaceEditorItemAtCursor();
    void DeleteAimedEditorItem();
    void SwitchEditorMap(const std::string& mapPath);
    void UndoEditorItem();
    void SaveEditedMap();
    void UpdateMapEditor(const engine::input::InputState& input, float frameDt);

    engine::scene::MapConfig m_mapConfig{};
    std::optional<engine::assets::ModelData> m_mapCpuModel;
    engine::renderer::GpuModel m_arenaModel;
    std::vector<MinimapObstacleRect> m_mapMinimapRects;
    std::unordered_map<std::string, ArenaPreviewRectSet> m_allArenaPreviewRects;
    engine::renderer::DirectionalLight m_mapLight{};

    gameplay::weapons::WeaponDatabase m_weaponDb;
    gameplay::weapons::AttachmentDatabase m_attachmentDb;
    gameplay::weapons::ThrowableDatabase m_throwableDb;
    gameplay::player::OperatorDatabase m_operatorDb;
    engine::scene::ArenaCatalog m_arenaCatalog;
    gameplay::game_modes::GameModeDatabase m_modeDb;
    gameplay::game_modes::MutatorDatabase m_mutatorDb;
    engine::renderer::GraphicsPresetCatalog m_graphicsCatalog;

    engine::audio::AudioEngine m_audio;
    gameplay::progression::LocalProfileData m_profile;
    gameplay::progression::PostMatchRewardBreakdown m_lastMatchRewards{};
    gameplay::game_modes::MatchSnapshot m_cachedSnap{};
    gameplay::game_modes::MatchWorldView m_cachedWorldView{};
    bool m_frameCacheValid = false;
    bool m_qualityAppliedOnce = false;

    gameplay::game_modes::OfflineMatchSettings m_matchSettings;
    std::string m_savedPreRangeModeId;
    uint32_t m_savedPreRangeBotCount = 5;
    gameplay::game_modes::LocalMatchSession m_match;
    gameplay::game_modes::RemoteClientAuthority m_remoteMatch;
    bool m_isOnline = false;
    char m_serverHostBuf[64] = "127.0.0.1";
    int m_serverPort = 7777;
    engine::networking::LanDiscoveryScanner m_lanScanner;
    network::BackendClient m_backend;
    char m_backendUrlBuf[192] = "http://127.0.0.1:3000";
    std::string m_backendUrlOverride;

    engine::ecs::SimulationClock m_simClock{1.0f / 60.0f, 2};
    engine::input::InputActionMapper m_actionMapper;
    engine::input::MobileSensorAndTouch m_mobileInput;
    gameplay::player::PlayerCameraRig m_cameraRig;
    gameplay::player::FirstPersonViewmodel m_viewmodel;
    engine::renderer::VfxRenderer m_vfx;

    assets::AssetLibrary m_assets;
    audio::MatchAudioDispatcher m_audioDispatcher;
    vfx::MatchVfxDispatcher m_vfxDispatcher;

    UiScreen m_uiScreen = UiScreen::InGame;
    UiScreen m_returnScreen = UiScreen::TitleScreen;
    StoreTab m_storeTab = StoreTab::Weapons;
    SetupTab m_setupTab = SetupTab::Arena;
    CareerTab m_careerTab = CareerTab::Overview;
    SettingsTab m_settingsTab = SettingsTab::Controls;
    int m_storeCategoryFilter = -1;

    bool m_requestMouseCapture = false;
    bool m_openedMenuFromTitle = false;
    bool m_requestQuit = false;
    bool m_matchStatsRecorded = false;
    bool m_freeFlyMode = false;
    bool m_flashlightEnabled = false;
    bool m_scoreboardHeld = false;
    float m_menuOrbitTime = 0.0f;
    float m_heartbeatTimer = 0.0f;
    int8_t m_activeAmbientState = -1;
    std::string m_previewWeaponId = "ar_m4";
    std::string m_previewOperatorId = "vanguard";
    std::string m_previewItemId = "frag";
    std::string m_appliedEnvHdri;
    bool m_previewGameView = false;
    std::string m_storeFeedback;
    ArmoryPreviewState m_armoryPreview{};
    ArmoryPreviewState m_mapPreview{};
    engine::renderer::Camera m_menuCamera;
    engine::renderer::Camera m_freeFlyCamera;
    engine::renderer::Camera m_killcamCamera;
    engine::renderer::Camera m_theaterCamera;
    gameplay::game_modes::TheaterReplayClip m_lastMatchReplay{};
    gameplay::game_modes::PlayOfTheGameMeta m_lastMatchPotg{};
    bool m_drillResultRecorded = false;
    gameplay::game_modes::TheaterReplayClip m_theaterClip{};
    std::vector<gameplay::game_modes::TheaterReplaySummary> m_theaterSavedList;
    bool m_theaterPlaying = true;
    float m_theaterTimeSec = 0.0f;
    float m_theaterSpeed = 1.0f;
    int m_theaterCamMode = 0; // 0 = 3P Chase, 1 = 1P POV, 2 = Free Cam
    size_t m_theaterFocusActorIdx = 0;
    float m_theaterOrbitYawOffsetDeg = 0.0f;
    float m_theaterOrbitPitchDeg = 16.0f;
    std::string m_theaterStatusMsg;
    UiScreen m_theaterReturnScreen = UiScreen::CareerModal;

    enum class EditorUndoKind : uint8_t { Prop = 0, Spawn = 1, Objective = 2 };
    engine::renderer::Camera m_editorCamera;
    engine::physics::PhysicsWorld m_editorPhysics;
    int m_editorPalette = 0;
    float m_editorPlaceYawDeg = 0.0f;
    float m_editorPlaceScale = 1.0f;
    float m_editorGridSnapMeters = 0.0f;
    float m_editorHeightOffset = 0.0f;
    int m_editorCategoryFilter = 0;
    int m_editorHoveredPropIdx = -1;
    std::string m_editorHoveredPropLabel;
    bool m_editorCursorHit = false;
    bool m_editorPrevLmbDown = false;
    glm::vec3 m_editorCursorPos{0.0f};
    glm::vec3 m_editorRawHitPos{0.0f};
    std::string m_editorStatusMsg;
    std::string m_editorSavedPath;
    UiScreen m_editorReturnScreen = UiScreen::PauseMenu;
    std::vector<EditorUndoKind> m_editorUndoStack;
    bool m_killcamActive = false;
    float m_killcamRemainingSec = 0.0f;
    bool m_killcamSkipped = false;
    bool m_spectatingActive = false;
    uint32_t m_spectateActorId = 0;
    std::string m_spectatingName;
    std::string m_killcamKillerName;
    float m_hitstopTimer = 0.0f;
    bool m_quickWheelOpen = false;
    float m_quickWheelHoldSec = 0.0f;
    float m_quickWheelVecX = 0.0f;
    float m_quickWheelVecY = 0.0f;
    int m_quickWheelSector = -1;
    uint32_t m_inputSeq = 0;

    bool m_chatInputOpen = false;
    bool m_chatFocusRequested = false;
    engine::networking::ChatChannel m_chatComposeChannel = engine::networking::ChatChannel::Team;
    char m_chatInputBuf[184] = {};
    std::vector<gameplay::game_modes::CommChatEntry> m_offlineChatHistory;
    std::vector<int16_t> m_voiceCaptureAccum;
    bool m_voiceCaptureInitAttempted = false;
    float m_localSpeakingTimer = 0.0f;
    float m_openMicTailTimer = 0.0f;
    engine::networking::VoiceScope m_localSpeakingScope = engine::networking::VoiceScope::Squad;
    float m_localMicRms = 0.0f;

    ui::hud::GameHud m_hud;
    ui::menus::GameMenus m_menus;

    enum class BootStage : uint8_t {
        Databases = 0,
        Map = 1,
        Viewmodel = 2,
        Assets = 3,
        MatchStart = 4,
        Done = 5
    };
    BootStage m_bootStage = BootStage::Databases;
    bool m_bootComplete = false;
    std::string m_bootMapPath = "maps/training_compound.json";
    std::string m_bootStatus = "INITIALIZING SYSTEMS...";
    float m_bootProgress = 0.0f;
    float m_splashDisplayProgress = 0.0f;
    float m_splashAnimTime = 0.0f;
    bgfx::TextureHandle m_splashIconTex = BGFX_INVALID_HANDLE;
};

} // namespace game
