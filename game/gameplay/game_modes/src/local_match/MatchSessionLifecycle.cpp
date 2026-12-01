#include "gameplay/game_modes/LocalMatchSession.hpp"
#include "gameplay/player/OperatorCatalog.hpp"
#include "local_match/LocalMatchTags.hpp"
#include "engine/core/Log.hpp"
#include "engine/ecs/Components.hpp"
#include "engine/physics/PhysicsLayers.hpp"

#include <Jolt/Physics/Body/BodyInterface.h>
#include <algorithm>
#include <cmath>
#include <limits>

namespace gameplay::game_modes {

using detail::kStaticSurfaceTag;
using detail::MakeHitboxKey;

bool LocalMatchSession::Init(
    const OfflineMatchSettings& settings,
    const engine::scene::MapConfig& mapConfig,
    const engine::assets::ModelData& mapModel,
    const GameModeDefinition& modeDef,
    const gameplay::weapons::WeaponDatabase& weaponDb,
    const gameplay::weapons::AttachmentDatabase* attachmentDb) {
    Shutdown();

    m_settings = settings;
    m_friendlyFire = settings.friendlyFire;
    m_mapConfig = mapConfig;
    m_mode = modeDef;
    m_weaponDb = &weaponDb;
    m_attachmentDb = attachmentDb;
    if (settings.throwableDb) {
        m_throwableDb = settings.throwableDb;
    } else {
        m_ownedThrowableDb.LoadFromVfs("config/throwables.json");
        m_throwableDb = &m_ownedThrowableDb;
    }
    m_pickupDb.LoadFromVfs("config/pickups.json");
    m_activeMutatorFlags = settings.mutatorFlags;
    m_localTelemetry = LocalMatchTelemetry{};
    m_moveCfg = gameplay::player::CharacterMovementConfig::LoadFromVfs("config/movement.json");
    if (HasMutator(m_activeMutatorFlags, MatchMutatorFlags::LowGravity)) {
        m_moveCfg.gravity *= std::clamp(settings.mutatorGravityScale < 0.99f ? settings.mutatorGravityScale : 0.48f, 0.25f, 1.0f);
        m_moveCfg.jumpVelocity *= 1.15f;
    } else if (settings.mutatorGravityScale > 0.25f && settings.mutatorGravityScale != 1.0f) {
        m_moveCfg.gravity *= settings.mutatorGravityScale;
    }

    if (!m_physics.Init()) {
        ENGINE_ERROR("LocalMatchSession: PhysicsWorld init failed");
        return false;
    }
    m_physics.CreateStaticCollidersFromModel(mapModel);

    // Register matching static Jolt colliders for cover vehicles, Jersey barriers, barrels, and crates
    {
        const float hx = std::max(20.0f, (mapConfig.boundsMax.x - mapConfig.boundsMin.x) * 0.5f);
        const float hz = std::max(20.0f, (mapConfig.boundsMax.z - mapConfig.boundsMin.z) * 0.5f);
        auto addCoverBox = [&](const glm::vec3& halfExt, const glm::vec3& center, float yawDeg, uint8_t surfType) {
            const glm::quat q = glm::angleAxis(glm::radians(yawDeg), glm::vec3(0.0f, 1.0f, 0.0f));
            m_physics.CreateBoxBody(
                halfExt, center, q, engine::physics::Layers::StaticWorld, true,
                kStaticSurfaceTag | static_cast<uint64_t>(surfType));
        };
        addCoverBox(glm::vec3(1.05f, 0.82f, 2.15f), glm::vec3(-hx + 2.6f, 0.82f, 9.2f), 4.0f, 1);
        addCoverBox(glm::vec3(1.05f, 0.88f, 2.15f), glm::vec3(hx - 2.6f, 0.88f, -9.2f), 184.0f, 1);
        addCoverBox(glm::vec3(1.05f, 0.78f, 2.15f), glm::vec3(hx - 2.8f, 0.78f, 10.5f), 174.0f, 1);
        addCoverBox(glm::vec3(0.70f, 0.70f, 1.05f), glm::vec3(-hx + 2.8f, 0.70f, -11.5f), 90.0f, 1);

        const float bx = hx - 4.8f;
        const float bz = hz - 6.2f;
        addCoverBox(glm::vec3(1.15f, 0.52f, 0.45f), glm::vec3(-bx + 4.5f, 0.52f, -bz), 0.0f, 0);
        addCoverBox(glm::vec3(1.15f, 0.52f, 0.45f), glm::vec3(bx - 4.5f, 0.52f, -bz), 180.0f, 0);
        addCoverBox(glm::vec3(1.15f, 0.52f, 0.45f), glm::vec3(-bx + 4.5f, 0.52f, bz), 0.0f, 0);
        addCoverBox(glm::vec3(1.15f, 0.52f, 0.45f), glm::vec3(bx - 4.5f, 0.52f, bz), 180.0f, 0);
        addCoverBox(glm::vec3(0.36f, 0.50f, 0.36f), glm::vec3(-bx, 0.50f, -bz - 1.2f), 20.0f, 1);
        addCoverBox(glm::vec3(0.36f, 0.50f, 0.36f), glm::vec3(bx, 0.50f, -bz - 1.2f), 115.0f, 1);
        addCoverBox(glm::vec3(0.55f, 0.42f, 0.42f), glm::vec3(-bx, 0.42f, bz + 1.1f), 18.0f, 2);
        addCoverBox(glm::vec3(0.55f, 0.42f, 0.42f), glm::vec3(bx, 0.42f, bz + 1.1f), -32.0f, 2);

        for (const auto& cp : mapConfig.customProps) {
            if (cp.propType == "barrel_explosive" || cp.propType == "propane_tank" ||
                cp.propType == "fire_extinguisher" || cp.propType == "generator" ||
                cp.propType == "security_camera" || cp.propType == "fern" ||
                cp.propType == "potted_plant") {
                continue;
            }
            const float sc = std::clamp(cp.scale, 0.25f, 4.0f);
            const glm::vec3 he = glm::max(glm::vec3(0.15f), cp.halfExtents * sc);
            const glm::vec3 center = cp.position + glm::vec3(0.0f, he.y, 0.0f);
            addCoverBox(he, center, cp.yawDeg, cp.surfaceType);
        }
    }

    if (!m_navMesh.BuildFromModel(mapModel, mapConfig.navmesh)) {
        ENGINE_WARN("LocalMatchSession: NavMesh build failed; bots will use direct steering");
    }

    m_combat.Clear();
    m_actors.clear();
    m_localActorId = settings.headlessServer ? 0u : 1u;
    m_nextActorId = 1u;

    const bool shotgunsOnly = HasMutator(m_activeMutatorFlags, MatchMutatorFlags::AllShotguns);
    if (!settings.headlessServer) {
        RemoteHumanActorSpec localSpec;
        localSpec.displayName = settings.playerName;
        localSpec.teamId = m_mode.teamBased ? 0u : 255u;
        localSpec.weaponId = shotgunsOnly
            ? std::string("shotgun_m870")
            : ((m_mode.id == "gungame") ? m_gunGameLadder[0] : settings.startingWeaponId);
        localSpec.sidearmId = settings.startingSidearmId;
        localSpec.meleeId = settings.startingMeleeId;
        localSpec.operatorId = settings.operatorId;
        localSpec.skinIndex = settings.operatorSkinIndex;
        localSpec.maxHealth = settings.operatorMaxHealth;
        localSpec.maxArmor = settings.operatorMaxArmor;
        localSpec.speedMult = settings.operatorSpeedMult;
        localSpec.reloadMult = settings.operatorReloadMult;
        localSpec.creditMult = settings.operatorCreditMult;
        localSpec.headshotMult = settings.operatorHeadshotMult;
        localSpec.ability = settings.operatorAbility;
        localSpec.abilityCooldown = settings.operatorAbilityCooldown;
        localSpec.reviveSpeedMult = settings.operatorReviveSpeedMult;
        localSpec.suppressionResistMult = settings.operatorSuppressionResistMult;
        localSpec.hazardImmune = settings.operatorHazardImmune;
        localSpec.blastResistMult = settings.operatorBlastResistMult;
        localSpec.silentMovement = settings.operatorSilentMovement;
        localSpec.gadgetDamageMult = settings.operatorGadgetDamageMult;
        localSpec.perkMask = settings.perkMask;
        localSpec.attachments = settings.attachments;
        m_actors.push_back(CreateActorInternal(m_nextActorId++, localSpec.teamId, false, localSpec));
    }

    const uint32_t maxBots = settings.headlessServer
        ? std::min(settings.botCount, m_mode.maxPlayers)
        : std::min(settings.botCount, std::max(0u, m_mode.maxPlayers - 1u));
    for (uint32_t i = 0; i < maxBots; ++i) {
        const uint32_t botId = m_nextActorId++;
        uint8_t botTeam = 255;
        if (m_mode.id == "wave_survival") {
            botTeam = 1;
        } else if (m_mode.teamBased) {
            botTeam = settings.headlessServer
                ? static_cast<uint8_t>((i % 2 == 0) ? 1 : 0)
                : static_cast<uint8_t>((i % 2 == 0) ? 1 : 0);
        }
        const uint8_t archIdx = static_cast<uint8_t>(i % 5u);
        static constexpr const char* kArchWeapons[5] = {
            "ar_m4", "shotgun_breacher", "lmg_m249", "sniper_dmr", "smg_mp5"
        };
        static constexpr uint8_t kArchAbilities[5] = {
            4u, // Balanced -> ReconPulse
            8u, // Breacher -> BreachCharge
            1u, // Support -> ShieldWall
            6u, // Marksman -> ActiveCloak
            3u  // Medic -> FieldMedic
        };
        static constexpr const char* kArchPrefixes[5] = {
            "Bot-", "BreacherBot-", "SupportBot-", "MarksmanBot-", "MedicBot-"
        };
        RemoteHumanActorSpec botSpec;
        botSpec.botArchetype = archIdx;
        botSpec.weaponId = shotgunsOnly
            ? std::string("shotgun_m870")
            : ((m_mode.id == "gungame")
                ? m_gunGameLadder[0]
                : kArchWeapons[archIdx]);
        botSpec.ability = kArchAbilities[archIdx];
        botSpec.abilityCooldown = (archIdx == 1u) ? 16.0f : 20.0f;
        botSpec.reviveSpeedMult = (archIdx == 4u) ? 1.50f : 1.0f;
        botSpec.displayName = (botTeam == 0 ? "Ally-" : (botTeam == 1 ? "Red-" : "")) +
            std::string(kArchPrefixes[archIdx]) + std::to_string(i + 1);
        botSpec.teamId = botTeam;
        botSpec.skinIndex = 1u + (botId % 6u);
        m_actors.push_back(CreateActorInternal(botId, botTeam, true, botSpec));
    }

    RequestRestart();
    ENGINE_INFO("LocalMatchSession initialized: mode='{}', map='{}', actors={}, headless={}",
        m_mode.id, m_mapConfig.id, m_actors.size(), settings.headlessServer);
    return true;
}

std::unique_ptr<SimActor> LocalMatchSession::CreateActorInternal(
    uint32_t id,
    uint8_t team,
    bool isBot,
    const RemoteHumanActorSpec& spec) {
    auto actor = std::make_unique<SimActor>();
    actor->actorId = id;
    actor->teamId = team;
    actor->isBot = isBot;
    actor->entity = m_ecsWorld.CreateEntity(spec.displayName);
    m_ecsWorld.Registry().emplace<engine::ecs::PlayerTag>(actor->entity, engine::ecs::PlayerTag{id});
    if (IsLocalActorId(id)) {
        m_ecsWorld.Registry().emplace<engine::ecs::LocalPlayerTag>(actor->entity);
    }

    actor->combat.actorId = id;
    actor->combat.teamId = team;
    actor->combat.displayName = spec.displayName;
    actor->operatorId = spec.operatorId;
    actor->operatorMaxHealth = isBot ? 65.0f : spec.maxHealth;
    actor->operatorMaxArmor = isBot ? 25.0f : spec.maxArmor;
    actor->operatorSpeedMult = isBot ? 1.0f : spec.speedMult;
    actor->operatorReloadMult = isBot ? 1.0f : spec.reloadMult;
    actor->operatorCreditMult = isBot ? 1.0f : spec.creditMult;
    actor->operatorHeadshotMult = isBot ? 1.0f : spec.headshotMult;
    actor->operatorAbility = spec.ability;
    actor->operatorAbilityCooldown = (spec.abilityCooldown > 0.1f) ? spec.abilityCooldown : 18.0f;
    actor->operatorReviveSpeedMult = std::max(0.5f, spec.reviveSpeedMult);
    actor->operatorSuppressionResistMult = isBot ? 1.0f : spec.suppressionResistMult;
    actor->operatorHazardImmune = !isBot && spec.hazardImmune;
    actor->operatorBlastResistMult = isBot ? 1.0f : std::clamp(spec.blastResistMult, 0.25f, 1.5f);
    actor->operatorSilentMovement = !isBot && spec.silentMovement;
    actor->operatorGadgetDamageMult = isBot ? 1.0f : std::clamp(spec.gadgetDamageMult, 0.5f, 3.0f);
    actor->perkMask = isBot ? 0u : spec.perkMask;
    actor->tacticalBattery = 1.0f;
    actor->tacticalBatteryLocked = false;
    actor->equippedAttachments = isBot ? gameplay::weapons::EquippedAttachments{} : spec.attachments;
    actor->characterSkinIndex = spec.skinIndex % 7u;

    const auto* wDef = m_weaponDb ? m_weaponDb->Find(spec.weaponId) : nullptr;
    if (!wDef && m_weaponDb && !m_weaponDb->All().empty()) {
        wDef = &m_weaponDb->All().begin()->second;
    }
    if (wDef) {
        gameplay::weapons::WeaponDefinition activeDef = *wDef;
        if (!isBot && m_attachmentDb) {
            activeDef = m_attachmentDb->ApplyToWeapon(activeDef, actor->equippedAttachments);
        }
        if (!isBot && actor->operatorReloadMult > 0.01f) {
            activeDef.reloadTimeSec /= actor->operatorReloadMult;
        }
        actor->weapon.Initialize(activeDef);
    }
    actor->slotWeapons[0] = actor->weapon;
    const std::string sideId = spec.sidearmId.empty() ? std::string("pistol_p226") : spec.sidearmId;
    if (const auto* sideDef = m_weaponDb ? (m_weaponDb->Find(sideId) ? m_weaponDb->Find(sideId) : m_weaponDb->Find("pistol_p226")) : nullptr) {
        actor->slotWeapons[1].Initialize(*sideDef);
    } else {
        actor->slotWeapons[1] = actor->weapon;
    }
    const std::string melId = spec.meleeId.empty() ? std::string("melee_knife") : spec.meleeId;
    if (const auto* knifeDef = m_weaponDb ? (m_weaponDb->Find(melId) ? m_weaponDb->Find(melId) : m_weaponDb->Find("melee_knife")) : nullptr) {
        actor->slotWeapons[2].Initialize(*knifeDef);
    } else {
        actor->slotWeapons[2] = actor->weapon;
    }
    actor->activeSlot = 0;
    actor->grenadesRemaining = 2;
    actor->throwableCounts = isBot
        ? std::array<uint32_t, 6>{1, 1, 1, 1, 0, 0}
        : std::array<uint32_t, 6>{2, 1, 1, 0, 1, 0};
    actor->selectedThrowable = 0;
    actor->spareArmorPlates = 1;
    actor->credits = IsRoundBasedMode() ? 800 : 1200;
    actor->combat.armorTier = gameplay::combat::ArmorTier::LightKevlar;
    actor->combat.maxHealth = actor->operatorMaxHealth;
    actor->combat.health = actor->operatorMaxHealth;
    actor->combat.maxArmor = actor->operatorMaxArmor;
    actor->combat.armor = actor->operatorMaxArmor;

    auto actorMoveCfg = m_moveCfg;
    if (!isBot) {
        actorMoveCfg.walkSpeed *= actor->operatorSpeedMult;
        actorMoveCfg.sprintSpeed *= actor->operatorSpeedMult;
        actorMoveCfg.crouchSpeed *= actor->operatorSpeedMult;
    }
    actor->controller.Init(m_physics, glm::vec3(0.0f, 0.5f, 0.0f), actorMoveCfg);

    const uint64_t torsoKey = MakeHitboxKey(id, gameplay::combat::HitZone::Torso);
    const uint64_t headKey = MakeHitboxKey(id, gameplay::combat::HitZone::Head);
    const uint64_t limbKey = MakeHitboxKey(id, gameplay::combat::HitZone::Limbs);
    m_combat.RegisterHitbox(torsoKey, id, gameplay::combat::HitZone::Torso);
    m_combat.RegisterHitbox(headKey, id, gameplay::combat::HitZone::Head);
    m_combat.RegisterHitbox(limbKey, id, gameplay::combat::HitZone::Limbs);

    actor->torsoHitboxBody = m_physics.CreateBoxBody(
        glm::vec3(0.28f, 0.46f, 0.22f),
        glm::vec3(0.0f, 0.95f, 0.0f),
        glm::quat(1.0f, 0.0f, 0.0f, 0.0f),
        engine::physics::Layers::PlayerHitbox,
        true,
        torsoKey);
    actor->headHitboxBody = m_physics.CreateBoxBody(
        glm::vec3(0.16f, 0.17f, 0.16f),
        glm::vec3(0.0f, 1.60f, 0.0f),
        glm::quat(1.0f, 0.0f, 0.0f, 0.0f),
        engine::physics::Layers::PlayerHitbox,
        true,
        headKey);
    actor->limbHitboxBody = m_physics.CreateBoxBody(
        glm::vec3(0.24f, 0.32f, 0.22f),
        glm::vec3(0.0f, 0.30f, 0.0f),
        glm::quat(1.0f, 0.0f, 0.0f, 0.0f),
        engine::physics::Layers::PlayerHitbox,
        true,
        limbKey);

    if (isBot) {
        actor->botBrain = std::make_unique<gameplay::ai::BotBrain>(m_settings.botDifficulty, id * 97u + 13u);
        actor->botBrain->SetArchetype(static_cast<gameplay::ai::BotArchetype>(std::min<uint8_t>(spec.botArchetype, 4u)));
    }
    return actor;
}

uint32_t LocalMatchSession::AddRemoteHumanActor(const RemoteHumanActorSpec& spec) {
    const uint32_t id = m_nextActorId++;
    const bool shotgunsOnly = HasMutator(m_activeMutatorFlags, MatchMutatorFlags::AllShotguns);
    RemoteHumanActorSpec adjusted = spec;
    if (shotgunsOnly) {
        adjusted.weaponId = "shotgun_m870";
    } else if (m_mode.id == "gungame") {
        adjusted.weaponId = m_gunGameLadder[0];
    }
    auto actor = CreateActorInternal(id, spec.teamId, false, adjusted);
    SpawnActor(*actor);
    m_actors.push_back(std::move(actor));
    return id;
}

void LocalMatchSession::RemoveActor(uint32_t actorId) {
    for (auto it = m_actors.begin(); it != m_actors.end(); ++it) {
        if ((*it)->actorId == actorId) {
            if (!(*it)->torsoHitboxBody.IsInvalid()) m_physics.DestroyBody((*it)->torsoHitboxBody);
            if (!(*it)->headHitboxBody.IsInvalid()) m_physics.DestroyBody((*it)->headHitboxBody);
            if (!(*it)->limbHitboxBody.IsInvalid()) m_physics.DestroyBody((*it)->limbHitboxBody);
            (*it)->controller.Shutdown();
            if ((*it)->entity != entt::null && m_ecsWorld.Registry().valid((*it)->entity)) {
                m_ecsWorld.Registry().destroy((*it)->entity);
            }
            m_actors.erase(it);
            break;
        }
    }
}

uint8_t LocalMatchSession::PickBalancedTeam() const {
    if (!m_mode.teamBased) return 255u;
    if (m_mode.id == "wave_survival") return 0u;
    int count0 = 0;
    int count1 = 0;
    for (const auto& a : m_actors) {
        if (a->teamId == 0) ++count0;
        else if (a->teamId == 1) ++count1;
    }
    return (count0 <= count1) ? 0u : 1u;
}

void LocalMatchSession::SetLagRewindConfig(bool enabled, uint32_t tickRateHz, float maxRewindMs) {
    m_lagRewindEnabled = enabled;
    m_serverTickRateHz = std::max(1u, tickRateHz);
    m_maxLagRewindMs = std::max(0.0f, maxRewindMs);
}

SimActor* LocalMatchSession::FindActor(uint32_t actorId) {
    for (auto& a : m_actors) {
        if (a->actorId == actorId) return a.get();
    }
    return nullptr;
}

const SimActor* LocalMatchSession::FindActor(uint32_t actorId) const {
    for (const auto& a : m_actors) {
        if (a->actorId == actorId) return a.get();
    }
    return nullptr;
}

float LocalMatchSession::ActorUavRemainingSec(const SimActor& actor) const {
    if (m_mode.teamBased && actor.teamId < 2) {
        return std::max(actor.uavPersonalRemainingSec, m_teamUavRemainingSec[actor.teamId]);
    }
    return actor.uavPersonalRemainingSec;
}

void LocalMatchSession::Shutdown() {
    for (auto& actor : m_actors) {
        actor->controller.Shutdown();
    }
    m_actors.clear();
    m_projectiles.clear();
    m_bullets.clear();
    m_destructibles.clear();
    m_gadgets.clear();
    ClearRangeTargets();
    m_ladders.clear();
    m_hazards.clear();
    m_worldPickups.clear();
    m_audioEvents.clear();
    m_vfxEvents.clear();
    m_domZones.clear();
    m_replayHistory.clear();
    m_hitboxHistory.clear();
    m_theaterClip.Clear();
    m_lastKillcamClip = KillcamReplayClip{};
    m_fieldBounty = FieldBountyState{};
    m_bountySpawnCooldown = 18.0f;
    m_potgSamples.clear();
    m_potg = PlayOfTheGameMeta{};
    m_combat.Clear();
    m_navMesh.Clear();
    m_ragdolls.ClearAll(m_physics);
    m_physics.Shutdown();
}

void LocalMatchSession::RequestRestart() {
    m_phase = MatchPhase::InProgress;
    m_remainingTimeSec = (m_settings.durationOverrideSec > 0.0f)
        ? m_settings.durationOverrideSec
        : m_mode.durationSeconds;
    m_buyPhaseRemainingSec = (IsRoundBasedMode()) ? 12.0f : 15.0f;
    m_roundFreezeRemainingSec = 0.0f;
    m_teamLossStreaks[0] = 0;
    m_teamLossStreaks[1] = 0;
    m_extractionProgress = 0.0f;
    m_extractionDropTimer = 0.0f;
    m_extractionResetTimer = 0.0f;
    m_lastSurvivorActivated = false;
    m_teamScores[0] = 0;
    m_teamScores[1] = 0;
    m_winningTeam = -1;
    m_winnerActorId = 0;
    m_overtimeUsed = false;
    m_dynamicEventFired = false;
    m_simTick = 0;
    m_domTickAccum = 0.0f;
    m_hardpointIndex = 0;
    m_hardpointRotateRemainingSec = 45.0f;
    m_hardpointContested = false;
    m_nextPickupId = 100;
    m_localTelemetry = LocalMatchTelemetry{};
    m_localHitNotice = LocalHitNotice{};
    m_localPickupNotice = LocalPickupNotice{};
    m_fieldBounty = FieldBountyState{};
    m_bountySpawnCooldown = 18.0f;
    m_potgSamples.clear();
    m_potg = PlayOfTheGameMeta{};
    m_damagePopups.clear();
    m_nextPopupId = 1;
    m_pendingKillImpact = false;
    m_pendingRecoilPitch = 0.0f;
    m_pendingRecoilYaw = 0.0f;
    m_pendingShotShake = false;
    m_projectiles.clear();
    m_bullets.clear();
    m_hazards.clear();
    m_audioEvents.clear();
    m_vfxEvents.clear();
    m_replayHistory.clear();
    m_hitboxHistory.clear();
    m_theaterClip.Clear();
    m_lastKillcamClip = KillcamReplayClip{};
    m_fieldBounty = FieldBountyState{};
    m_bountySpawnCooldown = 18.0f;
    m_potgSamples.clear();
    m_potg = PlayOfTheGameMeta{};
    m_ragdolls.ClearAll(m_physics);
    m_combat.Clear();
    m_sndBomb = SndBombState{};
    m_scorestreaks = ScorestreakState{};
    m_teamUavRemainingSec[0] = 0.0f;
    m_teamUavRemainingSec[1] = 0.0f;
    m_reconDroneActive = false;
    m_reconDroneOwnerId = 0;
    m_reconDroneRemainingSec = 0.0f;
    m_reconDroneScanAccum = 0.0f;
    m_tacticalPing = TacticalPingState{};
    m_currentWave = 1;
    m_waveBreakTimer = 0.0f;
    m_multiKillCount = 0;
    m_multiKillWindowTimer = 0.0f;
    m_bannerText.clear();
    m_bannerTimer = 0.0f;
    m_pendingLandingImpact = 0.0f;
    m_activeSquadOrder = gameplay::ai::BotSquadOrder::Autonomous;
    InitWorldPickups();
    InitWorldProps();
    ClearDeployableGadgets();

    // Setup Domination zones
    m_domZones.clear();
    for (const auto& obj : m_mapConfig.objectives) {
        DominationZoneState z;
        z.id = obj.id;
        z.name = obj.name;
        z.position = obj.position;
        z.radius = obj.radius;
        m_domZones.push_back(std::move(z));
    }

    // Setup CTF flag bases
    const auto blueSp = PickSafeSpawn(0);
    const auto redSp = PickSafeSpawn(1);
    m_flags[0] = FlagState{0, blueSp.position, blueSp.position, 0, true};
    m_flags[1] = FlagState{1, redSp.position, redSp.position, 0, true};
    if (m_mode.id == "extraction") {
        const glm::vec3 mid = (blueSp.position + redSp.position) * 0.5f;
        m_flags[0] = FlagState{2, mid, mid, 0, true};
        m_flags[1] = FlagState{2, mid, mid, 0, true};
        m_domZones.clear();
        const std::array<glm::vec3, 3> exfilPts{
            blueSp.position + (redSp.position - blueSp.position) * 0.25f,
            redSp.position + (blueSp.position - redSp.position) * 0.25f,
            mid + glm::vec3(8.0f, 0.0f, 0.0f)
        };
        const std::array<const char*, 3> exfilIds{"EXFIL A", "EXFIL B", "EXFIL C"};
        const std::array<const char*, 3> exfilNames{"Extraction Alpha", "Extraction Bravo", "Extraction Charlie"};
        for (size_t i = 0; i < 3; ++i) {
            DominationZoneState z;
            z.id = exfilIds[i];
            z.name = exfilNames[i];
            z.position = exfilPts[i];
            z.radius = 4.6f;
            z.ownerTeam = -1;
            m_domZones.push_back(std::move(z));
        }
        m_hardpointIndex = 0;
        m_hardpointRotateRemainingSec = 35.0f;
    } else if (m_mode.id == "payload") {
        const glm::vec3 pStart = blueSp.position;
        const glm::vec3 pEnd = redSp.position;
        m_domZones.clear();
        const std::array<glm::vec3, 3> cps{
            glm::mix(pStart, pEnd, 0.25f),
            glm::mix(pStart, pEnd, 0.52f),
            glm::mix(pStart, pEnd, 0.80f)
        };
        const std::array<const char*, 3> cpIds{"CP 1", "CP 2", "CP 3"};
        const std::array<const char*, 3> cpNames{"Checkpoint 1", "Checkpoint 2", "Final Destination"};
        for (size_t i = 0; i < 3; ++i) {
            DominationZoneState z;
            z.id = cpIds[i];
            z.name = cpNames[i];
            z.position = cps[i];
            z.radius = 4.6f;
            z.ownerTeam = -1;
            m_domZones.push_back(std::move(z));
        }
        const glm::vec3 initDir = glm::normalize(glm::vec3(cps[0].x - pStart.x, 0.0f, cps[0].z - pStart.z) + glm::vec3(1e-4f, 0.0f, 0.0f));
        m_flags[0] = FlagState{0, initDir, pStart, 0, true};
        m_flags[1] = FlagState{1, pStart, pEnd, 0, true};
        m_hardpointIndex = 0;
    } else if (m_mode.id == "vip_escort") {
        m_domZones.clear();
        DominationZoneState z;
        z.id = "EXFIL";
        z.name = "VIP Exfil Pad";
        z.position = glm::mix(blueSp.position, redSp.position, 0.78f);
        z.radius = 4.5f;
        z.ownerTeam = -1;
        m_domZones.push_back(std::move(z));
    }

    for (auto& actor : m_actors) {
        actor->combat.alive = false;
    }
    for (auto& actor : m_actors) {
        actor->kills = 0;
        actor->deaths = 0;
        actor->score = 0;
        actor->killstreak = 0;
        actor->bestKillstreak = 0;
        actor->lastKilledByActorId = 0;
        actor->nemesisActorId = 0;
        actor->gunGameTier = 0;
        actor->respawnTimer = 0.0f;
        actor->recentFireTimer = 0.0f;
        actor->credits = (IsRoundBasedMode()) ? 800 : 1200;
        actor->throwableCounts = actor->isBot
            ? std::array<uint32_t, 6>{1, 1, 1, 1, 0, 0}
            : std::array<uint32_t, 6>{2, 1, 1, 0, 1, 0};
        actor->selectedThrowable = 0;
        actor->spareArmorPlates = 1;
        actor->c4Charges = 0;
        actor->heldGadget = GadgetKind::None;
        actor->gadgetCharges = 0;
        actor->hasBallisticShield = false;
        actor->ballisticShieldHp = 0.0f;
        actor->abilityCooldown = 0.0f;
        actor->abilityActiveTimer = 0.0f;
        actor->abilityShieldTimer = 0.0f;
        actor->cloakTimer = 0.0f;
        actor->corrosiveSlowTimer = 0.0f;
        actor->empDisruptedTimer = 0.0f;
        actor->stimOverdriveTimer = 0.0f;
        actor->flowMomentum = 0.0f;
        actor->flowDecayDelayTimer = 0.0f;
        actor->isCookingGrenade = false;
        actor->grenadeCookTimer = 0.0f;
        actor->leanAlpha = 0.0f;
        actor->deathElapsedSec = 0.0f;
        actor->scorestreaksAvailable = {false, false, false, false};
        actor->uavPersonalRemainingSec = 0.0f;
        actor->tacticalBattery = 1.0f;
        actor->tacticalBatteryLocked = false;
        actor->lastHitNotice = LocalHitNotice{};
        actor->damagePopups.clear();
        actor->lastPickupNotice = LocalPickupNotice{};
        actor->pendingRecoilPitch = 0.0f;
        actor->pendingRecoilYaw = 0.0f;
        actor->pendingShotShake = false;
        actor->pendingKillImpact = false;
        actor->pendingLandingImpact = 0.0f;
        actor->combat.armorTier = gameplay::combat::ArmorTier::LightKevlar;
        actor->combat.maxHealth = actor->operatorMaxHealth;
        actor->combat.maxArmor = actor->operatorMaxArmor;
        actor->combat.armor = actor->combat.maxArmor;
        if (m_mode.id == "gungame" && m_weaponDb) {
            if (const auto* gDef = m_weaponDb->Find(m_gunGameLadder[0])) {
                actor->weapon.Initialize(*gDef);
            }
        }
        if (actor->botBrain) {
            actor->botBrain->Reset();
        }
        m_combat.RegisterHitbox(MakeHitboxKey(actor->actorId, gameplay::combat::HitZone::Torso), actor->actorId, gameplay::combat::HitZone::Torso);
        m_combat.RegisterHitbox(MakeHitboxKey(actor->actorId, gameplay::combat::HitZone::Head), actor->actorId, gameplay::combat::HitZone::Head);
        m_combat.RegisterHitbox(MakeHitboxKey(actor->actorId, gameplay::combat::HitZone::Limbs), actor->actorId, gameplay::combat::HitZone::Limbs);
        SpawnActor(*actor);
    }
    if (m_mode.id == "infection") {
        SimActor* patientZero = nullptr;
        for (auto it = m_actors.rbegin(); it != m_actors.rend(); ++it) {
            if ((*it)->isBot) { patientZero = it->get(); break; }
        }
        if (!patientZero && m_actors.size() >= 2u) {
            patientZero = m_actors.back().get();
        }
        uint32_t survivorCount = 0;
        for (auto& actor : m_actors) {
            actor->isInfected = false;
            actor->isAlphaInfected = false;
            actor->roleSpeedMult = 1.0f;
            actor->livesRemaining = -1;
            if (actor.get() == patientZero) {
                ApplyInfectionRole(*actor, true);
                SpawnActor(*actor);
            } else {
                if (m_mode.teamBased) actor->teamId = 0;
                ++survivorCount;
            }
        }
        m_teamScores[0] = survivorCount;
        m_teamScores[1] = patientZero ? 1u : 0u;
    } else if (m_mode.id == "one_in_chamber") {
        for (auto& actor : m_actors) {
            actor->livesRemaining = 3;
            actor->isInfected = false;
            actor->isAlphaInfected = false;
            actor->roleSpeedMult = 1.0f;
            SetupOneInChamberActor(*actor);
        }
    } else if (m_mode.id == "wave_survival") {
        size_t botIdx = 0;
        for (auto& actor : m_actors) {
            actor->livesRemaining = -1;
            actor->isInfected = false;
            actor->isAlphaInfected = false;
            actor->roleSpeedMult = 1.0f;
            if (actor->teamId == 1) {
                AssignWaveBotArchetype(*actor, 1u, botIdx++);
                SpawnActor(*actor);
            }
        }
    } else if (m_mode.id == "gunfight") {
        for (auto& actor : m_actors) {
            actor->livesRemaining = -1;
            actor->isInfected = false;
            actor->isAlphaInfected = false;
            actor->isVip = false;
            actor->roleSpeedMult = 1.0f;
            actor->boughtPrimaryId.clear();
        }
        ConfigureGunfightRound();
    } else if (m_mode.id == "vip_escort") {
        for (auto& actor : m_actors) {
            actor->livesRemaining = -1;
            actor->isInfected = false;
            actor->isAlphaInfected = false;
            actor->isVip = false;
            actor->roleSpeedMult = 1.0f;
        }
        AssignVipForRound(0u);
    } else {
        for (auto& actor : m_actors) {
            actor->livesRemaining = -1;
            actor->isInfected = false;
            actor->isAlphaInfected = false;
            actor->isVip = false;
            actor->roleSpeedMult = 1.0f;
            actor->boughtPrimaryId.clear();
        }
    }
    InitRangeTargets();
}

void LocalMatchSession::ConfigureGunfightRound() {
    static constexpr std::array<const char*, 8> kGunfightWeapons{
        "ar_m4", "smg_mp5", "shotgun_m870", "sniper_crossbow",
        "sniper_awm", "pistol_akimbo", "pistol_deagle", "ar_scar"
    };
    const uint32_t roundIdx = m_teamScores[0] + m_teamScores[1];
    const char* primId = kGunfightWeapons[roundIdx % kGunfightWeapons.size()];
    const auto* primDef = m_weaponDb ? m_weaponDb->Find(primId) : nullptr;
    const auto* sideDef = m_weaponDb ? m_weaponDb->Find("pistol_p226") : nullptr;
    const auto* knifeDef = m_weaponDb ? m_weaponDb->Find("melee_knife") : nullptr;

    m_buyPhaseRemainingSec = 0.0f;
    m_roundFreezeRemainingSec = 2.0f;
    for (auto& actor : m_actors) {
        actor->isVip = false;
        actor->boughtPrimaryId.clear();
        actor->throwableCounts = {1, 0, 1, 0, 0, 0};
        actor->grenadesRemaining = 1;
        actor->spareArmorPlates = 1;
        gameplay::combat::CombatSystem::EquipArmor(actor->combat, gameplay::combat::ArmorTier::LightKevlar);
        actor->combat.health = actor->combat.maxHealth;
        if (primDef) {
            actor->slotWeapons[0].Initialize(*primDef);
            actor->activeSlot = 0;
            actor->weapon = actor->slotWeapons[0];
            actor->weapon.StartEquip();
        }
        if (sideDef) actor->slotWeapons[1].Initialize(*sideDef);
        if (knifeDef) actor->slotWeapons[2].Initialize(*knifeDef);
    }
    m_bannerText = std::string("GUNFIGHT ROUND ") + std::to_string(roundIdx + 1u) +
        (primDef ? ("  //  " + primDef->displayName) : "");
    m_bannerTimer = 2.6f;
}

void LocalMatchSession::AssignVipForRound(uint32_t roundIdx) {
    std::vector<SimActor*> team0;
    for (auto& actor : m_actors) {
        actor->isVip = false;
        if (actor->teamId == 0) {
            team0.push_back(actor.get());
        }
    }
    if (team0.empty()) {
        m_flags[0].carrierActorId = 0;
        return;
    }
    SimActor* vip = team0[roundIdx % team0.size()];
    vip->isVip = true;
    vip->combat.maxHealth = std::max(vip->combat.maxHealth, 120.0f);
    vip->combat.health = vip->combat.maxHealth;
    gameplay::combat::CombatSystem::EquipArmor(vip->combat, gameplay::combat::ArmorTier::TacticalHelmet);
    m_flags[0].carrierActorId = vip->actorId;
    m_flags[0].worldPosition = vip->controller.Position() + glm::vec3(0.0f, 1.3f, 0.0f);
    m_extractionProgress = 0.0f;
    m_bannerText = "VIP ESCORT: PROTECT " + vip->combat.displayName + " TO EXFIL";
    m_bannerTimer = 2.8f;
}

void LocalMatchSession::ApplyInfectionRole(SimActor& actor, bool isAlpha) {
    actor.teamId = 1;
    actor.isInfected = true;
    actor.isAlphaInfected = isAlpha;
    actor.roleSpeedMult = isAlpha ? 1.28f : 1.20f;
    actor.combat.armorTier = gameplay::combat::ArmorTier::None;
    actor.combat.maxArmor = 0.0f;
    actor.combat.armor = 0.0f;
    actor.combat.maxHealth = isAlpha ? 160.0f : 115.0f;
    actor.combat.health = actor.combat.maxHealth;
    actor.hasBallisticShield = false;
    actor.ballisticShieldHp = 0.0f;
    actor.throwableCounts.fill(0);
    actor.grenadesRemaining = 0;
    actor.c4Charges = 0;
    actor.spareArmorPlates = 0;
    actor.heldGadget = GadgetKind::None;
    actor.gadgetCharges = 0;
    actor.operatorAbility = static_cast<uint8_t>(gameplay::player::OperatorAbility::TacticalDash);
    actor.operatorAbilityCooldown = 6.0f;
    actor.abilityCooldown = std::min(actor.abilityCooldown, 1.5f);
    if (m_weaponDb) {
        const auto* claw = m_weaponDb->Find("melee_katana");
        if (!claw) claw = m_weaponDb->Find("melee_knife");
        if (claw) {
            actor.slotWeapons[0].Initialize(*claw);
            actor.slotWeapons[1].Initialize(*claw);
            actor.slotWeapons[2].Initialize(*claw);
            actor.activeSlot = 0;
            actor.weapon = actor.slotWeapons[0];
            actor.weapon.StartEquip();
        }
    }
}

void LocalMatchSession::SetupOneInChamberActor(SimActor& actor) {
    actor.combat.armorTier = gameplay::combat::ArmorTier::None;
    actor.combat.maxArmor = 0.0f;
    actor.combat.armor = 0.0f;
    actor.hasBallisticShield = false;
    actor.ballisticShieldHp = 0.0f;
    actor.throwableCounts.fill(0);
    actor.grenadesRemaining = 0;
    actor.c4Charges = 0;
    actor.spareArmorPlates = 0;
    actor.heldGadget = GadgetKind::None;
    actor.gadgetCharges = 0;
    if (m_weaponDb) {
        const auto* pistol = m_weaponDb->Find("pistol_tactical");
        if (!pistol) pistol = m_weaponDb->Find("pistol_p226");
        const auto* knife = m_weaponDb->Find("melee_knife");
        if (pistol) {
            actor.slotWeapons[0].Initialize(*pistol);
            actor.slotWeapons[0].SetAmmo(1u, 0u);
            actor.slotWeapons[1].Initialize(*pistol);
            actor.slotWeapons[1].SetAmmo(1u, 0u);
            actor.activeSlot = 0;
            actor.weapon = actor.slotWeapons[0];
        }
        if (knife) {
            actor.slotWeapons[2].Initialize(*knife);
        }
    }
}

void LocalMatchSession::AssignWaveBotArchetype(SimActor& bot, uint32_t wave, size_t botIndex) {
    bot.hasBallisticShield = false;
    bot.ballisticShieldHp = 0.0f;
    bot.operatorBlastResistMult = 1.0f;
    bot.roleSpeedMult = 1.0f;
    if (wave >= 5u && (wave % 5u) == 0u && botIndex == 0u) {
        bot.waveArchetype = 4; // Juggernaut Boss
        bot.combat.maxHealth = 320.0f;
        gameplay::combat::CombatSystem::EquipArmor(bot.combat, gameplay::combat::ArmorTier::HeavyJuggernaut);
        bot.hasBallisticShield = true;
        bot.ballisticShieldHp = 220.0f;
        bot.operatorBlastResistMult = 0.55f;
        bot.roleSpeedMult = 0.88f;
        bot.combat.displayName = "BOSS: Juggernaut";
        if (m_weaponDb) {
            if (const auto* lmg = m_weaponDb->Find("lmg_m249")) {
                bot.slotWeapons[0].Initialize(*lmg);
                bot.weapon = bot.slotWeapons[0];
            }
        }
        return;
    }

    const uint8_t kind = static_cast<uint8_t>((wave >= 2u) ? ((botIndex + wave) % 4u) : 0u);
    bot.waveArchetype = kind;
    const float waveHpScale = static_cast<float>(std::min<uint32_t>(wave * 10u, 110u));
    if (kind == 1) {
        // Rusher
        bot.combat.maxHealth = 80.0f + waveHpScale * 0.4f;
        bot.roleSpeedMult = 1.22f;
        gameplay::combat::CombatSystem::EquipArmor(bot.combat,
            (wave >= 3u) ? gameplay::combat::ArmorTier::LightKevlar : gameplay::combat::ArmorTier::None);
        if (m_weaponDb) {
            const auto* w = m_weaponDb->Find((botIndex % 2u == 0u) ? "smg_mp5" : "melee_katana");
            if (w) {
                bot.slotWeapons[0].Initialize(*w);
                bot.weapon = bot.slotWeapons[0];
            }
        }
    } else if (kind == 2) {
        // Heavy Riot
        bot.combat.maxHealth = 165.0f + waveHpScale * 0.5f;
        bot.roleSpeedMult = 0.86f;
        gameplay::combat::CombatSystem::EquipArmor(bot.combat, gameplay::combat::ArmorTier::HeavyJuggernaut);
        bot.hasBallisticShield = true;
        bot.ballisticShieldHp = 135.0f;
        if (m_weaponDb) {
            if (const auto* w = m_weaponDb->Find("lmg_m249")) {
                bot.slotWeapons[0].Initialize(*w);
                bot.weapon = bot.slotWeapons[0];
            }
        }
    } else if (kind == 3) {
        // Marksman
        bot.combat.maxHealth = 105.0f + waveHpScale * 0.4f;
        gameplay::combat::CombatSystem::EquipArmor(bot.combat, gameplay::combat::ArmorTier::LightKevlar);
        if (m_weaponDb) {
            if (const auto* w = m_weaponDb->Find("sniper_dmr")) {
                bot.slotWeapons[0].Initialize(*w);
                bot.weapon = bot.slotWeapons[0];
            }
        }
    } else {
        // Standard Soldier
        bot.combat.maxHealth = 100.0f + waveHpScale;
        gameplay::combat::CombatSystem::EquipArmor(bot.combat,
            (wave >= 4u) ? gameplay::combat::ArmorTier::TacticalHelmet
                : ((wave >= 2u) ? gameplay::combat::ArmorTier::LightKevlar : gameplay::combat::ArmorTier::None));
        if (m_weaponDb) {
            if (const auto* w = m_weaponDb->Find("ar_m4")) {
                bot.slotWeapons[0].Initialize(*w);
                bot.weapon = bot.slotWeapons[0];
            }
        }
    }
}

void LocalMatchSession::StartNewSndRound(int winningRoundTeam) {
    m_remainingTimeSec = (m_settings.durationOverrideSec > 0.0f)
        ? m_settings.durationOverrideSec
        : m_mode.durationSeconds;
    m_buyPhaseRemainingSec = (m_mode.id == "gunfight")
        ? 0.0f
        : ((m_mode.id == "tactical_econ") ? 15.0f : 12.0f);
    m_roundFreezeRemainingSec = (m_mode.id == "gunfight")
        ? 2.0f
        : ((m_mode.id == "tactical_econ") ? 3.0f : 0.0f);
    m_extractionProgress = 0.0f;
    m_projectiles.clear();
    m_bullets.clear();
    m_hazards.clear();
    m_sndBomb = SndBombState{};
    InitWorldProps();
    ClearDeployableGadgets();

    int32_t roundCreditDelta[2]{2100, 2100};
    if (m_mode.id == "tactical_econ" && (winningRoundTeam == 0 || winningRoundTeam == 1)) {
        const uint32_t w = static_cast<uint32_t>(winningRoundTeam);
        const uint32_t l = 1u - w;
        m_teamLossStreaks[w] = 0u;
        m_teamLossStreaks[l] = std::min<uint32_t>(m_teamLossStreaks[l] + 1u, 4u);
        roundCreditDelta[w] = 3000;
        roundCreditDelta[l] = 1400 + 500 * static_cast<int32_t>(m_teamLossStreaks[l] > 0 ? (m_teamLossStreaks[l] - 1u) : 0u);
    }

    for (auto& actor : m_actors) {
        actor->respawnTimer = 0.0f;
        const bool survivedRound = actor->combat.alive;
        const auto savedArmorTier = actor->combat.armorTier;
        const float savedArmor = actor->combat.armor;
        const std::string savedPrimary = actor->slotWeapons[0].Def().id;

        if (m_mode.id == "tactical_econ" && actor->teamId < 2) {
            actor->credits = std::min(16000, actor->credits + roundCreditDelta[actor->teamId]);
        } else {
            actor->credits = std::min(16000, actor->credits + 2100);
        }

        SpawnActor(*actor);

        if (m_mode.id == "tactical_econ") {
            if (survivedRound && m_weaponDb && !savedPrimary.empty()) {
                if (const auto* wDef = m_weaponDb->Find(savedPrimary)) {
                    actor->slotWeapons[0].Initialize(*wDef);
                    actor->activeSlot = 0;
                    actor->weapon = actor->slotWeapons[0];
                    actor->weapon.StartEquip();
                }
                gameplay::combat::CombatSystem::EquipArmor(actor->combat, savedArmorTier);
                actor->combat.armor = std::min(savedArmor, actor->combat.maxArmor);
            } else if (!survivedRound) {
                actor->boughtPrimaryId.clear();
                gameplay::combat::CombatSystem::EquipArmor(actor->combat, gameplay::combat::ArmorTier::None);
                if (m_weaponDb) {
                    const auto* eco = m_weaponDb->Find("smg_compact");
                    if (!eco) eco = m_weaponDb->Find("pistol_p226");
                    if (eco) {
                        actor->slotWeapons[0].Initialize(*eco);
                        actor->activeSlot = 0;
                        actor->weapon = actor->slotWeapons[0];
                        actor->weapon.StartEquip();
                    }
                }
            }
        }
    }
    if (m_mode.id == "gunfight") {
        ConfigureGunfightRound();
    } else if (m_mode.id == "vip_escort") {
        AssignVipForRound(m_teamScores[0] + m_teamScores[1]);
    }
}

engine::scene::SpawnPoint LocalMatchSession::PickSafeSpawn(uint8_t teamId) const {
    if (m_mapConfig.spawnPoints.empty()) {
        return engine::scene::SpawnPoint{teamId, glm::vec3(0.0f, 0.2f, 0.0f), -90.0f};
    }

    std::vector<const engine::scene::SpawnPoint*> candidates;
    for (const auto& sp : m_mapConfig.spawnPoints) {
        if (teamId == 255 || sp.team == teamId) {
            candidates.push_back(&sp);
        }
    }
    if (candidates.empty()) {
        for (const auto& sp : m_mapConfig.spawnPoints) {
            candidates.push_back(&sp);
        }
    }

    const engine::scene::SpawnPoint* best = candidates.front();
    float bestScore = std::numeric_limits<float>::lowest();
    for (const auto* sp : candidates) {
        float minEnemyDist = std::numeric_limits<float>::max();
        float minAllyDist = std::numeric_limits<float>::max();
        for (const auto& a : m_actors) {
            if (!a->combat.alive) continue;
            const float d = glm::length(a->controller.Position() - sp->position);
            if (teamId != 255 && a->teamId == teamId) {
                minAllyDist = std::min(minAllyDist, d);
            } else {
                minEnemyDist = std::min(minEnemyDist, d);
            }
        }
        // Prefer spawns far from enemies while never stacking on an occupied ally spawn
        const float clampedEnemy = (minEnemyDist > 1e6f) ? 40.0f : minEnemyDist;
        const float allyPenalty = (minAllyDist < 2.2f) ? -1000.0f : std::min(8.0f, minAllyDist * 0.25f);
        const float score = clampedEnemy + allyPenalty;
        if (score > bestScore) {
            bestScore = score;
            best = sp;
        }
    }
    return *best;
}

void LocalMatchSession::SpawnActor(SimActor& actor) {
    m_ragdolls.DespawnForActor(m_physics, actor.actorId);
    const auto sp = PickSafeSpawn(actor.teamId);
    actor.controller.SetPosition(sp.position);
    actor.controller.SetOrientation(sp.yawDeg, 0.0f);
    actor.combat.health = actor.combat.maxHealth;
    actor.combat.armor = actor.combat.maxArmor;
    actor.combat.alive = true;
    actor.combat.downed = false;
    actor.combat.reviveProgress = 0.0f;
    actor.combat.bleedOutRemainingSec = 0.0f;
    actor.combat.downedDamageCarry = 0.0f;
    actor.combat.suppressionTimer = 0.0f;
    actor.combat.suppressionStrength = 0.0f;
    actor.combat.spawnProtectionTimer = 1.5f;
    actor.combat.recentDamageIndicatorTimer = 0.0f;
    actor.flashBlindTimer = 0.0f;
    actor.empDisruptedTimer = 0.0f;
    actor.stimOverdriveTimer = 0.0f;
    actor.abilityActiveTimer = 0.0f;
    actor.abilityShieldTimer = 0.0f;
    actor.cloakTimer = 0.0f;
    actor.corrosiveSlowTimer = 0.0f;
    actor.sensorRevealTimer = 0.0f;
    actor.jumpPadCooldown = 0.0f;
    actor.onZipline = false;
    actor.hasBallisticShield = false;
    actor.ballisticShieldHp = 0.0f;
    actor.flowMomentum = 0.0f;
    actor.flowDecayDelayTimer = 0.0f;
    actor.spawnElapsedSec = 0.0f;
    actor.deathElapsedSec = 0.0f;
    actor.isCookingGrenade = false;
    actor.grenadeCookTimer = 0.0f;
    actor.leanAlpha = 0.0f;
    if (actor.throwableCounts[0] == 0 && !IsRoundBasedMode()) {
        actor.throwableCounts[0] = 1;
    }
    actor.grenadesRemaining = actor.throwableCounts[0];
    if (!actor.isBot && m_mode.id != "gungame") {
        actor.activeSlot = 0;
        actor.slotWeapons[0].Initialize(actor.slotWeapons[0].Def());
        actor.slotWeapons[1].Initialize(actor.slotWeapons[1].Def());
        actor.slotWeapons[2].Initialize(actor.slotWeapons[2].Def());
        actor.weapon = actor.slotWeapons[0];
    } else {
        actor.weapon.Initialize(actor.weapon.Def());
    }
    if (m_mode.id == "one_in_chamber") {
        SetupOneInChamberActor(actor);
    } else if (actor.isInfected) {
        ApplyInfectionRole(actor, actor.isAlphaInfected);
    }
    SyncHitboxBodies(actor);
}

void LocalMatchSession::SyncHitboxBodies(SimActor& actor) {
    JPH::BodyInterface& bi = m_physics.System().GetBodyInterface();
    if (!actor.combat.alive) {
        bi.SetPosition(actor.torsoHitboxBody, JPH::RVec3(0.0, -500.0, 0.0), JPH::EActivation::DontActivate);
        bi.SetPosition(actor.headHitboxBody, JPH::RVec3(0.0, -500.0, 0.0), JPH::EActivation::DontActivate);
        bi.SetPosition(actor.limbHitboxBody, JPH::RVec3(0.0, -500.0, 0.0), JPH::EActivation::DontActivate);
        return;
    }

    const glm::vec3 p = actor.controller.Position();
    const bool crouch = actor.controller.IsCrouching();
    const bool prone = actor.controller.IsProne();
    const glm::vec3 forward = actor.controller.PlanarForward();

    // Hitboxes follow the actor's facing and stance instead of staying as
    // world-axis-aligned standing boxes (which caused phantom side hits).
    glm::quat facing = glm::quat(glm::vec3(0.0f, glm::radians(actor.controller.YawDeg()), 0.0f));
    if (prone) {
        facing = facing * glm::quat(glm::vec3(glm::radians(90.0f), 0.0f, 0.0f));
    }
    const JPH::Quat jphFacing(facing.x, facing.y, facing.z, facing.w);
    for (const JPH::BodyID body : {actor.torsoHitboxBody, actor.headHitboxBody, actor.limbHitboxBody}) {
        if (body.IsInvalid()) continue;
        bi.SetRotation(body, jphFacing, JPH::EActivation::DontActivate);
    }

    const float torsoY = p.y + (prone ? 0.22f : (crouch ? 0.62f : 0.95f));
    const float limbY = p.y + (prone ? 0.14f : (crouch ? 0.24f : 0.30f));
    const float headY = p.y + (prone ? 0.24f : (crouch ? 1.18f : 1.60f));
    const glm::vec3 headShift = prone ? forward * 0.55f : glm::vec3(0.0f);

    bi.SetPosition(actor.torsoHitboxBody, JPH::RVec3(p.x, torsoY, p.z), JPH::EActivation::DontActivate);
    bi.SetPosition(actor.headHitboxBody,
        JPH::RVec3(p.x + headShift.x, headY, p.z + headShift.z), JPH::EActivation::DontActivate);
    bi.SetPosition(actor.limbHitboxBody, JPH::RVec3(p.x, limbY, p.z), JPH::EActivation::DontActivate);
}

void LocalMatchSession::RecordHitboxHistoryFrame() {
    if (!m_lagRewindEnabled) return;
    HitboxHistoryFrame frame;
    frame.simTick = m_simTick;
    frame.actors.reserve(m_actors.size());
    for (const auto& a : m_actors) {
        const glm::vec3 p = a->controller.Position();
        const bool crouch = a->controller.IsCrouching();
        const bool prone = a->controller.IsProne();
        const glm::vec3 forward = a->controller.PlanarForward();
        const float torsoY = p.y + (prone ? 0.22f : (crouch ? 0.62f : 0.95f));
        const float limbY = p.y + (prone ? 0.14f : (crouch ? 0.24f : 0.30f));
        const float headY = p.y + (prone ? 0.24f : (crouch ? 1.18f : 1.60f));
        const glm::vec3 headShift = prone ? forward * 0.55f : glm::vec3(0.0f);
        frame.actors.push_back(HitboxHistoryEntry{
            a->actorId,
            a->combat.alive,
            glm::vec3(p.x, torsoY, p.z),
            glm::vec3(p.x + headShift.x, headY, p.z + headShift.z),
            glm::vec3(p.x, limbY, p.z)
        });
    }
    m_hitboxHistory.push_back(std::move(frame));
    while (m_hitboxHistory.size() > std::max(1u, m_serverTickRateHz)) {
        m_hitboxHistory.pop_front();
    }
}

void LocalMatchSession::ApplyLagRewind(uint32_t rewindTicks, uint32_t shooterId) {
    if (!m_lagRewindEnabled || rewindTicks == 0 || m_hitboxHistory.empty()) return;
    const size_t idx = (rewindTicks >= m_hitboxHistory.size())
        ? 0
        : (m_hitboxHistory.size() - 1 - rewindTicks);
    const auto& hist = m_hitboxHistory[idx];
    JPH::BodyInterface& bi = m_physics.System().GetBodyInterface();
    for (const auto& entry : hist.actors) {
        if (entry.actorId == shooterId) continue;
        if (SimActor* target = FindActor(entry.actorId)) {
            if (!entry.alive) {
                bi.SetPosition(target->torsoHitboxBody, JPH::RVec3(0.0, -500.0, 0.0), JPH::EActivation::DontActivate);
                bi.SetPosition(target->headHitboxBody, JPH::RVec3(0.0, -500.0, 0.0), JPH::EActivation::DontActivate);
                bi.SetPosition(target->limbHitboxBody, JPH::RVec3(0.0, -500.0, 0.0), JPH::EActivation::DontActivate);
            } else {
                bi.SetPosition(target->torsoHitboxBody, JPH::RVec3(entry.torsoPos.x, entry.torsoPos.y, entry.torsoPos.z), JPH::EActivation::DontActivate);
                bi.SetPosition(target->headHitboxBody, JPH::RVec3(entry.headPos.x, entry.headPos.y, entry.headPos.z), JPH::EActivation::DontActivate);
                bi.SetPosition(target->limbHitboxBody, JPH::RVec3(entry.limbPos.x, entry.limbPos.y, entry.limbPos.z), JPH::EActivation::DontActivate);
            }
        }
    }
}

void LocalMatchSession::RestoreLatestHitboxes() {
    for (auto& a : m_actors) {
        SyncHitboxBodies(*a);
    }
}

void LocalMatchSession::SubmitLocalInput(const engine::input::PlayerInputCmd& cmd) {
    m_pendingLocalInput = cmd;
    if (!m_settings.headlessServer && m_localActorId != 0) {
        SubmitActorInput(m_localActorId, cmd, 0u);
    }
}

void LocalMatchSession::SubmitActorInput(uint32_t actorId, const engine::input::PlayerInputCmd& cmd, uint32_t rttMs) {
    if (SimActor* actor = FindActor(actorId)) {
        actor->pendingInput = cmd;
        actor->clientRttMs = rttMs;
    }
}

} // namespace gameplay::game_modes
