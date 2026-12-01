#pragma once

#include <cstdint>
#include <glm/glm.hpp>
#include <string>
#include <vector>

namespace engine::scene {

struct ArenaDefinition {
    std::string id;
    std::string mapPath;
    std::string name;
    std::string environmentTag;
    std::string description;
    uint32_t biomeIndex = 0;
    glm::vec4 accentColor{0.24f, 0.90f, 0.71f, 1.0f};
    uint64_t requiredXp = 0;
    uint32_t requiredRank = 1;

    [[nodiscard]] bool IsUnlocked(uint64_t playerXp) const {
        return playerXp >= requiredXp;
    }
};

struct WeatherOptionInfo {
    uint8_t index = 0;
    const char* id = "daylight";
    const char* name = "Clear Daylight";
    const char* tag = "CLEAR";
    const char* description = "High-visibility tactical daylight with crisp shadows.";
    glm::vec4 swatchColor{0.36f, 0.68f, 0.96f, 1.0f};
};

/// Data-driven catalog of playable arenas and atmospheric weather presets.
class ArenaCatalog {
public:
    bool LoadFromVfs(const std::string& path = "config/arenas.json");

    [[nodiscard]] const std::vector<ArenaDefinition>& Arenas() const { return m_arenas; }
    [[nodiscard]] const ArenaDefinition* FindByPath(const std::string& mapPath) const;
    [[nodiscard]] const ArenaDefinition* FindById(const std::string& id) const;

    [[nodiscard]] static const std::vector<WeatherOptionInfo>& WeatherOptions();
    [[nodiscard]] static const WeatherOptionInfo& FindWeather(uint8_t index);

private:
    std::vector<ArenaDefinition> m_arenas;
};

} // namespace engine::scene
