#pragma once

#include "engine/audio/AudioEngine.hpp"
#include "engine/input/InputActions.hpp"
#include "engine/input/MobileInput.hpp"
#include "engine/networking/NetProtocol.hpp"
#include "engine/networking/ServerDiscovery.hpp"
#include "engine/renderer/Camera.hpp"
#include "engine/renderer/GraphicsSettings.hpp"
#include "engine/renderer/Renderer.hpp"
#include "engine/scene/ArenaCatalog.hpp"
#include "engine/scene/MapConfig.hpp"
#include "gameplay/game_modes/GameModeConfig.hpp"
#include "gameplay/game_modes/LocalMatchSession.hpp"
#include "gameplay/game_modes/MutatorsCatalog.hpp"
#include "gameplay/game_modes/RemoteClientAuthority.hpp"
#include "gameplay/game_modes/TheaterReplay.hpp"
#include "gameplay/player/OperatorCatalog.hpp"
#include "gameplay/player/PlayerCameraRig.hpp"
#include "gameplay/progression/ContractsCatalog.hpp"
#include "gameplay/progression/LocalProfile.hpp"
#include "gameplay/weapons/ThrowablesCatalog.hpp"
#include "gameplay/weapons/WeaponAttachments.hpp"
#include "gameplay/weapons/WeaponConfig.hpp"
#include "network/BackendClient.hpp"

#include <SDL3/SDL_video.h>
#include <cstdint>
#include <functional>
#include <string>
#include <unordered_map>
#include <vector>

namespace game {

struct MinimapObstacleRect {
    float minX = 0.0f;
    float minZ = 0.0f;
    float maxX = 0.0f;
    float maxZ = 0.0f;
    float height = 1.0f;
};

struct ArenaPreviewRectSet {
    glm::vec2 boundsMinXZ{-24.0f, -24.0f};
    glm::vec2 boundsMaxXZ{24.0f, 24.0f};
    std::vector<MinimapObstacleRect> rects;
};

enum class UiScreen : uint8_t {
    InGame = 0,
    PauseMenu = 1,
    OfflineSetup = 2,
    MatchSummary = 3,
    TitleScreen = 4,
    BuyMenu = 5,
    CareerModal = 6,
    SettingsModal = 7,
    Theater = 8,
    MapEditor = 9
};

enum class StoreTab : uint8_t {
    Weapons = 0,
    Gunsmith = 1,
    Throwables = 2,
    Operators = 3,
    Gear = 4
};

enum class SetupTab : uint8_t {
    Arena = 0,
    GameMode = 1,
    Weather = 2,
    Squad = 3
};

enum class CareerTab : uint8_t {
    Overview = 0,
    Achievements = 1,
    Scoreboard = 2,
    OnlineStats = 3,
    WeaponMastery = 4,
    Theater = 5
};

enum class SettingsTab : uint8_t {
    Controls = 0,
    Video = 1,
    Audio = 2,
    Network = 3
};

struct TheaterUiState {
    bool hasClip = false;
    bool playing = true;
    float timeSec = 0.0f;
    float durationSec = 0.0f;
    float speed = 1.0f;
    int cameraMode = 0; // 0 = 3P Chase, 1 = 1P POV, 2 = Free Cam
    size_t focusActorIndex = 0;
    size_t actorCount = 0;
    std::string focusActorName;
    std::string mapName;
    std::string modeId;
    std::string statusMsg;
    const std::vector<gameplay::game_modes::TheaterReplayEvent>* events = nullptr;
    const std::vector<gameplay::game_modes::TheaterReplaySummary>* savedReplays = nullptr;
    std::function<void()> onRefreshReplays;
    std::function<void(const std::string&)> onOpenReplayFile;
    std::function<void()> onOpenLastMatchReplay;
    std::function<void()> onExitTheater;
    std::function<void(size_t)> onSelectActorIndex;
    std::function<void(float)> onSeekTimeSec;
    std::function<void(bool)> onSetPlaying;
    std::function<void(float)> onSetSpeed;
    std::function<void(int)> onSetCameraMode;
    bool hasPotg = false;
    std::string potgSummaryText;
    std::function<void()> onPlayPotgReplay;
};

struct MapEditorUiState {
    int selectedPalette = 0; // 0..14 props, 15=Blue Spawn, 16=Red Spawn, 17=Objective
    float placeYawDeg = 0.0f;
    float placeScale = 1.0f;
    bool hasCursorHit = false;
    glm::vec3 cursorPos{0.0f};
    size_t customPropCount = 0;
    size_t spawnCount = 0;
    size_t objectiveCount = 0;
    float gridSnapMeters = 0.0f; // 0 = Free, 0.5m, 1.0m
    float heightOffsetMeters = 0.0f;
    int categoryFilter = 0; // 0=All, 1=Cover, 2=Structures, 3=Hazards, 4=Spawns/Zones
    int hoveredPropIndex = -1;
    std::string hoveredPropLabel;
    std::string statusMsg;
    std::string savedFilePath;
    std::function<void()> onOpenEditor;
    std::function<void(int)> onSelectPalette;
    std::function<void(float)> onSetYawDeg;
    std::function<void(float)> onSetScale;
    std::function<void(float)> onSetGridSnap;
    std::function<void(float)> onSetHeightOffset;
    std::function<void(int)> onSetCategoryFilter;
    std::function<void()> onPlaceAtCursor;
    std::function<void()> onDeleteAimedProp;
    std::function<void()> onUndoProp;
    std::function<void()> onClearCustomProps;
    std::function<void()> onSaveCustomMap;
    std::function<void()> onTestPlayMap;
    std::function<void()> onRebuildNavMesh;
    std::function<void(const std::string&)> onSwitchEditorMap;
    std::function<void()> onExitEditor;
};

struct ArmoryPreviewState {
    float yawOffsetDeg = 0.0f;
    float pitchOffsetDeg = 0.0f;
    float zoomScale = 1.0f;
    bool manualOrbitActive = false;
    bool hasHoveredAttachments = false;
    gameplay::weapons::EquippedAttachments hoveredAttachments{};
    std::string hoveredCamoId;
};

/// Non-owning UI context bridging GameSession state/actions cleanly to HUD and Menu screens.
struct SessionUiContext {
    UiScreen& uiScreen;
    UiScreen& returnScreen;
    StoreTab& storeTab;
    SetupTab& setupTab;
    CareerTab& careerTab;
    SettingsTab& settingsTab;
    int& storeCategoryFilter; // -1 = All, else WeaponCategory int

    gameplay::progression::LocalProfileData& profile;
    const gameplay::progression::PostMatchRewardBreakdown& lastMatchRewards;
    gameplay::game_modes::OfflineMatchSettings& matchSettings;
    const engine::scene::MapConfig& mapConfig;
    const std::vector<MinimapObstacleRect>& mapMinimapRects;
    const std::unordered_map<std::string, ArenaPreviewRectSet>& allArenaPreviewRects;

    const gameplay::weapons::WeaponDatabase& weaponDb;
    const gameplay::weapons::AttachmentDatabase& attachmentDb;
    const gameplay::weapons::ThrowableDatabase& throwableDb;
    const gameplay::player::OperatorDatabase& operatorDb;
    const engine::scene::ArenaCatalog& arenaCatalog;
    const gameplay::game_modes::GameModeDatabase& modeDb;
    const gameplay::game_modes::MutatorDatabase& mutatorDb;
    const engine::renderer::GraphicsPresetCatalog& graphicsCatalog;

    engine::audio::AudioEngine& audio;
    engine::input::InputActionMapper& actionMapper;
    engine::input::MobileSensorAndTouch& mobileInput;
    gameplay::player::PlayerCameraRig& cameraRig;
    gameplay::game_modes::LocalMatchSession& localMatch;
    gameplay::game_modes::RemoteClientAuthority& remoteMatch;
    const gameplay::game_modes::MatchWorldView& worldView;

    bool isOnline = false;
    bool isFreeFly = false;
    bool scopeOverlayActive = false;
    bool scoreboardHeld = false;
    bool openedMenuFromTitle = false;
    float killcamRemainingSec = 0.0f;
    std::string killcamKillerName;
    bool spectatingActive = false;
    std::string spectatingName;
    bool quickWheelOpen = false;
    int quickWheelSector = -1;
    bool chatInputOpen = false;
    bool& chatFocusRequested;
    engine::networking::ChatChannel& chatComposeChannel;
    char* chatInputBuf = nullptr;
    size_t chatInputBufSize = 0;
    const std::vector<gameplay::game_modes::CommChatEntry>& localChatHistory;
    bool localMicTransmitting = false;
    engine::networking::VoiceScope localMicScope = engine::networking::VoiceScope::Squad;
    float localMicRms = 0.0f;

    char* serverHostBuf = nullptr;
    size_t serverHostBufSize = 0;
    int& serverPort;
    SDL_Window* window = nullptr;
    engine::renderer::Renderer* renderer = nullptr;
    const engine::renderer::Camera& activeCamera;

    std::string& previewWeaponId;
    std::string& previewOperatorId;
    std::string& previewItemId;
    bool& previewGameView;
    std::string& storeFeedback;
    ArmoryPreviewState& armoryPreview;
    ArmoryPreviewState& mapPreview;
    engine::networking::LanDiscoveryScanner& lanScanner;
    game::network::BackendClient& backend;
    char* backendUrlBuf = nullptr;
    size_t backendUrlBufSize = 0;

    std::function<void()> onResumeMatch;
    std::function<void()> onRestartMatch;
    std::function<void()> onStartNewMatch;
    std::function<void()> onStartFiringRange;
    std::function<void(const std::string&)> onLoadMap;
    std::function<void(const std::string&, uint16_t)> onConnectServer;
    std::function<void()> onEnterTitleScreen;
    std::function<void()> onQuit;
    std::function<void(engine::networking::ChatChannel, const std::string&)> onSendChat;
    std::function<void()> onCloseChat;
    TheaterUiState theater{};
    MapEditorUiState mapEditor{};
    std::function<void(uint8_t)> onStartRangeDrill;
};

} // namespace game
