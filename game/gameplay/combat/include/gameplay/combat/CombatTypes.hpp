#pragma once

#include <cstdint>
#include <glm/glm.hpp>
#include <string>

namespace gameplay::combat {

enum class HitZone : uint8_t {
    Torso = 0,
    Head = 1,
    Limbs = 2
};

enum class ArmorTier : uint8_t {
    None = 0,
    LightKevlar = 1,    // 50 AP, 45% torso absorb, 25% head absorb
    TacticalHelmet = 2, // 100 AP, 55% torso absorb, 50% helmet head absorb
    HeavyJuggernaut = 3 // 150 AP, 65% torso absorb, 55% head absorb
};

struct HealthArmorState {
    float health = 100.0f;
    float maxHealth = 100.0f;
    float armor = 50.0f;
    float maxArmor = 50.0f;
    ArmorTier armorTier = ArmorTier::LightKevlar;
    bool alive = true;
    float spawnProtectionTimer = 0.0f;

    // Downed / revive / bleed-out state (team modes with revives enabled).
    bool downed = false;
    float bleedOutRemainingSec = 0.0f;
    float reviveProgress = 0.0f; // 0..1, accumulated by a nearby teammate
    float downedDamageCarry = 0.0f; // extra damage taken while downed accelerates bleed-out

    // Suppression: near-misses and incoming fire degrade accuracy and add camera shake.
    float suppressionTimer = 0.0f;
    float suppressionStrength = 0.0f; // 0..1

    uint32_t actorId = 0;
    uint8_t teamId = 0;
    std::string displayName;
    uint32_t lastAttackerId = 0;
    glm::vec3 lastDamageOrigin{0.0f};
    float recentDamageIndicatorTimer = 0.0f;
};

struct DamageOutcome {
    bool applied = false;
    bool killed = false;
    bool downed = false; // target entered the downed state instead of dying
    bool armorBroken = false;
    float finalHealthDamage = 0.0f;
    float finalArmorDamage = 0.0f;
    HitZone zone = HitZone::Torso;
};

struct KillFeedEntry {
    uint32_t killerId = 0;
    uint8_t killerTeam = 0;
    std::string killerName;

    uint32_t victimId = 0;
    uint8_t victimTeam = 0;
    std::string victimName;

    std::string weaponName;
    bool headshot = false;
    float ageSeconds = 0.0f;
};

} // namespace gameplay::combat
