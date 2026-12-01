#include "gameplay/progression/LocalProfile.hpp"
#include "engine/core/Log.hpp"

#include <SDL3/SDL_filesystem.h>
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>

namespace gameplay::progression {

namespace {
void UnlockStringUnique(std::vector<std::string>& list, const std::string& name) {
    if (std::find(list.begin(), list.end(), name) == list.end()) {
        list.push_back(name);
    }
}

bool ContainsString(const std::vector<std::string>& list, const std::string& needle) {
    return std::find(list.begin(), list.end(), needle) != list.end();
}

void EnsureStarterUnlocks(LocalProfileData& data) {
    for (const char* w : {"ar_m4", "smg_compact", "shotgun_breacher", "pistol_p226", "melee_knife", "frag_grenade"}) {
        UnlockStringUnique(data.unlockedWeapons, w);
    }
    for (const char* a : {"optic_iron", "barrel_none", "mag_standard", "grip_none", "laser_none", "ammo_fmj"}) {
        UnlockStringUnique(data.unlockedAttachments, a);
    }
    UnlockStringUnique(data.unlockedOperators, "vanguard");
    if (!ContainsString(data.unlockedWeapons, data.preferredWeaponId)) {
        data.preferredWeaponId = "ar_m4";
    }
    if (!ContainsString(data.unlockedWeapons, data.preferredSidearmId)) {
        data.preferredSidearmId = "pistol_p226";
    }
    if (!ContainsString(data.unlockedWeapons, data.preferredMeleeId)) {
        data.preferredMeleeId = "melee_knife";
    }
    if (!ContainsString(data.unlockedOperators, data.equippedOperatorId)) {
        data.equippedOperatorId = "vanguard";
    }
    if (!ContainsString(data.unlockedAttachments, data.equippedOpticId)) {
        data.equippedOpticId = "optic_iron";
    }
    if (!ContainsString(data.unlockedAttachments, data.equippedBarrelId)) {
        data.equippedBarrelId = "barrel_none";
    }
    if (!ContainsString(data.unlockedAttachments, data.equippedMagazineId)) {
        data.equippedMagazineId = "mag_standard";
    }
    if (!ContainsString(data.unlockedAttachments, data.equippedGripId)) {
        data.equippedGripId = "grip_none";
    }
    if (!ContainsString(data.unlockedAttachments, data.equippedLaserId)) {
        data.equippedLaserId = "laser_none";
    }
    if (!ContainsString(data.unlockedAttachments, data.equippedAmmoId)) {
        data.equippedAmmoId = "ammo_fmj";
    }
    RotateContractsIfNeeded(data);
}

bool TryUnlockItem(
    uint32_t& credits,
    std::vector<std::string>& unlockedList,
    const std::string& itemId,
    uint32_t cost) {
    if (itemId.empty()) return false;
    if (ContainsString(unlockedList, itemId)) return true;
    if (credits < cost) return false;
    credits -= cost;
    UnlockStringUnique(unlockedList, itemId);
    return true;
}
} // namespace

const std::vector<WeaponCamoInfo>& WeaponCamoCatalog() {
    static const std::vector<WeaponCamoInfo> kCatalog = {
        {"default",          "Factory Gunmetal",  "",                                       glm::vec4(1.00f, 1.00f, 1.00f, 1.0f), 0},
        {"desert_coyote",    "Desert Coyote",     "textures/camos/camo_chevron.png",        glm::vec4(0.92f, 0.78f, 0.56f, 1.0f), 0},
        {"woodland_moss",    "Woodland Moss",     "textures/camos/camo_woodland_moss.png",  glm::vec4(1.00f, 1.00f, 1.00f, 1.0f), 0},
        {"slate_weave",      "Tactical Weave",    "textures/camos/camo_slate_weave.png",    glm::vec4(1.00f, 1.00f, 1.00f, 1.0f), 0},
        {"urban_digital",    "Urban Digital",     "textures/camos/camo_digital.png",        glm::vec4(0.68f, 0.78f, 0.88f, 1.0f), 5},
        {"arctic_spec",      "Arctic Hex",        "textures/camos/camo_hex.png",            glm::vec4(0.84f, 0.94f, 1.00f, 1.0f), 15},
        {"crimson_weave",    "Crimson Grid",      "textures/camos/camo_crimson_weave.png",  glm::vec4(1.00f, 1.00f, 1.00f, 1.0f), 20},
        {"crimson_tiger",    "Crimson Tiger",     "textures/camos/camo_tiger.png",          glm::vec4(0.94f, 0.34f, 0.32f, 1.0f), 30},
        {"gold_tactical",    "Mastery Obsidian",  "textures/camos/camo_obsidian.png",       glm::vec4(1.00f, 0.82f, 0.34f, 1.0f), 50},
    };
    return kCatalog;
}

glm::vec4 ResolveWeaponCamoTint(const std::string& camoId) {
    for (const auto& c : WeaponCamoCatalog()) {
        if (camoId == c.id) {
            return c.tint;
        }
    }
    return glm::vec4(1.0f);
}

std::string ResolveWeaponCamoTexture(const std::string& camoId) {
    for (const auto& c : WeaponCamoCatalog()) {
        if (camoId == c.id && c.texturePath) {
            return c.texturePath;
        }
    }
    return {};
}

const std::vector<TacticalPerkInfo>& TacticalPerkCatalog() {
    static const std::vector<TacticalPerkInfo> kPerks = {
        {"cold_blooded", "Cold-Blooded", 1, "Immune to Sentry Turrets, Cameras, Motion Sensors & Recon Drones.", TacticalPerkFlags::kColdBlooded},
        {"scavenger",    "Scavenger",    1, "Eliminated enemies resupply +1 mag ammo & utility charges.", TacticalPerkFlags::kScavenger},
        {"flak_jacket",  "Flak Jacket",  1, "Reduces explosive & incendiary damage by 40% and halves EMP/flash stuns.", TacticalPerkFlags::kFlakJacket},
        {"quick_hands",  "Quick Hands",  2, "+25% faster reload speed, weapon swap & gadget deployment.", TacticalPerkFlags::kQuickHands},
        {"hardline",     "Hardline",     2, "Unlocks UAV (2), Recon Drone (3), Care Package (4), Airstrike (6) 1 kill early.", TacticalPerkFlags::kHardline},
    };
    return kPerks;
}

uint8_t ResolveTacticalPerkMask(const std::string& slot1Id, const std::string& slot2Id) {
    uint8_t mask = 0;
    for (const auto& p : TacticalPerkCatalog()) {
        if (slot1Id == p.id || slot2Id == p.id) {
            mask |= p.flagBit;
        }
    }
    return mask;
}

std::string LocalProfileStore::DefaultProfilePath() {
    std::string dirStr = ".";
    if (char* pref = SDL_GetPrefPath("IronlineOps", "IronlineOps")) {
        dirStr = pref;
        SDL_free(pref);
    }
    return (std::filesystem::path(dirStr) / "local_profile.json").string();
}

LocalProfileData LocalProfileStore::Load(const std::string& customPath) {
    LocalProfileData data;
    const std::string path = customPath.empty() ? DefaultProfilePath() : customPath;

    std::ifstream ifs(path);
    if (!ifs.is_open()) {
        return data;
    }

    try {
        nlohmann::json j;
        ifs >> j;
        data.playerName = j.value("playerName", data.playerName);
        data.trustedCompetitive = false;
        data.offlineXp = j.value("offlineXp", data.offlineXp);
        data.level = std::max(1u, j.value("level", data.level));
        data.careerCredits = j.value("careerCredits", data.careerCredits);
        data.matchesPlayed = j.value("matchesPlayed", data.matchesPlayed);
        data.wins = j.value("wins", data.wins);
        data.totalKills = j.value("totalKills", data.totalKills);
        data.totalDeaths = j.value("totalDeaths", data.totalDeaths);
        data.bestScore = j.value("bestScore", data.bestScore);
        data.localMmr = std::max(100u, j.value("localMmr", data.localMmr));
        data.peakLocalMmr = std::max(data.localMmr, j.value("peakLocalMmr", data.peakLocalMmr));
        data.dailyContractCycle = j.value("dailyContractCycle", data.dailyContractCycle);
        data.weeklyContractCycle = j.value("weeklyContractCycle", data.weeklyContractCycle);
        if (j.contains("rangeDrillBestScores") && j["rangeDrillBestScores"].is_object()) {
            data.rangeDrillBestScores.clear();
            for (auto it = j["rangeDrillBestScores"].begin(); it != j["rangeDrillBestScores"].end(); ++it) {
                if (it.value().is_number_unsigned() || it.value().is_number_integer()) {
                    data.rangeDrillBestScores[it.key()] = it.value().get<uint32_t>();
                }
            }
        }
        if (j.contains("unlockedAchievements") && j["unlockedAchievements"].is_array()) {
            data.unlockedAchievements = j["unlockedAchievements"].get<std::vector<std::string>>();
        }
        if (j.contains("unlockedWeapons") && j["unlockedWeapons"].is_array()) {
            data.unlockedWeapons = j["unlockedWeapons"].get<std::vector<std::string>>();
        }
        if (j.contains("unlockedAttachments") && j["unlockedAttachments"].is_array()) {
            data.unlockedAttachments = j["unlockedAttachments"].get<std::vector<std::string>>();
        }
        if (j.contains("unlockedCamos") && j["unlockedCamos"].is_array()) {
            data.unlockedCamos = j["unlockedCamos"].get<std::vector<std::string>>();
        }
        if (j.contains("unlockedOperators") && j["unlockedOperators"].is_array()) {
            data.unlockedOperators = j["unlockedOperators"].get<std::vector<std::string>>();
        }
        for (const auto& c : WeaponCamoCatalog()) {
            if (data.totalKills >= c.unlockKillsRequired) {
                UnlockStringUnique(data.unlockedCamos, c.id);
            }
        }

        data.preferredMapPath = j.value("preferredMapPath", data.preferredMapPath);
        data.preferredModeId = j.value("preferredModeId", data.preferredModeId);
        data.preferredMutatorId = j.value("preferredMutatorId", data.preferredMutatorId);
        data.customMutatorFlags = j.value("customMutatorFlags", data.customMutatorFlags);
        data.preferredWeaponId = j.value("preferredWeaponId", data.preferredWeaponId);
        data.preferredSidearmId = j.value("preferredSidearmId", data.preferredSidearmId);
        data.preferredMeleeId = j.value("preferredMeleeId", data.preferredMeleeId);
        data.equippedOperatorId = j.value("equippedOperatorId", data.equippedOperatorId);
        data.equippedOpticId = j.value("equippedOpticId", data.equippedOpticId);
        data.equippedBarrelId = j.value("equippedBarrelId", data.equippedBarrelId);
        data.equippedMagazineId = j.value("equippedMagazineId", data.equippedMagazineId);
        data.equippedGripId = j.value("equippedGripId", data.equippedGripId);
        data.equippedLaserId = j.value("equippedLaserId", data.equippedLaserId);
        data.equippedAmmoId = j.value("equippedAmmoId", data.equippedAmmoId);
        data.equippedCamoId = j.value("equippedCamoId", data.equippedCamoId);
        data.equippedPerk1 = j.value("equippedPerk1", data.equippedPerk1);
        data.equippedPerk2 = j.value("equippedPerk2", data.equippedPerk2);
        if (j.contains("activeContracts") && j["activeContracts"].is_array()) {
            data.activeContracts.clear();
            for (const auto& c : j["activeContracts"]) {
                ContractProgressState st;
                st.id = c.value("id", std::string{});
                st.progress = c.value("progress", 0u);
                st.completed = c.value("completed", false);
                st.claimed = c.value("claimed", false);
                st.cycleId = c.value("cycleId", uint64_t{0});
                if (!st.id.empty()) {
                    data.activeContracts.push_back(std::move(st));
                }
            }
        }
        if (j.contains("weaponMastery") && j["weaponMastery"].is_object()) {
            data.weaponMastery.clear();
            for (auto it = j["weaponMastery"].begin(); it != j["weaponMastery"].end(); ++it) {
                if (!it.value().is_object()) continue;
                WeaponMasteryEntry wm;
                wm.kills = it.value().value("kills", 0u);
                wm.headshots = it.value().value("headshots", 0u);
                wm.damage = it.value().value("damage", uint64_t{0});
                wm.xp = it.value().value("xp", 0u);
                if (!it.key().empty()) {
                    data.weaponMastery[it.key()] = wm;
                }
            }
        }
        EnsureStarterUnlocks(data);

        data.preferredDifficulty = static_cast<uint8_t>(j.value("preferredDifficulty", static_cast<int>(data.preferredDifficulty)));
        data.preferredBotCount = j.value("preferredBotCount", data.preferredBotCount);
        data.preferredSkinIndex = j.value("preferredSkinIndex", data.preferredSkinIndex);
        data.preferredWeather = static_cast<uint8_t>(j.value("preferredWeather", static_cast<int>(data.preferredWeather)));
        data.preferThirdPerson = j.value("preferThirdPerson", data.preferThirdPerson);
        data.mouseSensitivity = j.value("mouseSensitivity", data.mouseSensitivity);
        data.gyroSensitivity = std::clamp(j.value("gyroSensitivity", data.gyroSensitivity), 0.10f, 3.00f);
        data.touchLookSensitivity = std::clamp(j.value("touchLookSensitivity", data.touchLookSensitivity), 0.20f, 3.00f);
        data.gyroEnabled = j.value("gyroEnabled", data.gyroEnabled);
        data.gyroAdsOnly = j.value("gyroAdsOnly", data.gyroAdsOnly);
        data.touchControlsOverride = static_cast<int8_t>(std::clamp(
            j.value("touchControlsOverride", static_cast<int>(data.touchControlsOverride)), -1, 1));
        data.touchAdsToggle = j.value("touchAdsToggle", data.touchAdsToggle);
        data.touchHudOpacity = std::clamp(j.value("touchHudOpacity", data.touchHudOpacity), 0.35f, 1.00f);
        data.touchButtonScale = std::clamp(j.value("touchButtonScale", data.touchButtonScale), 0.75f, 1.45f);
        data.fovDeg = std::clamp(j.value("fovDeg", data.fovDeg), 60.0f, 110.0f);
        data.cameraShakeScale = std::clamp(j.value("cameraShakeScale", data.cameraShakeScale), 0.0f, 1.5f);
        data.colorblindMode = static_cast<uint8_t>(std::min(3, j.value("colorblindMode", static_cast<int>(data.colorblindMode))));
        data.scopeReticleStyle = static_cast<uint8_t>(std::min(4, j.value("scopeReticleStyle", static_cast<int>(data.scopeReticleStyle))));
        data.languageCode = j.value("languageCode", data.languageCode);
        if (j.contains("keyBindings") && j["keyBindings"].is_object()) {
            data.keyBindings.clear();
            for (auto it = j["keyBindings"].begin(); it != j["keyBindings"].end(); ++it) {
                if (it.value().is_number_integer()) {
                    data.keyBindings[it.key()] = it.value().get<int32_t>();
                }
            }
        }
        data.crosshairStyle = static_cast<uint8_t>(j.value("crosshairStyle", static_cast<int>(data.crosshairStyle)));
        data.crosshairColorIndex = static_cast<uint8_t>(j.value("crosshairColorIndex", static_cast<int>(data.crosshairColorIndex)));
        data.crosshairGap = std::clamp(j.value("crosshairGap", data.crosshairGap), 2.0f, 16.0f);
        data.crosshairThickness = std::clamp(j.value("crosshairThickness", data.crosshairThickness), 1.0f, 4.0f);
        data.crosshairDynamic = j.value("crosshairDynamic", data.crosshairDynamic);
        data.graphicsPreset = static_cast<uint8_t>(j.value("graphicsPreset", static_cast<int>(data.graphicsPreset)));
        data.ssaoEnabled = j.value("ssaoEnabled", data.ssaoEnabled);
        data.fullscreen = j.value("fullscreen", data.fullscreen);
        data.vsync = j.value("vsync", data.vsync);
        data.masterVolume = j.value("masterVolume", data.masterVolume);
        data.effectsVolume = j.value("effectsVolume", data.effectsVolume);
        data.musicVolume = j.value("musicVolume", data.musicVolume);
        data.voiceVolume = j.value("voiceVolume", data.voiceVolume);
        data.uiVolume = j.value("uiVolume", data.uiVolume);
        data.voiceChatMode = static_cast<uint8_t>(std::min(2, j.value("voiceChatMode", static_cast<int>(data.voiceChatMode))));
        data.voiceProximityEnabled = j.value("voiceProximityEnabled", data.voiceProximityEnabled);
        data.micGateThreshold = std::clamp(j.value("micGateThreshold", data.micGateThreshold), 0.002f, 0.25f);
        data.textChatEnabled = j.value("textChatEnabled", data.textChatEnabled);
        data.backendUrl = j.value("backendUrl", data.backendUrl);
        data.authUsername = j.value("authUsername", data.authUsername);
        data.authAccountId = j.value("authAccountId", data.authAccountId);
        data.authToken = j.value("authToken", data.authToken);
        data.authRefreshToken = j.value("authRefreshToken", data.authRefreshToken);
    } catch (const std::exception& e) {
        ENGINE_WARN("LocalProfileStore::Load failed for '{}': {}", path, e.what());
    }
    return data;
}

bool LocalProfileStore::Save(const LocalProfileData& data, const std::string& customPath) {
    const std::string path = customPath.empty() ? DefaultProfilePath() : customPath;
    try {
        std::filesystem::path p(path);
        if (p.has_parent_path()) {
            std::filesystem::create_directories(p.parent_path());
        }

        nlohmann::json j;
        j["playerName"] = data.playerName;
        j["trustedCompetitive"] = false;
        j["offlineXp"] = data.offlineXp;
        j["level"] = data.level;
        j["careerCredits"] = data.careerCredits;
        j["matchesPlayed"] = data.matchesPlayed;
        j["wins"] = data.wins;
        j["totalKills"] = data.totalKills;
        j["totalDeaths"] = data.totalDeaths;
        j["bestScore"] = data.bestScore;
        j["localMmr"] = data.localMmr;
        j["peakLocalMmr"] = data.peakLocalMmr;
        j["dailyContractCycle"] = data.dailyContractCycle;
        j["weeklyContractCycle"] = data.weeklyContractCycle;
        j["rangeDrillBestScores"] = data.rangeDrillBestScores;
        j["unlockedAchievements"] = data.unlockedAchievements;
        j["unlockedWeapons"] = data.unlockedWeapons;
        j["unlockedAttachments"] = data.unlockedAttachments;
        j["unlockedCamos"] = data.unlockedCamos;
        j["unlockedOperators"] = data.unlockedOperators;
        j["preferredMapPath"] = data.preferredMapPath;
        j["preferredModeId"] = data.preferredModeId;
        j["preferredMutatorId"] = data.preferredMutatorId;
        j["customMutatorFlags"] = data.customMutatorFlags;
        j["preferredWeaponId"] = data.preferredWeaponId;
        j["preferredSidearmId"] = data.preferredSidearmId;
        j["preferredMeleeId"] = data.preferredMeleeId;
        j["equippedOperatorId"] = data.equippedOperatorId;
        j["equippedOpticId"] = data.equippedOpticId;
        j["equippedBarrelId"] = data.equippedBarrelId;
        j["equippedMagazineId"] = data.equippedMagazineId;
        j["equippedGripId"] = data.equippedGripId;
        j["equippedLaserId"] = data.equippedLaserId;
        j["equippedAmmoId"] = data.equippedAmmoId;
        j["equippedCamoId"] = data.equippedCamoId;
        j["equippedPerk1"] = data.equippedPerk1;
        j["equippedPerk2"] = data.equippedPerk2;
        {
            nlohmann::json cArr = nlohmann::json::array();
            for (const auto& c : data.activeContracts) {
                cArr.push_back({
                    {"id", c.id},
                    {"progress", c.progress},
                    {"completed", c.completed},
                    {"claimed", c.claimed},
                    {"cycleId", c.cycleId},
                });
            }
            j["activeContracts"] = std::move(cArr);
        }
        {
            nlohmann::json wmObj = nlohmann::json::object();
            for (const auto& [weaponId, wm] : data.weaponMastery) {
                wmObj[weaponId] = {
                    {"kills", wm.kills},
                    {"headshots", wm.headshots},
                    {"damage", wm.damage},
                    {"xp", wm.xp},
                };
            }
            j["weaponMastery"] = std::move(wmObj);
        }
        j["preferredDifficulty"] = data.preferredDifficulty;
        j["preferredBotCount"] = data.preferredBotCount;
        j["preferredSkinIndex"] = data.preferredSkinIndex;
        j["preferredWeather"] = data.preferredWeather;
        j["preferThirdPerson"] = data.preferThirdPerson;
        j["mouseSensitivity"] = data.mouseSensitivity;
        j["gyroSensitivity"] = data.gyroSensitivity;
        j["touchLookSensitivity"] = data.touchLookSensitivity;
        j["gyroEnabled"] = data.gyroEnabled;
        j["gyroAdsOnly"] = data.gyroAdsOnly;
        j["touchControlsOverride"] = data.touchControlsOverride;
        j["touchAdsToggle"] = data.touchAdsToggle;
        j["touchHudOpacity"] = data.touchHudOpacity;
        j["touchButtonScale"] = data.touchButtonScale;
        j["fovDeg"] = data.fovDeg;
        j["cameraShakeScale"] = data.cameraShakeScale;
        j["colorblindMode"] = data.colorblindMode;
        j["scopeReticleStyle"] = data.scopeReticleStyle;
        j["languageCode"] = data.languageCode;
        j["keyBindings"] = data.keyBindings;
        j["crosshairStyle"] = data.crosshairStyle;
        j["crosshairColorIndex"] = data.crosshairColorIndex;
        j["crosshairGap"] = data.crosshairGap;
        j["crosshairThickness"] = data.crosshairThickness;
        j["crosshairDynamic"] = data.crosshairDynamic;
        j["graphicsPreset"] = data.graphicsPreset;
        j["ssaoEnabled"] = data.ssaoEnabled;
        j["fullscreen"] = data.fullscreen;
        j["vsync"] = data.vsync;
        j["masterVolume"] = data.masterVolume;
        j["effectsVolume"] = data.effectsVolume;
        j["musicVolume"] = data.musicVolume;
        j["voiceVolume"] = data.voiceVolume;
        j["uiVolume"] = data.uiVolume;
        j["voiceChatMode"] = data.voiceChatMode;
        j["voiceProximityEnabled"] = data.voiceProximityEnabled;
        j["micGateThreshold"] = data.micGateThreshold;
        j["textChatEnabled"] = data.textChatEnabled;
        j["backendUrl"] = data.backendUrl;
        j["authUsername"] = data.authUsername;
        j["authAccountId"] = data.authAccountId;
        j["authToken"] = data.authToken;
        j["authRefreshToken"] = data.authRefreshToken;

        std::ofstream ofs(path);
        if (!ofs.is_open()) {
            return false;
        }
        ofs << j.dump(2);
        return ofs.good();
    } catch (const std::exception& e) {
        ENGINE_ERROR("LocalProfileStore::Save error for '{}': {}", path, e.what());
        return false;
    }
}

void LocalProfileStore::AwardMatchStats(
    LocalProfileData& data,
    uint32_t kills,
    uint32_t deaths,
    bool wonMatch) {
    data.trustedCompetitive = false;
    ++data.matchesPlayed;
    if (wonMatch) {
        ++data.wins;
        UnlockStringUnique(data.unlockedAchievements, "Match Winner");
    }
    data.totalKills += kills;
    data.totalDeaths += deaths;
    if (data.totalKills >= 1) UnlockStringUnique(data.unlockedAchievements, "First Blood");
    if (kills >= 10) UnlockStringUnique(data.unlockedAchievements, "Sharpshooter (10+ Kills)");
    if (data.matchesPlayed >= 5) UnlockStringUnique(data.unlockedAchievements, "Veteran Operator");
    for (const auto& c : WeaponCamoCatalog()) {
        if (data.totalKills >= c.unlockKillsRequired) {
            UnlockStringUnique(data.unlockedCamos, c.id);
        }
    }

    data.offlineXp += static_cast<uint64_t>(kills) * 100ull + (wonMatch ? 350ull : 120ull);
    data.level = 1u + static_cast<uint32_t>(data.offlineXp / 1000ull);
    data.careerCredits += kills * 200u + (wonMatch ? 600u : 250u);
}

bool LocalProfileStore::IsWeaponUnlocked(const LocalProfileData& data, const std::string& weaponId) {
    return ContainsString(data.unlockedWeapons, weaponId);
}

bool LocalProfileStore::IsAttachmentUnlocked(const LocalProfileData& data, const std::string& attachmentId) {
    return ContainsString(data.unlockedAttachments, attachmentId);
}

bool LocalProfileStore::IsOperatorUnlocked(const LocalProfileData& data, const std::string& operatorId) {
    return ContainsString(data.unlockedOperators, operatorId);
}

bool LocalProfileStore::TryPurchaseWeaponUnlock(LocalProfileData& data, const std::string& weaponId, uint32_t cost) {
    return TryUnlockItem(data.careerCredits, data.unlockedWeapons, weaponId, cost);
}

bool LocalProfileStore::TryPurchaseAttachmentUnlock(LocalProfileData& data, const std::string& attachmentId, uint32_t cost) {
    return TryUnlockItem(data.careerCredits, data.unlockedAttachments, attachmentId, cost);
}

bool LocalProfileStore::TryPurchaseOperatorUnlock(LocalProfileData& data, const std::string& operatorId, uint32_t cost) {
    return TryUnlockItem(data.careerCredits, data.unlockedOperators, operatorId, cost);
}

} // namespace gameplay::progression
