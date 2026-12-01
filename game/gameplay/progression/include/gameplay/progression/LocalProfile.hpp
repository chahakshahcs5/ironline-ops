#pragma once

#include "gameplay/progression/ContractsCatalog.hpp"
#include <cstdint>
#include <glm/glm.hpp>
#include <string>
#include <unordered_map>
#include <vector>

namespace gameplay::progression {

struct WeaponCamoInfo {
    const char* id;
    const char* name;
    const char* texturePath;
    glm::vec4 tint;
    uint32_t unlockKillsRequired;
};

struct WeaponMasteryEntry {
    uint32_t kills = 0;
    uint32_t headshots = 0;
    uint64_t damage = 0;
    uint32_t xp = 0;
};

struct TacticalPerkInfo {
    const char* id;
    const char* name;
    uint8_t slotIndex; // 1 or 2
    const char* description;
    uint8_t flagBit;
};

namespace TacticalPerkFlags {
inline constexpr uint8_t kColdBlooded = 1u << 0;
inline constexpr uint8_t kScavenger   = 1u << 1;
inline constexpr uint8_t kQuickHands  = 1u << 2;
inline constexpr uint8_t kFlakJacket  = 1u << 3;
inline constexpr uint8_t kHardline    = 1u << 4;
} // namespace TacticalPerkFlags

[[nodiscard]] const std::vector<WeaponCamoInfo>& WeaponCamoCatalog();
[[nodiscard]] glm::vec4 ResolveWeaponCamoTint(const std::string& camoId);
[[nodiscard]] std::string ResolveWeaponCamoTexture(const std::string& camoId);
[[nodiscard]] const std::vector<TacticalPerkInfo>& TacticalPerkCatalog();
[[nodiscard]] uint8_t ResolveTacticalPerkMask(const std::string& slot1Id, const std::string& slot2Id);

/// Local offline profile & settings persisted to disk.
/// Explicitly non-authoritative for competitive online progression.
struct LocalProfileData {
    std::string playerName = "Operator";
    bool trustedCompetitive = false; // Always false for offline storage

    uint64_t offlineXp = 0;
    uint32_t level = 1;
    uint32_t careerCredits = 1500;
    uint32_t matchesPlayed = 0;
    uint32_t wins = 0;
    uint32_t totalKills = 0;
    uint32_t totalDeaths = 0;
    uint32_t bestScore = 0;
    uint32_t localMmr = 1000;
    uint32_t peakLocalMmr = 1000;
    uint64_t dailyContractCycle = 0;
    uint64_t weeklyContractCycle = 0;
    std::unordered_map<std::string, uint32_t> rangeDrillBestScores;
    std::vector<std::string> unlockedAchievements;
    std::vector<std::string> unlockedWeapons = {
        "ar_m4", "smg_compact", "shotgun_breacher",
        "pistol_p226", "melee_knife", "frag_grenade"
    };
    std::vector<std::string> unlockedAttachments = {
        "optic_iron", "barrel_none", "mag_standard", "grip_none", "laser_none", "ammo_fmj"
    };
    std::vector<std::string> unlockedCamos = {"default"};
    std::vector<std::string> unlockedOperators = {"vanguard"};
    std::vector<ContractProgressState> activeContracts;
    std::unordered_map<std::string, WeaponMasteryEntry> weaponMastery;

    std::string preferredMapPath = "maps/training_compound.json";
    std::string preferredModeId = "tdm";
    std::string preferredMutatorId = "standard";
    uint32_t customMutatorFlags = 0;
    std::string preferredWeaponId = "ar_m4";
    std::string preferredSidearmId = "pistol_p226";
    std::string preferredMeleeId = "melee_knife";
    std::string equippedOperatorId = "vanguard";
    std::string equippedOpticId = "optic_iron";
    std::string equippedBarrelId = "barrel_none";
    std::string equippedMagazineId = "mag_standard";
    std::string equippedGripId = "grip_none";
    std::string equippedLaserId = "laser_none";
    std::string equippedAmmoId = "ammo_fmj";
    std::string equippedCamoId = "default";
    std::string equippedPerk1 = "scavenger";
    std::string equippedPerk2 = "quick_hands";

    uint8_t preferredDifficulty = 1; // 0=Easy, 1=Normal, 2=Hard, 3=Expert
    uint32_t preferredBotCount = 5;
    uint32_t preferredSkinIndex = 0;
    uint8_t preferredWeather = 0; // 0=Daylight, 1=OvercastRain, 2=DesertSandstorm, 3=NightRaid
    bool preferThirdPerson = false;
    float mouseSensitivity = 0.14f;
    float gyroSensitivity = 1.0f;
    float touchLookSensitivity = 1.0f;
    bool gyroEnabled = true;
    bool gyroAdsOnly = false;
    int8_t touchControlsOverride = -1; // -1 = Auto, 0 = Off, 1 = On
    bool touchAdsToggle = true;
    float touchHudOpacity = 0.80f;
    float touchButtonScale = 1.0f;
    float fovDeg = 75.0f;
    float cameraShakeScale = 1.0f;
    uint8_t colorblindMode = 0; // 0=Standard, 1=Deuteranopia, 2=Protanopia, 3=Tritanopia
    uint8_t scopeReticleStyle = 0; // 0=Crosshair, 1=Mil-Dot, 2=Rangefinder
    std::string languageCode = "en";
    std::unordered_map<std::string, int32_t> keyBindings;
    uint8_t crosshairStyle = 0; // 0=Classic, 1=Dot, 2=T-Shape, 3=CircleDot, 4=Authored sprite
    uint8_t crosshairColorIndex = 0; // 0=Mint, 1=Cyan, 2=Amber, 3=White, 4=Red
    float crosshairGap = 7.0f;
    float crosshairThickness = 1.8f;
    bool crosshairDynamic = true;

    uint8_t graphicsPreset = 1; // 0=Low, 1=Medium, 2=High, 3=Ultra
    bool ssaoEnabled = false;
    bool fullscreen = true;
    bool vsync = false;
    float masterVolume = 0.85f;
    float effectsVolume = 0.90f;
    float musicVolume = 0.55f;
    float voiceVolume = 0.85f;
    float uiVolume = 0.75f;
    uint8_t voiceChatMode = 1; // 0=Muted, 1=PushToTalk, 2=OpenMic
    bool voiceProximityEnabled = true;
    float micGateThreshold = 0.015f;
    bool textChatEnabled = true;

    std::string backendUrl = "http://127.0.0.1:3000";
    std::string authUsername;
    std::string authAccountId;
    std::string authToken;
    std::string authRefreshToken;
};

class LocalProfileStore {
public:
    static std::string DefaultProfilePath();
    static LocalProfileData Load(const std::string& customPath = "");
    static bool Save(const LocalProfileData& data, const std::string& customPath = "");
    static void AwardMatchStats(
        LocalProfileData& data,
        uint32_t kills,
        uint32_t deaths,
        bool wonMatch);

    [[nodiscard]] static bool IsWeaponUnlocked(const LocalProfileData& data, const std::string& weaponId);
    [[nodiscard]] static bool IsAttachmentUnlocked(const LocalProfileData& data, const std::string& attachmentId);
    [[nodiscard]] static bool IsOperatorUnlocked(const LocalProfileData& data, const std::string& operatorId);
    static bool TryPurchaseWeaponUnlock(LocalProfileData& data, const std::string& weaponId, uint32_t cost);
    static bool TryPurchaseAttachmentUnlock(LocalProfileData& data, const std::string& attachmentId, uint32_t cost);
    static bool TryPurchaseOperatorUnlock(LocalProfileData& data, const std::string& operatorId, uint32_t cost);
};

} // namespace gameplay::progression
