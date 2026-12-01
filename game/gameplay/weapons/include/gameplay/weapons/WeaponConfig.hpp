#pragma once

#include <cstdint>
#include <string>
#include <unordered_map>

namespace gameplay::weapons {

enum class WeaponCategory : uint8_t {
    AssaultRifle = 0,
    SMG,
    SniperRifle,
    Shotgun,
    Pistol,
    LMG,
    Melee,
    Grenade,
    Launcher
};

enum class FireMode : uint8_t {
    Semi = 0,
    Burst = 1,
    Auto = 2
};

enum class BallisticsType : uint8_t {
    Raycast = 0,
    Projectile = 1
};

struct WeaponDefinition {
    std::string id;
    std::string displayName;
    std::string modelPath;
    WeaponCategory category = WeaponCategory::AssaultRifle;
    FireMode fireMode = FireMode::Auto;
    BallisticsType ballistics = BallisticsType::Raycast;

    uint32_t buyCost = 0;
    uint32_t killReward = 300;
    bool silenced = false;
    float scopeMaxZoomX = 1.0f;
    uint8_t ammoKind = 0; // 0=FMJ, 1=ArmorPiercing, 2=Incendiary, 3=Subsonic
    float armorPenetration = 0.0f;

    float rpm = 650.0f;
    float baseDamage = 28.0f;
    float headshotMultiplier = 2.0f;
    float limbMultiplier = 0.75f;
    float damageFalloffStartMeters = 25.0f;
    float damageFalloffEndMeters = 65.0f;
    float minDamageRatio = 0.55f;
    float maxRangeMeters = 200.0f;

    uint32_t magazineSize = 30;
    uint32_t reserveAmmoMax = 150;
    uint32_t pelletsPerShot = 1;
    uint32_t burstCount = 3;

    float reloadTimeSec = 2.1f;
    float equipTimeSec = 0.35f;
    float adsTimeSec = 0.18f;
    float adsFovDeg = 52.0f;

    float baseSpreadDeg = 0.6f;
    float adsSpreadDeg = 0.12f;
    float moveSpreadAddDeg = 1.4f;
    float recoilPitchDeg = 1.2f;
    float recoilYawMaxDeg = 0.55f;
    float projectileSpeedMps = 120.0f;

    [[nodiscard]] float SecondsPerShot() const {
        return (rpm > 1.0f) ? (60.0f / rpm) : 1.0f;
    }

    [[nodiscard]] float ComputeDamageAtDistance(float distanceMeters, float bodyPartMult = 1.0f) const;
};

class WeaponDatabase {
public:
    bool LoadFromVfs(const std::string& path = "config/weapons.json");
    [[nodiscard]] const WeaponDefinition* Find(const std::string& id) const;
    [[nodiscard]] const std::unordered_map<std::string, WeaponDefinition>& All() const { return m_weapons; }

private:
    std::unordered_map<std::string, WeaponDefinition> m_weapons;
};

} // namespace gameplay::weapons
