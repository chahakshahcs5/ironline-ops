#pragma once

#include "engine/input/InputActions.hpp"
#include "gameplay/combat/CombatTypes.hpp"
#include "gameplay/weapons/WeaponConfig.hpp"
#include <array>
#include <cstdint>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <string>
#include <vector>

namespace gameplay::game_modes {

enum class MatchPhase : uint8_t {
    InProgress = 0,
    Finished = 1
};

struct LocalHitNotice {
    float timer = 0.0f;
    float damage = 0.0f;
    float distance = 0.0f;
    bool headshot = false;
    bool armorBroken = false;
    bool killed = false;
};

struct FloatingDamagePopup {
    uint32_t id = 0;
    glm::vec3 worldPos{0.0f};
    float damage = 0.0f;
    bool headshot = false;
    bool armorBroken = false;
    bool killed = false;
    float ageSec = 0.0f;
    float maxAgeSec = 0.85f;
};

enum class GameplayAudioEventType : uint8_t {
    Shot = 0,
    Footstep = 1,
    Reload = 2,
    Hitmarker = 3,
    Explosion = 4,
    Headshot = 5,
    ArmorHit = 6,
    ArmorBreak = 7,
    MeleeSlash = 8,
    PinPull = 9,
    SmokeDeploy = 10,
    Flashbang = 11,
    Incendiary = 12,
    Pickup = 13,
    Buy = 14,
    Slide = 15,
    Land = 16,
    Ricochet = 17,
    ShellClink = 18,
    BombBeep = 19,
    BombPlanted = 20,
    BombDefused = 21,
    UavSweep = 22,
    ScorestreakReady = 23,
    Ping = 24,
    WaveStart = 25,
    DryFire = 26,
    ImpactConcrete = 27,
    ImpactMetal = 28,
    ImpactFlesh = 29,
    BulletWhiz = 30,
    GrenadeBounce = 31,
    Jump = 32,
    EmpPulse = 33,
    JammerHum = 34,
    DoorMove = 35
};

struct GameplayAudioEvent {
    GameplayAudioEventType type = GameplayAudioEventType::Shot;
    gameplay::weapons::WeaponCategory weaponCategory = gameplay::weapons::WeaponCategory::AssaultRifle;
    glm::vec3 position{0.0f};
    bool isLocal = false;
    bool silenced = false;
    uint8_t surfaceType = 0; // 0=Concrete, 1=Metal, 2=Wood, 3=Sand
    uint32_t actorId = 0;
};

enum class GameplayVfxType : uint8_t {
    BulletTracer = 0,
    MuzzleFlash = 1,
    ImpactSpark = 2,
    Explosion = 3,
    ShellCasing = 4,
    SmokePlume = 5,
    FlashBurst = 6,
    FirePool = 7,
    Ricochet = 8,
    BloodMist = 9
};

struct GameplayVfxEvent {
    GameplayVfxType type = GameplayVfxType::BulletTracer;
    glm::vec3 start{0.0f};
    glm::vec3 end{0.0f};
    bool isLocal = false;
    bool headshot = false;
    bool armorHit = false;
    bool silenced = false;
    float radius = 1.0f;
    uint8_t surfaceType = 0; // 0=Concrete, 1=Metal, 2=Wood, 3=Sand, 4=Flesh, 5=Armor
    glm::vec3 incomingDir{0.0f, 0.0f, -1.0f};
    gameplay::weapons::WeaponCategory weaponCategory = gameplay::weapons::WeaponCategory::AssaultRifle;
    uint8_t ammoKind = 0; // 0=FMJ, 1=ArmorPiercing, 2=Incendiary, 3=Subsonic
    uint32_t actorId = 0;
};

enum class WorldPickupKind : uint8_t {
    Medkit = 0,
    ArmorPlate = 1,
    AmmoCrate = 2,
    FragSatchel = 3,
    Overdrive = 4,
    SmokeCanister = 5,
    FlashCanister = 6,
    CashBundle = 7,
    StimShot = 8,
    DroppedWeapon = 9
};

struct WorldPickupState {
    uint32_t id = 0;
    WorldPickupKind kind = WorldPickupKind::Medkit;
    glm::vec3 position{0.0f};
    bool available = true;
    float respawnTimer = 0.0f;
    bool oneShotDrop = false;
    std::string weaponId;
    std::string displayName;
    uint32_t ammoInMag = 0;
    uint32_t reserveAmmo = 0;
};

struct LocalPickupNotice {
    float timer = 0.0f;
    WorldPickupKind kind = WorldPickupKind::Medkit;
    std::string text;
};

enum class ThrowableKind : uint8_t {
    Frag = 0,
    Smoke = 1,
    Flash = 2,
    Molotov = 3,
    Decoy = 4,
    Emp = 5
};

enum class GadgetKind : uint8_t {
    None = 0,
    SentryTurret = 1,
    BallisticBarricade = 2,
    TrophyPod = 3,
    ClaymoreMine = 4,
    MotionSensor = 5,
    JammerPod = 6,
    TraumaStation = 7,
    ShockTrap = 8
};

namespace PerkBits {
inline constexpr uint8_t kColdBlooded = 1u << 0;
inline constexpr uint8_t kScavenger   = 1u << 1;
inline constexpr uint8_t kQuickHands  = 1u << 2;
inline constexpr uint8_t kFlakJacket  = 1u << 3;
inline constexpr uint8_t kHardline    = 1u << 4;
} // namespace PerkBits

struct DeployableGadgetVisualState {
    uint32_t id = 0;
    uint32_t ownerActorId = 0;
    uint8_t ownerTeam = 0;
    GadgetKind kind = GadgetKind::SentryTurret;
    glm::vec3 position{0.0f};
    float yawDeg = 0.0f;
    float hp = 160.0f;
    float maxHp = 160.0f;
    float remainingSec = 35.0f;
    float empDisabledSec = 0.0f;
    bool firing = false;
};

struct DominationZoneState {
    std::string id;
    std::string name;
    glm::vec3 position{0.0f};
    float radius = 4.0f;
    int32_t ownerTeam = -1; // -1 neutral, 0 Blue, 1 Red
    float captureProgress = 0.0f; // [-1 (Red), +1 (Blue)]
};

struct FlagState {
    uint8_t teamId = 0;
    glm::vec3 homePosition{0.0f};
    glm::vec3 worldPosition{0.0f};
    uint32_t carrierActorId = 0; // 0 = not carried
    bool atHome = true;
};

struct SndBombState {
    bool planted = false;
    int32_t siteIndex = -1;
    glm::vec3 position{0.0f};
    float fuseRemainingSec = 35.0f;
    float plantProgress = 0.0f;
    float defuseProgress = 0.0f;
    uint32_t planterActorId = 0;
    uint32_t defuserActorId = 0;
    float beepAccum = 0.0f;
};

struct ScorestreakState {
    uint32_t currentKillstreak = 0;
    std::array<bool, 4> available{false, false, false, false}; // 0=UAV(3), 1=CarePackage(5), 2=Airstrike(7), 3=ReconDrone(4)
    float uavRemainingSec = 0.0f;
    float reconDroneRemainingSec = 0.0f;
};

struct TacticalPingState {
    bool active = false;
    bool isEnemySpot = false;
    glm::vec3 position{0.0f};
    float remainingSec = 0.0f;
    std::string label;
};

struct ClimbableLadder {
    glm::vec3 bottomPos{0.0f};
    glm::vec3 topPos{0.0f};
    glm::vec3 facingNormal{0.0f, 0.0f, 1.0f};
    float radius = 1.25f;
};

struct JumpPadState {
    uint32_t id = 0;
    glm::vec3 position{0.0f};
    glm::vec3 launchVelocity{0.0f, 11.5f, 0.0f};
    float radius = 1.45f;
};

struct ZiplineState {
    uint32_t id = 0;
    glm::vec3 startPos{0.0f};
    glm::vec3 endPos{0.0f};
    float radius = 2.0f;
};

struct PropVisualState {
    uint32_t id = 0;
    uint8_t kind = 0; // 0=ExplosiveBarrel, 1=SupplyCrate, 2=BunkerDoor
    glm::vec3 position{0.0f};
    glm::vec3 halfExtents{0.38f, 0.55f, 0.38f};
    bool destroyed = false;
    bool doorOpen = false;
};

struct ProjectileVisualState {
    ThrowableKind throwableKind = ThrowableKind::Frag;
    bool isStickyC4 = false;
    bool stuck = false;
    bool isCrossbowBolt = false;
    bool isRocket = false;
    glm::vec3 position{0.0f};
    glm::vec3 forward{0.0f, 0.0f, -1.0f};
};

struct BulletVisualState {
    glm::vec3 position{0.0f};
    glm::vec3 velocity{0.0f};
    gameplay::weapons::WeaponCategory category = gameplay::weapons::WeaponCategory::AssaultRifle;
    float rollRad = 0.0f;
};

struct RangeTargetVisualState {
    uint32_t id = 0;
    glm::vec3 position{0.0f};
    float yawDeg = 0.0f;
    float laneDistanceMeters = 10.0f;
    float hp = 100.0f;
    float maxHp = 100.0f;
    bool knockedDown = false;
    bool moving = false;
    float knockAngleDeg = 0.0f;
};

enum class FiringRangeDrillMode : uint8_t {
    FreePlay = 0,
    Flick30s = 1,
    StrafeTracking30s = 2,
    Precision45s = 3
};

struct FiringRangeTelemetryState {
    bool active = false;
    uint32_t shotsFired = 0;
    uint32_t targetHits = 0;
    uint32_t headshots = 0;
    uint32_t targetsDowned = 0;
    float totalDamage = 0.0f;
    float windowDps = 0.0f;
    float peakDps = 0.0f;
    float lastHitDistanceMeters = 0.0f;
    float lastTtkSec = 0.0f;
    uint8_t drillMode = 0;
    bool drillRunning = false;
    bool drillCompleted = false;
    float drillRemainingSec = 0.0f;
    uint32_t drillScore = 0;
};

struct PlayOfTheGameMeta {
    bool valid = false;
    uint32_t actorId = 0;
    std::string playerName;
    std::string weaponName;
    uint32_t multiKills = 0;
    uint32_t pointsInWindow = 0;
    float startSec = 0.0f;
    float endSec = 5.0f;
};

struct FieldBountyState {
    bool active = false;
    uint32_t targetActorId = 0;
    std::string targetName;
    glm::vec3 targetPos{0.0f};
    float remainingSec = 0.0f;
    uint32_t rewardCredits = 450;
    bool localIsTarget = false;
};

struct LocalPlayerOverlayState {
    bool valid = false;
    bool alive = true;
    uint8_t activeSlot = 0;
    std::string weaponId = "ar_m4";
    std::string weaponDisplayName = "M4A1 Tactical Carbine";
    std::string weaponModelPath;
    std::array<std::string, 3> slotWeaponIds{"ar_m4", "pistol_p226", "melee_knife"};
    std::array<std::string, 3> slotWeaponNames{"M4A1 Tactical Carbine", "P226 Tactical", "Combat Knife"};
    gameplay::weapons::WeaponCategory weaponCategory = gameplay::weapons::WeaponCategory::AssaultRifle;
    uint32_t ammoInMag = 30;
    uint32_t magazineSize = 30;
    uint32_t reserveAmmo = 150;
    bool isReloading = false;
    float reloadProgress = 0.0f;
    bool isAds = false;
    float adsFovDeg = 52.0f;
    float scopeMaxZoomX = 1.0f;
    float recentFireTimer = 0.0f;
    float respawnTimer = 0.0f;
    glm::vec3 lastDamageOrigin{0.0f};
    float recentDamageIndicatorTimer = 0.0f;
    bool isCookingGrenade = false;
    float grenadeCookRatio = 0.0f;
    std::array<uint32_t, 6> throwableCounts{2, 1, 1, 0, 1, 0};
    uint8_t selectedThrowable = 0;
    uint32_t spareArmorPlates = 1;
    uint32_t c4Charges = 0;
    GadgetKind heldGadget = GadgetKind::None;
    uint32_t gadgetCharges = 0;
    float abilityCooldown = 0.0f;
    uint8_t operatorAbility = 0;
    float abilityActiveRemainingSec = 0.0f;
    bool isCloaked = false;
    bool isCorroded = false;
    bool isInfected = false;
    bool isVip = false;
    int8_t livesRemaining = -1;
    bool isBipodBraced = false;
    bool sensorRevealed = false;
    float flowMomentum = 0.0f;
    float stimOverdriveTimer = 0.0f;
    float empDisruptedTimer = 0.0f;
    float flashAlpha = 0.0f;
    uint32_t killstreak = 0;
    ScorestreakState scorestreaks{};
    bool buyAllowed = false;
    float buyPhaseRemainingSec = 0.0f;
    uint8_t activeFireMode = 0;
    float tacticalBattery = 1.0f;
    bool tacticalBatteryLocked = false;
    uint8_t perkMask = 0;
    std::string interactPromptText;
};

struct MatchWorldView {
    uint32_t activeMutatorFlags = 0;
    uint32_t currentWave = 1;
    std::string bannerText;
    float bannerTimer = 0.0f;
    bool reconDroneActive = false;
    glm::vec3 reconDronePos{0.0f};
    uint8_t reconDroneTeam = 0;
    float reconDroneYawDeg = 0.0f;
    LocalHitNotice lastHit{};
    LocalPickupNotice lastPickupNotice{};
    std::vector<FloatingDamagePopup> damagePopups;
    TacticalPingState tacticalPing{};
    SndBombState sndBomb{};
    std::vector<DominationZoneState> domZones;
    std::array<FlagState, 2> flags{};
    std::vector<WorldPickupState> worldPickups;
    std::vector<PropVisualState> destructibles;
    std::vector<DeployableGadgetVisualState> deployableGadgets;
    std::vector<ProjectileVisualState> projectiles;
    std::vector<BulletVisualState> activeBullets;
    std::vector<ClimbableLadder> ladders;
    std::vector<JumpPadState> jumpPads;
    std::vector<ZiplineState> ziplines;
    glm::vec3 powerSwitchPos{0.0f};
    bool hasPowerSwitch = false;
    bool powerSwitchReady = false;
    float blackoutRemainingSec = 0.0f;
    float weatherSquallRemainingSec = 0.0f;
    uint8_t weatherSquallKind = 0;
    FieldBountyState bounty{};
    std::vector<RangeTargetVisualState> rangeTargets;
    FiringRangeTelemetryState firingRange{};
    LocalPlayerOverlayState local{};
};

struct ActorSnapshot {
    uint32_t actorId = 0;
    uint8_t teamId = 0; // 0 = Blue/Player, 1 = Red/Enemy, 255 = FFA individual
    bool isLocalPlayer = false;
    bool isBot = false;
    bool alive = true;
    bool isCrouching = false;

    std::string displayName;
    glm::vec3 position{0.0f};
    float yawDeg = -90.0f;
    float pitchDeg = 0.0f;
    float health = 100.0f;
    float maxHealth = 100.0f;
    float armor = 50.0f;
    float maxArmor = 50.0f;
    uint8_t armorTier = 1;

    std::string weaponId = "ar_m4";
    std::string weaponModelPath;
    uint8_t weaponCategory = 0;
    float stridePhase = 0.0f;
    float planarSpeed = 0.0f;
    bool isMoving = false;
    bool isSprinting = false;
    bool isFiring = false;
    bool isReloading = false;
    uint32_t characterSkinIndex = 0;
    float leanAlpha = 0.0f;
    float deathElapsedSec = 0.0f;
    glm::vec3 lastAttackerPos{0.0f};
    float recentDamageTimer = 0.0f;
    bool hasBallisticShield = false;
    bool hasRagdollPose = false;
    glm::vec3 ragdollPosition{0.0f};
    glm::quat ragdollRotation{1.0f, 0.0f, 0.0f, 0.0f};

    // Advanced traversal / combat state (HUD, animation and remote presentation).
    bool isProne = false;
    bool isWallRunning = false;
    bool isMantling = false;
    bool isDowned = false;
    bool isCloaked = false;
    bool isCorroded = false;
    bool isInfected = false;
    bool isVip = false;
    uint8_t waveArchetype = 0; // 0=Standard, 1=Rusher, 2=Heavy, 3=Marksman, 4=JuggernautBoss
    int8_t livesRemaining = -1;
    bool isBipodBraced = false;
    bool sensorRevealed = false;
    uint8_t perkMask = 0;
    float suppression = 0.0f;     // 0..1
    float reviveProgress = 0.0f;  // 0..1
    float bleedOutRemainingSec = 0.0f;

    uint32_t kills = 0;
    uint32_t deaths = 0;
    uint32_t score = 0;
    int32_t credits = 800;
};

struct MatchSnapshot {
    std::string modeId;
    std::string modeName;
    std::string mapName;
    bool teamBased = true;
    bool allowPerspectiveSwitch = true;

    MatchPhase phase = MatchPhase::InProgress;
    float remainingTimeSeconds = 300.0f;
    uint32_t scoreLimit = 25;
    uint32_t teamScores[2]{0, 0};
    int32_t winningTeam = -1; // -1 = tie or FFA
    uint32_t winnerActorId = 0;

    int32_t hardpointZoneIndex = -1;
    float hardpointRotateRemainingSec = 0.0f;
    bool hardpointContested = false;
    float roundFreezeRemainingSec = 0.0f;
    float extractionProgress = 0.0f;

    std::vector<ActorSnapshot> actors;
    std::vector<gameplay::combat::KillFeedEntry> killFeed;
};

/// Authority abstraction separating local offline simulation from remote server authority.
class IGameAuthority {
public:
    virtual ~IGameAuthority() = default;

    [[nodiscard]] virtual bool IsLocalAuthority() const = 0;
    virtual void SubmitLocalInput(const engine::input::PlayerInputCmd& cmd) = 0;
    virtual void Step(float fixedDt) = 0;
    virtual void RequestRestart() = 0;
    virtual void ResetFiringRangeTelemetry() {}
    virtual void StartFiringRangeDrill(uint8_t /*drillMode*/) {}
    [[nodiscard]] virtual MatchSnapshot BuildSnapshot() const = 0;
    [[nodiscard]] virtual MatchWorldView BuildWorldView() const { return {}; }
    virtual std::vector<GameplayAudioEvent> DrainAudioEvents() { return {}; }
    virtual std::vector<GameplayVfxEvent> DrainVfxEvents() { return {}; }
    [[nodiscard]] virtual float LocalRecoilPitchDeg() const { return 0.0f; }
    [[nodiscard]] virtual float LocalRecoilYawDeg() const { return 0.0f; }
    [[nodiscard]] virtual bool ConsumeLocalShotShake() { return false; }
    [[nodiscard]] virtual float ConsumeLocalLandingImpact() { return 0.0f; }
    [[nodiscard]] virtual bool ConsumeLocalKillImpact() { return false; }
};

} // namespace gameplay::game_modes
