#pragma once

#include <cstdint>
#include <glm/glm.hpp>
#include <string>
#include <vector>

namespace gameplay::weapons {

enum class ThrowableEffectType : uint8_t {
    Explosive = 0,
    Smoke = 1,
    Flash = 2,
    Incendiary = 3,
    Decoy = 4,
    Emp = 5
};

struct ThrowableDefinition {
    std::string id;
    std::string name;
    std::string description;
    uint8_t kind = 0; // Matches gameplay::game_modes::ThrowableKind
    uint32_t buyCost = 300;
    uint32_t maxCarry = 3;
    float fuseSec = 2.0f;
    float radiusMeters = 6.0f;
    float damage = 100.0f;
    glm::vec4 accentColor{0.98f, 0.27f, 0.33f, 1.0f};
    ThrowableEffectType effectType = ThrowableEffectType::Explosive;
    float durationSec = 0.0f;
    bool explodeOnImpact = false;
    float empDisableSec = 0.0f;
    float decoyIntervalSec = 0.55f;
    float decoyPullRadius = 32.0f;
};

class ThrowableDatabase {
public:
    bool LoadFromVfs(const std::string& path = "config/throwables.json");

    [[nodiscard]] const std::vector<ThrowableDefinition>& All() const { return m_throwables; }
    [[nodiscard]] const ThrowableDefinition* Find(const std::string& id) const;
    [[nodiscard]] const ThrowableDefinition* FindByKind(uint8_t kind) const;

private:
    std::vector<ThrowableDefinition> m_throwables;
};

} // namespace gameplay::weapons
