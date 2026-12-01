#pragma once

#include "gameplay/game_modes/IGameAuthority.hpp"

#include <cstdint>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <string>
#include <vector>

namespace gameplay::game_modes {

struct TheaterReplayEvent {
    uint32_t tick = 0;
    float timeSec = 0.0f;
    std::string kind; // "kill", "headshot", "objective", "victory"
    uint32_t actorId = 0;
    uint32_t targetId = 0;
    std::string label;
};

struct TheaterActorMeta {
    uint32_t actorId = 0;
    uint8_t teamId = 0;
    bool isLocalPlayer = false;
    std::string displayName;
    std::string operatorId;
};

struct TheaterActorSample {
    uint32_t actorId = 0;
    uint8_t teamId = 0;
    bool alive = true;
    bool isLocalPlayer = false;
    bool isCrouching = false;
    bool isProne = false;
    bool isSprinting = false;
    bool isFiring = false;
    bool isReloading = false;
    float health = 100.0f;
    float maxHealth = 100.0f;
    float armor = 0.0f;
    glm::vec3 position{0.0f};
    float yawDeg = 0.0f;
    float pitchDeg = 0.0f;
    uint8_t weaponCategory = 0;
    std::string weaponId;
    std::string weaponModelPath;
    uint32_t characterSkinIndex = 0;
    float deathElapsedSec = 0.0f;
    bool hasRagdollPose = false;
    glm::vec3 ragdollPosition{0.0f};
    glm::quat ragdollRotation{1.0f, 0.0f, 0.0f, 0.0f};
};

struct TheaterFrame {
    uint32_t tick = 0;
    float timeSec = 0.0f;
    std::vector<TheaterActorSample> actors;
};

struct TheaterReplaySummary {
    std::string filePath;
    std::string matchId;
    std::string modeId;
    std::string mapName;
    std::string mapConfigPath;
    std::string recordedAt;
    float durationSec = 0.0f;
    uint32_t eventCount = 0;
    uint32_t frameCount = 0;
};

struct TheaterReplayClip {
    std::string matchId;
    std::string modeId = "tdm";
    std::string mapConfigPath = "maps/training_compound.json";
    std::string mapName = "Training Compound";
    std::string recordedAt;
    float durationSec = 0.0f;
    uint32_t totalTicks = 0;
    std::vector<TheaterActorMeta> actors;
    std::vector<TheaterReplayEvent> events;
    std::vector<TheaterFrame> frames;

    [[nodiscard]] bool IsValid() const { return !frames.empty(); }
    void Clear();

    [[nodiscard]] MatchSnapshot SampleAtTimeSec(float timeSec, uint32_t focusActorId = 0) const;

    static std::string DefaultReplaysDirectory();
    static bool SaveToFile(const std::string& filePath, const TheaterReplayClip& clip);
    static bool LoadFromFile(const std::string& filePath, TheaterReplayClip& outClip);
    static std::vector<TheaterReplaySummary> ListSavedReplays(const std::string& directoryPath = "");
};

} // namespace gameplay::game_modes
