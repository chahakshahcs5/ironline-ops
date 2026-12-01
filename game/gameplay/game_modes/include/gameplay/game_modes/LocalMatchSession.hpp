#pragma once

#include "engine/animation/AnimationStateMachine.hpp"
#include "engine/assets/ModelData.hpp"
#include "engine/ecs/World.hpp"
#include "engine/physics/PhysicsWorld.hpp"
#include "engine/physics/RagdollSystem.hpp"
#include "engine/scene/MapConfig.hpp"
#include "gameplay/ai/BotBrain.hpp"
#include "gameplay/ai/NavMesh.hpp"
#include "gameplay/combat/CombatSystem.hpp"
#include "gameplay/game_modes/GameModeConfig.hpp"
#include "gameplay/game_modes/IGameAuthority.hpp"
#include "gameplay/game_modes/MutatorsCatalog.hpp"
#include "gameplay/game_modes/PickupCatalog.hpp"
#include "gameplay/game_modes/TheaterReplay.hpp"
#include "gameplay/player/CharacterController.hpp"
#include "gameplay/weapons/ThrowablesCatalog.hpp"
#include "gameplay/weapons/WeaponAttachments.hpp"
#include "gameplay/weapons/WeaponConfig.hpp"
#include "gameplay/weapons/WeaponInstance.hpp"

#include <Jolt/Physics/Body/BodyID.h>
#include <array>
#include <deque>
#include <entt/entt.hpp>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace gameplay::game_modes {

struct OfflineMatchSettings {
    std::string mapConfigPath = "maps/training_compound.json";
    std::string modeId = "tdm";
    std::string playerName = "Operator";
    std::string startingWeaponId = "ar_m4";
    std::string startingSidearmId = "pistol_p226";
    std::string startingMeleeId = "melee_knife";
    std::string operatorId = "vanguard";
    uint32_t operatorSkinIndex = 0; // 0..6 across real rigged Operator GLBs
    float operatorMaxHealth = 65.0f;
    float operatorMaxArmor = 25.0f;
    float operatorSpeedMult = 1.0f;
    float operatorReloadMult = 1.0f;
    float operatorCreditMult = 1.0f;
    float operatorHeadshotMult = 1.0f;
    uint8_t operatorAbility = 0; // gameplay::player::OperatorAbility
    float operatorAbilityCooldown = 18.0f;
    float operatorReviveSpeedMult = 1.0f;
    float operatorSuppressionResistMult = 1.0f;
    bool operatorHazardImmune = false;
    float operatorBlastResistMult = 1.0f;
    bool operatorSilentMovement = false;
    float operatorGadgetDamageMult = 1.0f;
    uint8_t perkMask = 0; // Bitmask from gameplay::progression::TacticalPerkFlags
    gameplay::weapons::EquippedAttachments attachments{};
    const gameplay::weapons::ThrowableDatabase* throwableDb = nullptr;
    uint32_t botCount = 5;
    gameplay::ai::BotDifficulty botDifficulty = gameplay::ai::BotDifficulty::Normal;
    bool friendlyFire = false; // when true, teammates can damage each other
    bool headlessServer = false; // when true, Init spawns bots only; human players join via AddRemoteHumanActor
    float durationOverrideSec = 0.0f; // optional > 0 override for dedicated server match length
    std::string mutatorPlaylistId = "standard";
    uint32_t mutatorFlags = 0; // gameplay::game_modes::MatchMutatorFlags bitmask
    float mutatorGravityScale = 1.0f;
    float mutatorDamageScale = 1.0f;
    float mutatorSpeedScale = 1.0f;
};

struct WeaponMatchTelemetry {
    uint32_t kills = 0;
    uint32_t headshots = 0;
    float damage = 0.0f;
};

struct LocalMatchTelemetry {
    uint32_t kills = 0;
    uint32_t headshots = 0;
    uint32_t shotgunKills = 0;
    uint32_t explosiveOrEmpHits = 0;
    uint32_t traversalActs = 0;
    uint32_t shotsFired = 0;
    uint32_t hits = 0;
    std::unordered_map<std::string, WeaponMatchTelemetry> weaponStats;
};

struct ActiveBullet {
    uint32_t id = 0;
    uint32_t ownerActorId = 0;
    uint8_t ownerTeam = 0;
    std::string ownerName;
    std::string weaponId;
    std::string weaponName;
    gameplay::weapons::WeaponCategory category = gameplay::weapons::WeaponCategory::AssaultRifle;
    glm::vec3 origin{0.0f};
    glm::vec3 position{0.0f};
    glm::vec3 velocity{0.0f};
    float distanceTraveled = 0.0f;
    float maxRangeMeters = 120.0f;
    float remainingLifeSec = 1.6f;
    float damageMult = 1.0f;
    float baseDamage = 28.0f;
    float minDamage = 14.0f;
    float damageFalloffStartMeters = 20.0f;
    float damageFalloffEndMeters = 75.0f;
    float headshotMultiplier = 1.8f;
    uint32_t killReward = 300;
    float rollRad = 0.0f;
    int penetrations = 0;
    bool ricocheted = false;
    bool isLocal = false;
    bool silenced = false;
    bool whizzedLocal = false;
    bool steppedInitialTick = false;
    uint8_t ammoKind = 0;
    float armorPenetration = 0.0f;
};

struct ActiveHazardZone {
    enum class Kind : uint8_t {
        Smoke = 0,
        Fire = 1,
        Decoy = 2,
        Corrosive = 3
    };
    Kind kind = Kind::Smoke;
    glm::vec3 position{0.0f};
    float radius = 4.2f;
    float remainingSec = 10.0f;
    float tickAccum = 0.0f;
    float vfxAccum = 0.0f;
    float decoyIntervalSec = 0.55f;
    uint32_t ownerActorId = 0;
    uint8_t ownerTeam = 0;
    std::string ownerName;
};

struct ReplayActorPose {
    uint32_t actorId = 0;
    uint8_t teamId = 0;
    bool alive = true;
    bool isCrouching = false;
    bool isProne = false;
    glm::vec3 position{0.0f};
    float yawDeg = 0.0f;
    float pitchDeg = 0.0f;
};

struct ReplayFrame {
    uint32_t simTick = 0;
    std::vector<ReplayActorPose> actors;
};

struct KillcamReplayClip {
    bool valid = false;
    uint32_t killerActorId = 0;
    uint32_t victimActorId = 0;
    std::string killerName;
    std::string weaponName;
    std::vector<ReplayFrame> frames;
};

struct MatchMvpSummary {
    bool valid = false;
    std::string mvpName;
    std::string highlightBadge;
    uint8_t mvpTeamId = 0;
    uint32_t kills = 0;
    uint32_t deaths = 0;
    uint32_t score = 0;
    uint32_t bestKillstreak = 0;
    uint32_t headshots = 0;
    PlayOfTheGameMeta potg{};
};

struct ExplosiveProjectile {
    uint32_t ownerActorId = 0;
    uint8_t ownerTeam = 0;
    std::string ownerName;
    std::string weaponName;
    std::string weaponId;
    ThrowableKind throwableKind = ThrowableKind::Frag;
    bool explodeOnImpact = false;
    bool isStickyC4 = false;
    bool stuck = false;
    bool isCrossbowBolt = false;
    bool isRocket = false;
    glm::vec3 position{0.0f};
    glm::vec3 velocity{0.0f};
    glm::vec3 forward{0.0f, 0.0f, -1.0f};
    float fuseRemainingSec = 1.6f;
    float maxDamage = 125.0f;
    float innerRadius = 2.0f;
    float outerRadius = 7.5f;
    float headshotMultiplier = 2.0f;
    float armorPenetration = 0.0f;
};

struct DestructiblePropState {
    enum class Kind : uint8_t {
        ExplosiveBarrel = 0,
        SupplyCrate = 1,
        BunkerDoor = 2,
        BreachPanel = 3,
        PropaneTank = 4,
        FireExtinguisher = 5,
        Generator = 6,
        SecurityCamera = 7
    };
    uint32_t id = 0;
    Kind kind = Kind::ExplosiveBarrel;
    glm::vec3 position{0.0f};
    glm::vec3 basePosition{0.0f};
    glm::vec3 halfExtents{0.38f, 0.55f, 0.38f};
    float hp = 45.0f;
    float maxHp = 45.0f;
    bool destroyed = false;
    bool doorOpen = false;
    float sensorAccum = 0.0f;
    JPH::BodyID bodyId;
};

struct DeployableGadgetState {
    uint32_t id = 0;
    uint32_t ownerActorId = 0;
    uint8_t ownerTeam = 0;
    std::string ownerName;
    GadgetKind kind = GadgetKind::SentryTurret;
    glm::vec3 position{0.0f};
    glm::vec3 halfExtents{0.42f, 0.58f, 0.42f};
    float yawDeg = 0.0f;
    float hp = 160.0f;
    float maxHp = 160.0f;
    float armTimer = 1.0f;
    float remainingSec = 35.0f;
    float empDisabledSec = 0.0f;
    float fireCooldown = 0.0f;
    float firingFlashTimer = 0.0f;
    float auraAccum = 0.0f;
    JPH::BodyID bodyId;
};

struct RangeTargetState {
    uint32_t id = 0;
    glm::vec3 anchorPos{0.0f};
    glm::vec3 position{0.0f};
    glm::vec3 strafeAxis{1.0f, 0.0f, 0.0f};
    float yawDeg = 0.0f;
    float laneDistanceMeters = 10.0f;
    float hp = 100.0f;
    float maxHp = 100.0f;
    float firstHitTimeSec = -1.0f;
    float respawnTimer = 0.0f;
    float knockAngleDeg = 0.0f;
    bool knockedDown = false;
    bool moving = false;
    float moveAmplitude = 0.0f;
    float moveSpeed = 0.0f;
    float movePhase = 0.0f;
    JPH::BodyID bodyBodyId;
    JPH::BodyID headBodyId;
};

struct SimActor {
    uint32_t actorId = 0;
    uint8_t teamId = 0;
    bool isBot = false;
    uint32_t characterSkinIndex = 0;
    entt::entity entity = entt::null;

    gameplay::player::CharacterController controller;
    gameplay::combat::HealthArmorState combat;
    gameplay::weapons::WeaponInstance weapon;
    std::array<gameplay::weapons::WeaponInstance, 3> slotWeapons{};
    uint8_t activeSlot = 0; // 0 = Primary, 1 = Sidearm, 2 = Knife
    uint32_t grenadesRemaining = 2;
    std::array<uint32_t, 6> throwableCounts{2, 1, 1, 0, 1, 0}; // Frag, Smoke, Flash, Molotov, Decoy, Emp
    uint8_t selectedThrowable = 0;
    uint32_t spareArmorPlates = 1;
    uint32_t c4Charges = 0;
    GadgetKind heldGadget = GadgetKind::None;
    uint32_t gadgetCharges = 0;
    bool hasBallisticShield = false;
    float ballisticShieldHp = 0.0f;
    float abilityCooldown = 0.0f;
    float abilityActiveTimer = 0.0f;
    float abilityShieldTimer = 0.0f;
    float cloakTimer = 0.0f;
    float corrosiveSlowTimer = 0.0f;
    float sensorRevealTimer = 0.0f;
    bool isBipodBraced = false;
    float jumpPadCooldown = 0.0f;
    bool onZipline = false;
    uint32_t activeZiplineId = 0;
    float ziplineT = 0.0f;
    bool ziplineForward = true;
    int8_t livesRemaining = -1;
    bool isInfected = false;
    bool isAlphaInfected = false;
    bool isVip = false;
    uint8_t waveArchetype = 0; // 0=Standard, 1=Rusher, 2=Heavy, 3=Marksman, 4=Boss
    float roleSpeedMult = 1.0f;
    std::string boughtPrimaryId;
    float empDisruptedTimer = 0.0f;
    float stimOverdriveTimer = 0.0f;
    float flowMomentum = 0.0f;
    float flowDecayDelayTimer = 0.0f;
    int32_t credits = 1200;
    float flashBlindTimer = 0.0f;
    float spawnElapsedSec = 0.0f;
    float deathElapsedSec = 0.0f;
    float leanAlpha = 0.0f;
    bool isCookingGrenade = false;
    float grenadeCookTimer = 0.0f;
    float grenadeCookFuseSec = 2.4f;
    engine::animation::AnimationStateMachine anim;
    std::unique_ptr<gameplay::ai::BotBrain> botBrain;

    JPH::BodyID torsoHitboxBody;
    JPH::BodyID headHitboxBody;
    JPH::BodyID limbHitboxBody;

    float respawnTimer = 0.0f;
    float recentFireTimer = 0.0f;
    uint32_t kills = 0;
    uint32_t deaths = 0;
    uint32_t score = 0;
    uint32_t killstreak = 0;
    uint32_t bestKillstreak = 0;
    uint32_t lastKilledByActorId = 0;
    uint32_t nemesisActorId = 0;
    uint32_t gunGameTier = 0;

    // Multi-player / per-actor server & operator state
    engine::input::PlayerInputCmd pendingInput{};
    uint32_t clientRttMs = 0;
    std::string operatorId = "vanguard";
    float operatorMaxHealth = 65.0f;
    float operatorMaxArmor = 25.0f;
    float operatorSpeedMult = 1.0f;
    float operatorReloadMult = 1.0f;
    float operatorCreditMult = 1.0f;
    float operatorHeadshotMult = 1.0f;
    uint8_t operatorAbility = 0;
    float operatorAbilityCooldown = 18.0f;
    float operatorReviveSpeedMult = 1.0f;
    float operatorSuppressionResistMult = 1.0f;
    bool operatorHazardImmune = false;
    float operatorBlastResistMult = 1.0f;
    bool operatorSilentMovement = false;
    float operatorGadgetDamageMult = 1.0f;
    uint8_t perkMask = 0;
    float tacticalBattery = 1.0f;
    bool tacticalBatteryLocked = false;
    float batteryDrainRate = 0.0f; // set by local client state each tick
    gameplay::weapons::EquippedAttachments equippedAttachments{};
    std::array<bool, 4> scorestreaksAvailable{false, false, false, false};
    float uavPersonalRemainingSec = 0.0f;
    bool isAds = false;
    LocalHitNotice lastHitNotice{};
    uint32_t hitNoticeSeq = 0;
    std::vector<FloatingDamagePopup> damagePopups;
    LocalPickupNotice lastPickupNotice{};
    uint32_t pickupNoticeSeq = 0;
    float pendingRecoilPitch = 0.0f;
    float pendingRecoilYaw = 0.0f;
    bool pendingShotShake = false;
    bool pendingKillImpact = false;
    float pendingLandingImpact = 0.0f;
};

struct RemoteHumanActorSpec {
    std::string displayName = "Operator";
    uint8_t teamId = 0;
    std::string weaponId = "ar_m4";
    std::string sidearmId = "pistol_p226";
    std::string meleeId = "melee_knife";
    std::string operatorId = "vanguard";
    uint32_t skinIndex = 0;
    float maxHealth = 65.0f;
    float maxArmor = 25.0f;
    float speedMult = 1.0f;
    float reloadMult = 1.0f;
    float creditMult = 1.0f;
    float headshotMult = 1.0f;
    uint8_t ability = 0;
    float abilityCooldown = 18.0f;
    float reviveSpeedMult = 1.0f;
    float suppressionResistMult = 1.0f;
    bool hazardImmune = false;
    float blastResistMult = 1.0f;
    bool silentMovement = false;
    float gadgetDamageMult = 1.0f;
    uint8_t perkMask = 0;
    uint8_t botArchetype = 0;
    gameplay::weapons::EquippedAttachments attachments{};
};

struct HitboxHistoryEntry {
    uint32_t actorId = 0;
    bool alive = false;
    glm::vec3 torsoPos{0.0f};
    glm::vec3 headPos{0.0f};
    glm::vec3 limbPos{0.0f};
};

struct HitboxHistoryFrame {
    uint32_t simTick = 0;
    std::vector<HitboxHistoryEntry> actors;
};

/// Local offline implementation of IGameAuthority running the shared
/// physics, character, weapon, combat, AI bot, and tactical game mode rules.
class LocalMatchSession final : public IGameAuthority {
public:
    bool Init(
        const OfflineMatchSettings& settings,
        const engine::scene::MapConfig& mapConfig,
        const engine::assets::ModelData& mapModel,
        const GameModeDefinition& modeDef,
        const gameplay::weapons::WeaponDatabase& weaponDb,
        const gameplay::weapons::AttachmentDatabase* attachmentDb = nullptr);
    void Shutdown();

    [[nodiscard]] bool IsLocalAuthority() const override { return !m_settings.headlessServer; }
    void SubmitLocalInput(const engine::input::PlayerInputCmd& cmd) override;
    void Step(float fixedDt) override;
    void RequestRestart() override;
    void ResetFiringRangeTelemetry() override;
    [[nodiscard]] MatchSnapshot BuildSnapshot() const override;
    [[nodiscard]] MatchWorldView BuildWorldView() const override;

    // Multi-actor / Headless Server Control API
    uint32_t AddRemoteHumanActor(const RemoteHumanActorSpec& spec);
    void RemoveActor(uint32_t actorId);
    void SubmitActorInput(uint32_t actorId, const engine::input::PlayerInputCmd& cmd, uint32_t rttMs = 0);
    [[nodiscard]] uint8_t PickBalancedTeam() const;
    void SetLagRewindConfig(bool enabled, uint32_t tickRateHz = 60, float maxRewindMs = 250.0f);
    [[nodiscard]] SimActor* FindActor(uint32_t actorId);
    [[nodiscard]] const SimActor* FindActor(uint32_t actorId) const;
    [[nodiscard]] float TeamUavRemainingSec(uint8_t teamId) const {
        return (teamId < 2) ? m_teamUavRemainingSec[teamId] : 0.0f;
    }
    [[nodiscard]] float ActorUavRemainingSec(const SimActor& actor) const;
    [[nodiscard]] MatchPhase Phase() const { return m_phase; }
    [[nodiscard]] uint32_t SimTick() const { return m_simTick; }
    [[nodiscard]] int32_t WinningTeam() const { return m_winningTeam; }
    [[nodiscard]] uint32_t TeamScore(uint8_t teamId) const { return (teamId < 2) ? m_teamScores[teamId] : 0u; }
    [[nodiscard]] float RemainingTimeSec() const { return m_remainingTimeSec; }
    [[nodiscard]] const GameModeDefinition& ModeDef() const { return m_mode; }
    [[nodiscard]] const engine::scene::MapConfig& MapConfigRef() const { return m_mapConfig; }
    [[nodiscard]] const gameplay::combat::CombatSystem& Combat() const { return m_combat; }
    [[nodiscard]] const OfflineMatchSettings& Settings() const { return m_settings; }

    void SetLocalWeapon(const std::string& weaponId);
    void SetLocalAttachments(const gameplay::weapons::EquippedAttachments& attachments);
    void SetLocalOperator(
        const std::string& operatorId,
        uint32_t skinIndex,
        float maxHealth,
        float maxArmor,
        float speedMult,
        float reloadMult,
        float creditMult,
        float headshotMult,
        uint8_t ability = 0,
        float abilityCooldown = 18.0f,
        float reviveSpeedMult = 1.0f,
        float suppressionResistMult = 1.0f,
        bool hazardImmune = false,
        float blastResistMult = 1.0f,
        bool silentMovement = false,
        float gadgetDamageMult = 1.0f);

    bool SetActorWeapon(uint32_t actorId, const std::string& weaponId);
    bool SetActorAttachments(uint32_t actorId, const gameplay::weapons::EquippedAttachments& attachments);
    bool SetActorOperator(const RemoteHumanActorSpec& spec, uint32_t actorId);
    void SetLocalPerks(uint8_t perkMask);
    bool SetActorPerks(uint32_t actorId, uint8_t perkMask);
    void SetLocalBatteryUsage(bool flashlightOn, bool thermalOn);

    // Tactical Economy, Equipment & Buy Menu API
    [[nodiscard]] bool IsBuyAllowedForLocal() const;
    [[nodiscard]] bool IsBuyAllowedForActor(uint32_t actorId) const;
    [[nodiscard]] float BuyPhaseRemainingSec() const { return m_buyPhaseRemainingSec; }
    [[nodiscard]] float RoundFreezeRemainingSec() const { return m_roundFreezeRemainingSec; }
    [[nodiscard]] float ExtractionProgress() const { return m_extractionProgress; }
    bool TryBuyWeapon(const std::string& weaponId);
    bool TryBuyArmor(gameplay::combat::ArmorTier tier);
    bool TryBuyThrowable(ThrowableKind kind);
    bool TryBuyAttachment(const std::string& attachmentId);
    bool TryBuyArmorPlate();
    bool TryBuyC4Satchel();
    bool TryBuyBallisticShield();
    bool TryBuyGadget(GadgetKind kind);
    bool TryBuyWeaponForActor(uint32_t actorId, const std::string& weaponId);
    bool TryBuyArmorForActor(uint32_t actorId, gameplay::combat::ArmorTier tier);
    bool TryBuyThrowableForActor(uint32_t actorId, ThrowableKind kind);
    bool TryBuyAttachmentForActor(uint32_t actorId, const std::string& attachmentId);
    bool TryBuyArmorPlateForActor(uint32_t actorId);
    bool TryBuyC4SatchelForActor(uint32_t actorId);
    bool TryBuyBallisticShieldForActor(uint32_t actorId);
    bool TryBuyGadgetForActor(uint32_t actorId, GadgetKind kind);
    bool TryUseArmorPlateForLocal();
    bool TryPlantC4ForLocal();
    bool TryDetonateC4ForLocal();
    bool TryDeployGadgetForLocal();
    void CycleThrowableForLocal();
    bool ActivateScorestreak(uint8_t slot); // 1=UAV, 2=CarePackage, 3=Airstrike
    void IssueSquadOrder(gameplay::ai::BotSquadOrder order);
    void IssueQuickCallout(uint8_t slot); // 1..6 radial quick-chat ping sector

    [[nodiscard]] const SimActor* LocalPlayer() const;
    [[nodiscard]] float LocalFlashAlpha() const;
    [[nodiscard]] float LocalFlowMomentum() const;
    [[nodiscard]] const ScorestreakState& Scorestreaks() const { return m_scorestreaks; }
    [[nodiscard]] const SndBombState& SndBomb() const { return m_sndBomb; }
    [[nodiscard]] const TacticalPingState& TacticalPing() const { return m_tacticalPing; }
    [[nodiscard]] uint32_t CurrentWave() const { return m_currentWave; }
    [[nodiscard]] const std::string& BannerText() const { return m_bannerText; }
    [[nodiscard]] float BannerTimer() const { return m_bannerTimer; }
    [[nodiscard]] float ConsumeLocalLandingImpact() override;
    [[nodiscard]] bool ConsumeLocalKillImpact() override;
    [[nodiscard]] gameplay::ai::BotSquadOrder ActiveSquadOrder() const { return m_activeSquadOrder; }
    [[nodiscard]] const std::vector<DestructiblePropState>& Destructibles() const { return m_destructibles; }
    void DamageDestructible(uint32_t propId, float dmg, uint32_t attackerId, uint8_t attackerTeam, const std::string& attackerName);
    [[nodiscard]] const std::vector<DeployableGadgetState>& DeployableGadgets() const { return m_gadgets; }
    [[nodiscard]] const std::vector<RangeTargetState>& RangeTargets() const { return m_rangeTargets; }
    [[nodiscard]] const FiringRangeTelemetryState& FiringRangeTelemetry() const { return m_rangeTelemetry; }
    [[nodiscard]] bool IsFiringRange() const { return m_mode.id == "firing_range"; }
    void StartFiringRangeDrill(uint8_t drillMode) override;
    [[nodiscard]] const PlayOfTheGameMeta& PlayOfTheGame() const { return m_potg; }
    [[nodiscard]] const FieldBountyState& ActiveFieldBounty() const { return m_fieldBounty; }
    [[nodiscard]] const std::vector<ClimbableLadder>& Ladders() const { return m_ladders; }
    [[nodiscard]] const std::vector<JumpPadState>& JumpPads() const { return m_jumpPads; }
    [[nodiscard]] const std::vector<ZiplineState>& Ziplines() const { return m_ziplines; }
    [[nodiscard]] float BlackoutRemainingSec() const { return m_blackoutRemainingSec; }
    [[nodiscard]] float WeatherSquallRemainingSec() const { return m_weatherSquallRemainingSec; }
    [[nodiscard]] uint8_t WeatherSquallKind() const { return m_weatherSquallKind; }
    [[nodiscard]] const glm::vec3& PowerSwitchPos() const { return m_powerSwitchPos; }
    [[nodiscard]] bool HasPowerSwitch() const { return m_hasPowerSwitch; }
    [[nodiscard]] const std::vector<std::unique_ptr<SimActor>>& Actors() const { return m_actors; }
    [[nodiscard]] const engine::physics::PhysicsWorld& Physics() const { return m_physics; }
    [[nodiscard]] const gameplay::ai::NavMesh& GetNavMesh() const { return m_navMesh; }
    [[nodiscard]] const LocalHitNotice& LastLocalHit() const { return m_localHitNotice; }
    [[nodiscard]] const std::vector<FloatingDamagePopup>& FloatingDamagePopups() const { return m_damagePopups; }
    [[nodiscard]] const PickupDatabase& PickupsCatalog() const { return m_pickupDb; }
    [[nodiscard]] uint32_t ActiveMutatorFlags() const { return m_activeMutatorFlags; }
    [[nodiscard]] const LocalMatchTelemetry& LocalTelemetry() const { return m_localTelemetry; }
    [[nodiscard]] float LocalRecoilPitchDeg() const override { return m_pendingRecoilPitch; }
    [[nodiscard]] float LocalRecoilYawDeg() const override { return m_pendingRecoilYaw; }
    [[nodiscard]] bool ConsumeLocalShotShake() override;
    [[nodiscard]] bool LocalIsAds() const { return m_localIsAds; }

    [[nodiscard]] const std::vector<DominationZoneState>& DominationZones() const { return m_domZones; }
    [[nodiscard]] int32_t HardpointZoneIndex() const {
        return ((m_mode.id == "hardpoint" || m_mode.id == "extraction") && !m_domZones.empty())
            ? static_cast<int32_t>(m_hardpointIndex % m_domZones.size())
            : -1;
    }
    [[nodiscard]] float HardpointRotateRemainingSec() const { return m_hardpointRotateRemainingSec; }
    [[nodiscard]] bool HardpointContested() const { return m_hardpointContested; }
    [[nodiscard]] const FlagState (&Flags() const)[2] { return m_flags; }
    [[nodiscard]] const std::vector<ExplosiveProjectile>& Projectiles() const { return m_projectiles; }
    [[nodiscard]] const std::vector<ActiveBullet>& ActiveBullets() const { return m_bullets; }
    [[nodiscard]] const std::vector<ActiveHazardZone>& HazardZones() const { return m_hazards; }
    [[nodiscard]] const std::vector<WorldPickupState>& WorldPickups() const { return m_worldPickups; }
    [[nodiscard]] const LocalPickupNotice& LastPickupNotice() const { return m_localPickupNotice; }
    [[nodiscard]] const KillcamReplayClip& LastKillcamClip() const { return m_lastKillcamClip; }
    [[nodiscard]] TheaterReplayClip BuildTheaterReplayClip() const;
    [[nodiscard]] const engine::physics::RagdollSystem& Ragdolls() const { return m_ragdolls; }
    [[nodiscard]] MatchMvpSummary ComputeMvpSummary() const;
    std::vector<GameplayAudioEvent> DrainAudioEvents() override;
    std::vector<GameplayVfxEvent> DrainVfxEvents() override;

private:
    std::unique_ptr<SimActor> CreateActorInternal(
        uint32_t id,
        uint8_t team,
        bool isBot,
        const RemoteHumanActorSpec& spec);
    void SpawnActor(SimActor& actor);
    void InitWorldPickups();
    void InitWorldProps();
    void ClearDeployableGadgets();
    bool TryDeployGadgetForActor(SimActor& actor);
    void DamageDeployableGadget(uint32_t gadgetId, float dmg, uint32_t attackerId, uint8_t attackerTeam, const std::string& attackerName);
    void StepDeployableGadgets(float fixedDt);
    void ClearRangeTargets();
    void InitRangeTargets();
    void StepFiringRange(float fixedDt);
    void DamageRangeTarget(
        uint32_t targetId,
        bool isHead,
        float dmg,
        const glm::vec3& hitPos,
        float distanceMeters,
        uint32_t attackerId,
        gameplay::weapons::WeaponCategory category);
    void RecordLocalWeaponDamage(const std::string& weaponId, float dmg);
    void RecordLocalWeaponKill(const std::string& weaponId, bool headshot);
    void ApplyRadialBlast(
        const glm::vec3& center,
        float innerRadius,
        float outerRadius,
        float maxDamage,
        uint32_t ownerActorId,
        uint8_t ownerTeam,
        const std::string& ownerName,
        const std::string& weaponName);
    void SpawnCashDropAt(const glm::vec3& pos);
    void StepWorldPickups(float fixedDt);
    void StepHazardZones(float fixedDt);
    void SwitchLoadoutSlot(SimActor& actor, uint8_t slotIndex);
    void ThrowQuickGrenade(SimActor& actor, float cookedElapsedSec = 0.0f);
    void DetonateProjectile(const ExplosiveProjectile& proj);
    bool LineBlockedBySmoke(const glm::vec3& a, const glm::vec3& b) const;
    void SyncHitboxBodies(SimActor& actor);
    void RecordHitboxHistoryFrame();
    void ApplyLagRewind(uint32_t rewindTicks, uint32_t shooterId);
    void RestoreLatestHitboxes();
    void ResolveWeaponShot(
        SimActor& shooter,
        const gameplay::weapons::WeaponStepResult& shotRes,
        float fixedDt);
    void ApplyProjectileActorHit(
        uint32_t targetActorId,
        gameplay::combat::HitZone hitZone,
        float rawDamage,
        float hitTotalDist,
        const glm::vec3& hitPoint,
        const glm::vec3& hitNormal,
        const glm::vec3& curDir,
        const glm::vec3& shotOrigin,
        uint32_t ownerActorId,
        uint8_t ownerTeam,
        const std::string& ownerName,
        const std::string& weaponId,
        const std::string& weaponName,
        gameplay::weapons::WeaponCategory category,
        uint8_t ammoKind,
        float armorPenetration,
        uint32_t killReward);
    bool StepSingleBullet(ActiveBullet& b, float fixedDt);
    void StepBullets(float fixedDt);
    void StepProjectiles(float fixedDt);
    void StepModeObjectives(float fixedDt);
    void StartNewSndRound(int winningRoundTeam = -1);
    void ConfigureGunfightRound();
    void AssignVipForRound(uint32_t roundIdx);
    void ApplyInfectionRole(SimActor& actor, bool isAlpha);
    void SetupOneInChamberActor(SimActor& actor);
    void AssignWaveBotArchetype(SimActor& bot, uint32_t wave, size_t botIndex);
    void SpawnWeaponDropAt(const glm::vec3& pos, const gameplay::weapons::WeaponInstance& wep);
    bool TrySwapDroppedWeapon(SimActor& actor);
    bool TryUseArenaInteractables(SimActor& actor);
    [[nodiscard]] bool HasBipodBracing(const SimActor& actor) const;
    [[nodiscard]] bool IsRoundBasedMode() const {
        return m_mode.id == "snd" || m_mode.id == "tactical_econ" ||
               m_mode.id == "gunfight" || m_mode.id == "vip_escort";
    }
    [[nodiscard]] bool IsReviveEnabled() const { return m_mode.teamBased && !IsRoundBasedMode() && m_mode.id != "infection"; }
    void ApplyKillProgression(SimActor& killer);
    void HandleActorDeath(SimActor* killer, SimActor& victim, uint32_t creditReward, bool awardTeamScore);
    void EmitActorHitFeedback(
        uint32_t attackerActorId,
        const glm::vec3& worldPos,
        float damage,
        float distance,
        bool headshot,
        bool armorBroken,
        bool killed,
        gameplay::weapons::WeaponCategory category);
    void EmitActorPickupNotice(SimActor& actor, WorldPickupKind kind, const std::string& text, float durationSec = 1.8f);
    bool TryUseArmorPlateForActor(SimActor& actor);
    bool TryPlantC4ForActor(SimActor& actor);
    bool TryDetonateC4ForActor(SimActor& actor);
    void CycleThrowableForActor(SimActor& actor);
    bool ActivateScorestreakForActor(SimActor& actor, uint8_t slot);
    void IssueSquadOrderForActor(SimActor& actor, gameplay::ai::BotSquadOrder order);
    void IssueQuickCalloutForActor(SimActor& actor, uint8_t slot);
    void TryMeleeOrFinisher(SimActor& attacker, bool pressed);
    void StepDownedAndRevive(SimActor& actor, float fixedDt);
    void TryActivateAbility(SimActor& actor);
    engine::scene::SpawnPoint PickSafeSpawn(uint8_t teamId) const;
    void CheckVictoryConditions();
    [[nodiscard]] bool IsLocalActorId(uint32_t actorId) const {
        return !m_settings.headlessServer && actorId == m_localActorId;
    }

    OfflineMatchSettings m_settings{};
    bool m_friendlyFire = false;
    engine::scene::MapConfig m_mapConfig{};
    GameModeDefinition m_mode{};
    gameplay::player::CharacterMovementConfig m_moveCfg{};
    const gameplay::weapons::WeaponDatabase* m_weaponDb = nullptr;
    const gameplay::weapons::AttachmentDatabase* m_attachmentDb = nullptr;
    const gameplay::weapons::ThrowableDatabase* m_throwableDb = nullptr;
    gameplay::weapons::ThrowableDatabase m_ownedThrowableDb;
    PickupDatabase m_pickupDb;
    std::vector<std::string> m_weaponRotation{
        "ar_m4", "ar_scar", "smg_mp5", "smg_uzi_silenced", "shotgun_m870", "sniper_awm", "sniper_dmr", "lmg_m249", "pistol_silenced"
    };
    std::vector<std::string> m_gunGameLadder{
        "ar_m4", "smg_mp5", "shotgun_m870", "lmg_m249", "sniper_awm", "pistol_p226"
    };

    engine::ecs::World m_ecsWorld;
    engine::physics::PhysicsWorld m_physics;
    engine::physics::RagdollSystem m_ragdolls;
    gameplay::ai::NavMesh m_navMesh;
    gameplay::combat::CombatSystem m_combat;

    std::vector<std::unique_ptr<SimActor>> m_actors;
    uint32_t m_localActorId = 1;
    uint32_t m_nextActorId = 1;
    std::vector<DominationZoneState> m_domZones;
    FlagState m_flags[2]{};
    std::vector<ExplosiveProjectile> m_projectiles;
    std::vector<ActiveBullet> m_bullets;
    uint32_t m_nextBulletId = 1;
    std::vector<ActiveHazardZone> m_hazards;
    std::vector<WorldPickupState> m_worldPickups;
    std::vector<DestructiblePropState> m_destructibles;
    std::vector<DeployableGadgetState> m_gadgets;
    std::vector<RangeTargetState> m_rangeTargets;
    FiringRangeTelemetryState m_rangeTelemetry{};
    struct RangeDamageSample {
        float timeSec = 0.0f;
        float damage = 0.0f;
    };
    std::vector<RangeDamageSample> m_rangeDpsSamples;
    float m_rangeClockSec = 0.0f;
    std::vector<ClimbableLadder> m_ladders;
    std::vector<JumpPadState> m_jumpPads;
    std::vector<ZiplineState> m_ziplines;
    glm::vec3 m_powerSwitchPos{0.0f};
    bool m_hasPowerSwitch = false;
    float m_blackoutRemainingSec = 0.0f;
    float m_powerSwitchCooldownSec = 0.0f;
    float m_weatherSquallRemainingSec = 0.0f;
    uint8_t m_weatherSquallKind = 0;
    bool m_weatherSquallTriggered = false;
    SndBombState m_sndBomb{};
    ScorestreakState m_scorestreaks{};
    float m_teamUavRemainingSec[2]{0.0f, 0.0f};
    bool m_reconDroneActive = false;
    uint32_t m_reconDroneOwnerId = 0;
    uint8_t m_reconDroneTeam = 0;
    glm::vec3 m_reconDronePos{0.0f};
    float m_reconDroneYawDeg = 0.0f;
    float m_reconDroneRemainingSec = 0.0f;
    float m_reconDroneScanAccum = 0.0f;
    TacticalPingState m_tacticalPing{};
    uint32_t m_currentWave = 1;
    float m_waveBreakTimer = 0.0f;
    uint32_t m_multiKillCount = 0;
    float m_multiKillWindowTimer = 0.0f;
    bool m_overtimeUsed = false;
    bool m_dynamicEventFired = false;
    std::string m_bannerText;
    float m_bannerTimer = 0.0f;
    float m_pendingLandingImpact = 0.0f;
    gameplay::ai::BotSquadOrder m_activeSquadOrder = gameplay::ai::BotSquadOrder::Autonomous;
    std::vector<GameplayAudioEvent> m_audioEvents;
    std::vector<GameplayVfxEvent> m_vfxEvents;
    float m_domTickAccum = 0.0f;
    uint32_t m_hardpointIndex = 0;
    float m_hardpointRotateRemainingSec = 45.0f;
    bool m_hardpointContested = false;
    float m_buyPhaseRemainingSec = 0.0f;
    float m_roundFreezeRemainingSec = 0.0f;
    uint32_t m_teamLossStreaks[2]{0, 0};
    float m_extractionProgress = 0.0f;
    float m_extractionDropTimer = 0.0f;
    float m_extractionResetTimer = 0.0f;
    bool m_lastSurvivorActivated = false;
    uint32_t m_nextPickupId = 100;
    uint32_t m_nextPropId = 500;
    uint32_t m_nextGadgetId = 1;

    bool m_lagRewindEnabled = false;
    uint32_t m_serverTickRateHz = 60;
    float m_maxLagRewindMs = 250.0f;
    std::deque<HitboxHistoryFrame> m_hitboxHistory;

    engine::input::PlayerInputCmd m_pendingLocalInput{};
    bool m_localIsAds = false;
    float m_pendingRecoilPitch = 0.0f;
    float m_pendingRecoilYaw = 0.0f;
    bool m_pendingShotShake = false;
    bool m_pendingKillImpact = false;
    uint32_t m_activeMutatorFlags = 0;
    LocalMatchTelemetry m_localTelemetry{};
    LocalHitNotice m_localHitNotice{};
    LocalPickupNotice m_localPickupNotice{};
    std::vector<FloatingDamagePopup> m_damagePopups;
    uint32_t m_nextPopupId = 1;
    std::deque<ReplayFrame> m_replayHistory;
    KillcamReplayClip m_lastKillcamClip{};
    TheaterReplayClip m_theaterClip{};
    FieldBountyState m_fieldBounty{};
    float m_bountySpawnCooldown = 18.0f;
    struct PotgKillSample {
        float timeSec = 0.0f;
        uint32_t actorId = 0;
        std::string killerName;
        std::string weaponName;
        uint32_t points = 100;
    };
    std::vector<PotgKillSample> m_potgSamples;
    PlayOfTheGameMeta m_potg{};

    void RecordTheaterEvent(const std::string& kind, uint32_t actorId, uint32_t targetId, const std::string& label);

    MatchPhase m_phase = MatchPhase::InProgress;
    float m_remainingTimeSec = 300.0f;
    uint32_t m_teamScores[2]{0, 0};
    int32_t m_winningTeam = -1;
    uint32_t m_winnerActorId = 0;
    uint32_t m_simTick = 0;
};

} // namespace gameplay::game_modes
