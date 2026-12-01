#pragma once

#include <glm/glm.hpp>
#include <cstdint>
#include <string>
#include <vector>

namespace gameplay::game_modes {

/// Data-driven world pickup definition loaded from config/pickups.json.
struct PickupDefinition {
    std::string id;
    std::string displayName;
    uint8_t kind = 0; // Matches WorldPickupKind
    float respawnSec = 20.0f;
    float radiusMeters = 1.55f;
    float healAmount = 0.0f;
    float armorAmount = 0.0f;
    uint32_t ammoMagazines = 0;
    uint8_t throwableKind = 0;
    uint32_t throwableCount = 0;
    int32_t creditsAmount = 0;
    float durationSec = 0.0f;
    float speedMult = 1.0f;
    float regenPerSec = 0.0f;
    glm::vec4 accentColor{0.35f, 0.85f, 0.55f, 1.0f};
};

/// Normalized arena spawn placement for a world pickup pad.
struct PickupSpawnSpec {
    std::string pickupId;
    float normX = 0.0f;
    float normZ = 0.0f;
};

/// Catalog of arena pickups and their normalized layout placements.
class PickupDatabase {
public:
    bool LoadFromVfs(const std::string& vfsPath = "config/pickups.json");

    [[nodiscard]] const PickupDefinition* Find(const std::string& id) const;
    [[nodiscard]] const PickupDefinition* FindByKind(uint8_t kind) const;
    [[nodiscard]] const std::vector<PickupDefinition>& All() const { return m_defs; }
    [[nodiscard]] const std::vector<PickupSpawnSpec>& ArenaSpawns() const { return m_spawns; }

private:
    std::vector<PickupDefinition> m_defs;
    std::vector<PickupSpawnSpec> m_spawns;
};

} // namespace gameplay::game_modes
