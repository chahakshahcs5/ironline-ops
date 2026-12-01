#include "gameplay/weapons/WeaponConfig.hpp"
#include "engine/core/Log.hpp"
#include "engine/core/Vfs.hpp"

#include <algorithm>
#include <nlohmann/json.hpp>

namespace gameplay::weapons {

namespace {

WeaponCategory ParseCategory(const std::string& s) {
    if (s == "smg") return WeaponCategory::SMG;
    if (s == "sniper") return WeaponCategory::SniperRifle;
    if (s == "shotgun") return WeaponCategory::Shotgun;
    if (s == "pistol") return WeaponCategory::Pistol;
    if (s == "lmg") return WeaponCategory::LMG;
    if (s == "melee") return WeaponCategory::Melee;
    if (s == "grenade") return WeaponCategory::Grenade;
    if (s == "launcher") return WeaponCategory::Launcher;
    return WeaponCategory::AssaultRifle;
}

FireMode ParseFireMode(const std::string& s) {
    if (s == "semi") return FireMode::Semi;
    if (s == "burst") return FireMode::Burst;
    return FireMode::Auto;
}

BallisticsType ParseBallistics(const std::string& s) {
    if (s == "projectile") return BallisticsType::Projectile;
    return BallisticsType::Raycast;
}

} // namespace

float WeaponDefinition::ComputeDamageAtDistance(float distanceMeters, float bodyPartMult) const {
    float falloffFactor = 1.0f;
    if (distanceMeters > damageFalloffStartMeters && damageFalloffEndMeters > damageFalloffStartMeters) {
        const float t = std::clamp(
            (distanceMeters - damageFalloffStartMeters) / (damageFalloffEndMeters - damageFalloffStartMeters),
            0.0f,
            1.0f);
        falloffFactor = 1.0f - t * (1.0f - minDamageRatio);
    }
    return baseDamage * falloffFactor * bodyPartMult;
}

bool WeaponDatabase::LoadFromVfs(const std::string& path) {
    std::string text;
    if (!engine::core::Vfs::ReadText(path, text)) {
        ENGINE_ERROR("WeaponDatabase: failed to read '{}'", path);
        return false;
    }

    try {
        const auto root = nlohmann::json::parse(text);
        if (!root.contains("weapons") || !root["weapons"].is_array()) {
            ENGINE_ERROR("WeaponDatabase: '{}' missing 'weapons' array", path);
            return false;
        }

        m_weapons.clear();
        for (const auto& w : root["weapons"]) {
            WeaponDefinition def;
            def.id = w.at("id").get<std::string>();
            def.displayName = w.value("displayName", def.id);
            def.modelPath = w.value("modelPath", std::string(""));
            def.category = ParseCategory(w.value("category", std::string("assault_rifle")));
            def.fireMode = ParseFireMode(w.value("fireMode", std::string("auto")));
            def.ballistics = ParseBallistics(w.value("ballistics", std::string("raycast")));
            def.buyCost = w.value("buyCost", def.buyCost);
            def.killReward = w.value("killReward", def.killReward);
            def.silenced = w.value("silenced", def.silenced);
            def.scopeMaxZoomX = w.value("scopeMaxZoomX", def.scopeMaxZoomX);
            def.ammoKind = static_cast<uint8_t>(std::clamp(w.value("ammoKind", static_cast<int>(def.ammoKind)), 0, 255));
            def.rpm = w.value("rpm", def.rpm);
            def.baseDamage = w.value("baseDamage", def.baseDamage);
            def.headshotMultiplier = w.value("headshotMultiplier", def.headshotMultiplier);
            def.limbMultiplier = w.value("limbMultiplier", def.limbMultiplier);
            def.damageFalloffStartMeters = w.value("damageFalloffStartMeters", def.damageFalloffStartMeters);
            def.damageFalloffEndMeters = w.value("damageFalloffEndMeters", def.damageFalloffEndMeters);
            def.minDamageRatio = w.value("minDamageRatio", def.minDamageRatio);
            def.maxRangeMeters = w.value("maxRangeMeters", def.maxRangeMeters);
            def.magazineSize = w.value("magazineSize", def.magazineSize);
            def.reserveAmmoMax = w.value("reserveAmmoMax", def.reserveAmmoMax);
            def.pelletsPerShot = w.value("pelletsPerShot", def.pelletsPerShot);
            def.burstCount = w.value("burstCount", def.burstCount);
            def.reloadTimeSec = w.value("reloadTimeSec", def.reloadTimeSec);
            def.equipTimeSec = w.value("equipTimeSec", def.equipTimeSec);
            def.adsTimeSec = w.value("adsTimeSec", def.adsTimeSec);
            def.adsFovDeg = w.value("adsFovDeg", def.adsFovDeg);
            def.baseSpreadDeg = w.value("baseSpreadDeg", def.baseSpreadDeg);
            def.adsSpreadDeg = w.value("adsSpreadDeg", def.adsSpreadDeg);
            def.moveSpreadAddDeg = w.value("moveSpreadAddDeg", def.moveSpreadAddDeg);
            def.recoilPitchDeg = w.value("recoilPitchDeg", def.recoilPitchDeg);
            def.recoilYawMaxDeg = w.value("recoilYawMaxDeg", def.recoilYawMaxDeg);
            def.projectileSpeedMps = w.value("projectileSpeedMps", def.projectileSpeedMps);
            m_weapons[def.id] = std::move(def);
        }
        ENGINE_INFO("Loaded {} weapon definitions from '{}'", m_weapons.size(), path);
        return !m_weapons.empty();
    } catch (const std::exception& e) {
        ENGINE_ERROR("WeaponDatabase parse error in '{}': {}", path, e.what());
        return false;
    }
}

const WeaponDefinition* WeaponDatabase::Find(const std::string& id) const {
    const auto it = m_weapons.find(id);
    return (it != m_weapons.end()) ? &it->second : nullptr;
}

} // namespace gameplay::weapons
