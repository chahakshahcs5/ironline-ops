#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace gameplay::game_modes {

struct GameModeDefinition {
    std::string id;
    std::string displayName;
    bool teamBased = true;
    uint32_t teamCount = 2;
    uint32_t maxPlayers = 10;
    float durationSeconds = 300.0f;
    uint32_t scoreLimit = 25;
    float respawnDelaySeconds = 3.0f;
    bool allowPerspectiveSwitch = true;
    uint64_t requiredXp = 0;
    uint32_t requiredRank = 1;

    [[nodiscard]] bool IsUnlocked(uint64_t playerXp) const {
        return playerXp >= requiredXp;
    }
};

class GameModeDatabase {
public:
    bool LoadFromVfs(const std::string& path = "config/game_modes.json");
    [[nodiscard]] const GameModeDefinition* Find(const std::string& id) const;
    [[nodiscard]] const std::vector<GameModeDefinition>& All() const { return m_modes; }

private:
    std::vector<GameModeDefinition> m_modes;
};

} // namespace gameplay::game_modes
