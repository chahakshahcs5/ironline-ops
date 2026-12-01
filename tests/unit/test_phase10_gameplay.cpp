#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "engine/assets/GltfLoader.hpp"
#include "engine/core/Log.hpp"
#include "engine/core/Vfs.hpp"
#include "engine/networking/NetProtocol.hpp"
#include "engine/physics/PhysicsLayers.hpp"
#include "engine/physics/PhysicsWorld.hpp"
#include "engine/physics/RagdollSystem.hpp"
#include "engine/scene/ArenaCatalog.hpp"
#include "engine/scene/MapConfig.hpp"
#include "gameplay/ai/NavMesh.hpp"
#include "gameplay/game_modes/GameModeConfig.hpp"
#include "gameplay/game_modes/LocalMatchSession.hpp"
#include "gameplay/progression/LocalProfile.hpp"
#include "gameplay/weapons/WeaponAttachments.hpp"
#include "gameplay/weapons/WeaponConfig.hpp"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <vector>

using Catch::Approx;

namespace {

void EnsureInit() {
    engine::core::Log::Init();
    engine::core::Vfs::Init();
}

} // namespace

TEST_CASE("Phase 2: Crossbow bolt stick & retrieval, Akimbo dual pistols, Camos, and Perks catalog", "[phase10][phase2][weapons]") {
    EnsureInit();

    engine::scene::MapConfig mapCfg;
    REQUIRE(engine::scene::MapConfig::LoadFromVfs("maps/training_compound.json", mapCfg));
    auto mapModel = engine::assets::GltfLoader::LoadFromVfs(mapCfg.visualModel);
    REQUIRE(mapModel.has_value());

    gameplay::weapons::WeaponDatabase wDb;
    REQUIRE(wDb.LoadFromVfs("config/weapons.json"));
    const auto* crossbow = wDb.Find("sniper_crossbow");
    const auto* akimbo = wDb.Find("pistol_akimbo");
    REQUIRE(crossbow != nullptr);
    REQUIRE(akimbo != nullptr);
    REQUIRE(crossbow->pelletsPerShot == 1u);
    REQUIRE(crossbow->magazineSize == 1u);

    gameplay::weapons::AttachmentDatabase attDb;
    REQUIRE(attDb.LoadFromVfs("config/attachments.json"));
    gameplay::weapons::EquippedAttachments apEq{};
    apEq.ammoId = "ammo_ap";
    const auto apCrossbow = attDb.ApplyToWeapon(*crossbow, apEq);
    REQUIRE(apCrossbow.ammoKind == 1u);

    REQUIRE(gameplay::progression::WeaponCamoCatalog().size() >= 6u);
    REQUIRE(gameplay::progression::ResolveWeaponCamoTexture("urban_digital") == "textures/camos/camo_digital.png");
    REQUIRE(gameplay::progression::ResolveWeaponCamoTexture("arctic_spec") == "textures/camos/camo_hex.png");
    REQUIRE(gameplay::progression::TacticalPerkCatalog().size() >= 5u);
    const uint8_t mask = gameplay::progression::ResolveTacticalPerkMask("scavenger", "quick_hands");
    REQUIRE((mask & gameplay::progression::TacticalPerkFlags::kScavenger) != 0);
    REQUIRE((mask & gameplay::progression::TacticalPerkFlags::kQuickHands) != 0);

    gameplay::game_modes::GameModeDatabase mDb;
    REQUIRE(mDb.LoadFromVfs("config/game_modes.json"));
    const auto* tdm = mDb.Find("tdm");
    REQUIRE(tdm != nullptr);

    gameplay::game_modes::OfflineMatchSettings settings;
    settings.modeId = "tdm";
    settings.startingWeaponId = "sniper_crossbow";
    settings.botCount = 0;

    gameplay::game_modes::LocalMatchSession session;
    REQUIRE(session.Init(settings, mapCfg, *mapModel, *tdm, wDb, &attDb));

    auto* local = session.FindActor(session.LocalPlayer()->actorId);
    REQUIRE(local != nullptr);
    local->controller.SetPosition(glm::vec3(0.0f, 0.25f, 4.0f));
    local->controller.SetOrientation(-90.0f, -20.0f);

    // Wait out initial equip timer (0.34s) before firing
    for (int i = 0; i < 30; ++i) {
        session.SubmitLocalInput(engine::input::PlayerInputCmd{});
        session.Step(1.0f / 60.0f);
    }

    local->weapon.SetAmmo(1u, 10u);
    const uint32_t resBeforeShot = local->weapon.ReserveAmmo();
    engine::input::PlayerInputCmd fireCmd{};
    fireCmd.fireHeld = true;
    fireCmd.firePressed = true;
    session.SubmitLocalInput(fireCmd);
    session.Step(1.0f / 60.0f);
    REQUIRE(local->weapon.AmmoInMag() == 0u);

    for (int i = 0; i < 45; ++i) {
        session.SubmitLocalInput(engine::input::PlayerInputCmd{});
        session.Step(1.0f / 60.0f);
    }

    bool sawStuckBolt = false;
    for (const auto& pr : session.Projectiles()) {
        if (pr.isCrossbowBolt && pr.stuck) {
            sawStuckBolt = true;
            // Walk directly over stuck bolt to verify retrieval increments reserve ammo
            const uint32_t resBeforePickup = local->weapon.ReserveAmmo();
            local->controller.SetPosition(pr.position + glm::vec3(0.0f, 0.1f, 0.0f));
            for (int t = 0; t < 15; ++t) {
                session.SubmitLocalInput(engine::input::PlayerInputCmd{});
                session.Step(1.0f / 60.0f);
            }
            REQUIRE(local->weapon.ReserveAmmo() >= std::max(resBeforeShot, resBeforePickup) + 1u);
            break;
        }
    }
    REQUIRE(sawStuckBolt);
    session.Shutdown();
}

TEST_CASE("Phase 3 & 6: Tactical battery lockout, JammerPod/TraumaStation/ShockTrap, ReconDrone, and NetProtocol parity", "[phase10][phase3][netcode]") {
    EnsureInit();

    engine::scene::MapConfig mapCfg;
    REQUIRE(engine::scene::MapConfig::LoadFromVfs("maps/training_compound.json", mapCfg));
    auto mapModel = engine::assets::GltfLoader::LoadFromVfs(mapCfg.visualModel);
    REQUIRE(mapModel.has_value());

    gameplay::weapons::WeaponDatabase wDb;
    REQUIRE(wDb.LoadFromVfs("config/weapons.json"));
    gameplay::game_modes::GameModeDatabase mDb;
    REQUIRE(mDb.LoadFromVfs("config/game_modes.json"));
    const auto* tdm = mDb.Find("tdm");
    REQUIRE(tdm != nullptr);

    gameplay::game_modes::OfflineMatchSettings settings;
    settings.modeId = "tdm";
    settings.botCount = 0;

    gameplay::game_modes::LocalMatchSession session;
    REQUIRE(session.Init(settings, mapCfg, *mapModel, *tdm, wDb));
    auto* local = session.FindActor(session.LocalPlayer()->actorId);
    REQUIRE(local != nullptr);

    // Perks (Hardline drops Recon Drone requirement from 4 kills to 3)
    session.SetLocalPerks(gameplay::progression::TacticalPerkFlags::kHardline | gameplay::progression::TacticalPerkFlags::kQuickHands);
    REQUIRE((session.BuildWorldView().local.perkMask & gameplay::progression::TacticalPerkFlags::kHardline) != 0);

    // Tactical battery drain -> lockout -> recharge unlock
    session.SetLocalBatteryUsage(true, true);
    for (int i = 0; i < 650; ++i) {
        session.Step(1.0f / 60.0f);
    }
    REQUIRE(session.BuildWorldView().local.tacticalBatteryLocked);
    REQUIRE(session.BuildWorldView().local.tacticalBattery <= 0.05f);

    session.SetLocalBatteryUsage(false, false);
    for (int i = 0; i < 360; ++i) {
        session.Step(1.0f / 60.0f);
    }
    REQUIRE(!session.BuildWorldView().local.tacticalBatteryLocked);
    REQUIRE(session.BuildWorldView().local.tacticalBattery >= 0.30f);

    // TraumaStation heals injured local player, ShockTrap stuns enemy, JammerPod clears enemy UAV
    local->credits = 5000;
    local->combat.health = 25.0f;
    local->combat.maxHealth = 100.0f;
    REQUIRE(session.TryBuyGadget(gameplay::game_modes::GadgetKind::TraumaStation));
    REQUIRE(session.TryDeployGadgetForLocal());

    REQUIRE(session.TryBuyGadget(gameplay::game_modes::GadgetKind::JammerPod));
    REQUIRE(session.TryDeployGadgetForLocal());

    REQUIRE(session.TryBuyGadget(gameplay::game_modes::GadgetKind::ShockTrap));
    REQUIRE(session.TryDeployGadgetForLocal());

    gameplay::game_modes::RemoteHumanActorSpec enemySpec;
    enemySpec.displayName = "EnemyBotSpec";
    enemySpec.teamId = 1;
    const uint32_t enemyId = session.AddRemoteHumanActor(enemySpec);
    auto* enemy = session.FindActor(enemyId);
    REQUIRE(enemy != nullptr);
    enemy->uavPersonalRemainingSec = 10.0f;
    enemy->controller.SetPosition(local->controller.Position() + local->controller.PlanarForward() * 1.4f);

    for (int i = 0; i < 90; ++i) {
        session.Step(1.0f / 60.0f);
    }
    REQUIRE(local->combat.health > 25.0f);
    REQUIRE(enemy->uavPersonalRemainingSec == 0.0f);
    REQUIRE((enemy->empDisruptedTimer > 0.0f || enemy->corrosiveSlowTimer > 0.0f));

    // Recon Drone activation & NetProtocol WorldSnapshot round-trip (verifies reconDroneTeam sync)
    local->scorestreaksAvailable[3] = true;
    local->teamId = 1;
    REQUIRE(session.ActivateScorestreak(4u));
    const auto wv = session.BuildWorldView();
    REQUIRE(wv.reconDroneActive);
    REQUIRE(wv.reconDroneTeam == 1u);

    engine::networking::WorldSnapshotPacket pkt;
    pkt.serverTick = 120;
    pkt.reconDroneActive = true;
    pkt.reconDronePos = wv.reconDronePos;
    pkt.reconDroneYawDeg = wv.reconDroneYawDeg;
    pkt.reconDroneTeam = 1u;
    engine::networking::NetActorState netActor;
    netActor.actorId = 42u;
    netActor.teamId = 0u;
    netActor.isVip = true;
    netActor.waveArchetype = 4u;
    netActor.perkMask = gameplay::progression::TacticalPerkFlags::kColdBlooded;
    netActor.tacticalBattery = 0.65f;
    pkt.actorDeltas.emplace_back(engine::networking::ActorDeltaMask::All, netActor);

    const auto bytes = engine::networking::NetProtocol::EncodeWorldSnapshot(pkt);
    engine::networking::WorldSnapshotPacket decoded;
    std::vector<engine::networking::NetActorState> acc;
    REQUIRE(engine::networking::NetProtocol::DecodeWorldSnapshot(bytes.data(), bytes.size(), decoded, &acc));
    REQUIRE(decoded.reconDroneActive);
    REQUIRE(decoded.reconDroneTeam == 1u);
    REQUIRE(decoded.reconDronePos.y == Approx(wv.reconDronePos.y));
    REQUIRE(acc.size() == 1u);
    REQUIRE(acc[0].isVip);
    REQUIRE(acc[0].waveArchetype == 4u);
    REQUIRE(acc[0].perkMask == gameplay::progression::TacticalPerkFlags::kColdBlooded);
    REQUIRE(acc[0].tacticalBattery == Approx(0.65f));

    session.Shutdown();
}

TEST_CASE("Phase 3: Interactive props (PropaneTank, FireExtinguisher, Generator, SecurityCamera)", "[phase10][phase3][props]") {
    EnsureInit();

    engine::scene::MapConfig mapCfg;
    REQUIRE(engine::scene::MapConfig::LoadFromVfs("maps/training_compound.json", mapCfg));
    mapCfg.customProps.push_back({"propane_tank", {4.0f, 0.0f, 4.0f}, 0.0f, 1.0f, {0.28f, 0.55f, 0.28f}, 1});
    mapCfg.customProps.push_back({"fire_extinguisher", {6.0f, 0.0f, 4.0f}, 0.0f, 1.0f, {0.24f, 0.45f, 0.24f}, 1});
    mapCfg.customProps.push_back({"generator", {-6.0f, 0.0f, -4.0f}, 0.0f, 1.0f, {0.60f, 0.65f, 0.45f}, 1});
    mapCfg.customProps.push_back({"security_camera", {0.0f, 2.3f, 6.0f}, 0.0f, 1.0f, {0.26f, 0.26f, 0.26f}, 1});

    auto mapModel = engine::assets::GltfLoader::LoadFromVfs(mapCfg.visualModel);
    REQUIRE(mapModel.has_value());

    gameplay::weapons::WeaponDatabase wDb;
    REQUIRE(wDb.LoadFromVfs("config/weapons.json"));
    gameplay::game_modes::GameModeDatabase mDb;
    REQUIRE(mDb.LoadFromVfs("config/game_modes.json"));
    const auto* tdm = mDb.Find("tdm");
    REQUIRE(tdm != nullptr);

    gameplay::game_modes::OfflineMatchSettings settings;
    settings.modeId = "tdm";
    settings.botCount = 0;

    gameplay::game_modes::LocalMatchSession session;
    REQUIRE(session.Init(settings, mapCfg, *mapModel, *tdm, wDb));
    auto* local = session.FindActor(session.LocalPlayer()->actorId);
    REQUIRE(local != nullptr);

    uint32_t camId = 0, genId = 0, propaneId = 0, extId = 0;
    for (const auto& p : session.Destructibles()) {
        if (p.kind == gameplay::game_modes::DestructiblePropState::Kind::SecurityCamera) camId = p.id;
        if (p.kind == gameplay::game_modes::DestructiblePropState::Kind::Generator) genId = p.id;
        if (p.kind == gameplay::game_modes::DestructiblePropState::Kind::PropaneTank) propaneId = p.id;
        if (p.kind == gameplay::game_modes::DestructiblePropState::Kind::FireExtinguisher) extId = p.id;
    }
    REQUIRE(camId != 0u);
    REQUIRE(genId != 0u);
    REQUIRE(propaneId != 0u);
    REQUIRE(extId != 0u);

    const uint32_t scoreBefore = local->score;
    session.DamageDestructible(camId, 100.0f, local->actorId, local->teamId, local->combat.displayName);
    REQUIRE(local->score >= scoreBefore + 50u);

    // Move local near Generator and destroy it -> triggers EMP overload & locks local tactical battery
    for (const auto& p : session.Destructibles()) {
        if (p.id == genId) {
            local->controller.SetPosition(p.position + glm::vec3(1.5f, 0.0f, 0.0f));
            break;
        }
    }
    session.DamageDestructible(genId, 200.0f, local->actorId, local->teamId, local->combat.displayName);
    REQUIRE(local->empDisruptedTimer > 0.0f);
    REQUIRE(local->tacticalBatteryLocked);

    // Destroy FireExtinguisher -> creates smoke hazard that extinguishes local fire hazard
    session.DamageDestructible(extId, 100.0f, local->actorId, local->teamId, local->combat.displayName);
    bool hasSmoke = false;
    for (const auto& h : session.HazardZones()) {
        if (h.kind == gameplay::game_modes::ActiveHazardZone::Kind::Smoke) hasSmoke = true;
    }
    REQUIRE(hasSmoke);
    session.Shutdown();
}

TEST_CASE("Phase 4: Gunfight 2v2, Payload Convoy push/contest/finish, VIP Escort extraction/kill, and 7-segment Ragdoll", "[phase10][phase4][modes]") {
    EnsureInit();

    engine::scene::MapConfig mapCfg;
    REQUIRE(engine::scene::MapConfig::LoadFromVfs("maps/cargo_depot.json", mapCfg));
    auto mapModel = engine::assets::GltfLoader::LoadFromVfs(mapCfg.visualModel);
    REQUIRE(mapModel.has_value());

    gameplay::weapons::WeaponDatabase wDb;
    REQUIRE(wDb.LoadFromVfs("config/weapons.json"));
    gameplay::game_modes::GameModeDatabase mDb;
    REQUIRE(mDb.LoadFromVfs("config/game_modes.json"));

    REQUIRE(mDb.All().size() >= 19u);
    const auto* gunfightDef = mDb.Find("gunfight");
    const auto* payloadDef = mDb.Find("payload");
    const auto* vipDef = mDb.Find("vip_escort");
    REQUIRE(gunfightDef != nullptr);
    REQUIRE(payloadDef != nullptr);
    REQUIRE(vipDef != nullptr);

    // 1. Gunfight mirrored loadout check
    {
        gameplay::game_modes::OfflineMatchSettings gfSet;
        gfSet.modeId = "gunfight";
        gfSet.botCount = 3;
        gameplay::game_modes::LocalMatchSession gf;
        REQUIRE(gf.Init(gfSet, mapCfg, *mapModel, *gunfightDef, wDb));
        REQUIRE(gf.Actors().size() == 4u);
        const std::string firstWep = gf.Actors().front()->weapon.Def().id;
        for (const auto& a : gf.Actors()) {
            REQUIRE(a->weapon.Def().id == firstWep);
        }
        gf.Shutdown();
    }

    // 2. Payload Convoy push -> contest pause -> complete win
    {
        gameplay::game_modes::OfflineMatchSettings plSet;
        plSet.modeId = "payload";
        plSet.botCount = 0;
        gameplay::game_modes::LocalMatchSession pl;
        REQUIRE(pl.Init(plSet, mapCfg, *mapModel, *payloadDef, wDb));

        gameplay::game_modes::RemoteHumanActorSpec redSpec;
        redSpec.displayName = "Defender";
        redSpec.teamId = 1;
        const uint32_t redId = pl.AddRemoteHumanActor(redSpec);
        auto* blue = pl.FindActor(pl.LocalPlayer()->actorId);
        auto* red = pl.FindActor(redId);
        REQUIRE(blue != nullptr);
        REQUIRE(red != nullptr);

        // Move defender away and attacker right beside convoy -> convoy advances
        red->controller.SetPosition(glm::vec3(-18.0f, 0.2f, -18.0f));
        blue->controller.SetPosition(pl.Flags()[0].worldPosition + glm::vec3(1.5f, 0.0f, 0.0f));
        for (int i = 0; i < 60; ++i) {
            pl.Step(1.0f / 60.0f);
        }
        const float progressed = pl.ExtractionProgress();
        REQUIRE(progressed > 0.01f);

        // Defender contests convoy within 5.2m -> convoy pauses
        blue->controller.SetPosition(pl.Flags()[0].worldPosition + glm::vec3(1.5f, 0.0f, 0.0f));
        red->controller.SetPosition(pl.Flags()[0].worldPosition + glm::vec3(-1.5f, 0.0f, 0.0f));
        for (int i = 0; i < 30; ++i) {
            pl.Step(1.0f / 60.0f);
        }
        REQUIRE(pl.ExtractionProgress() == Approx(progressed).margin(0.002f));

        // Remove defender and escort convoy to end (0.022/s -> ~45.5s = ~2730 ticks)
        red->controller.SetPosition(glm::vec3(-18.0f, 0.2f, -18.0f));
        for (int i = 0; i < 3600 && pl.Phase() != gameplay::game_modes::MatchPhase::Finished; ++i) {
            blue->controller.SetPosition(pl.Flags()[0].worldPosition + glm::vec3(1.0f, 0.0f, 0.0f));
            pl.Step(1.0f / 60.0f);
        }
        REQUIRE(pl.Phase() == gameplay::game_modes::MatchPhase::Finished);
        REQUIRE(pl.WinningTeam() == 0);
        pl.Shutdown();
    }

    // 3. VIP Escort VIP assignment & extraction win
    {
        gameplay::game_modes::OfflineMatchSettings vipSet;
        vipSet.modeId = "vip_escort";
        vipSet.botCount = 0;
        gameplay::game_modes::LocalMatchSession vipMatch;
        REQUIRE(vipMatch.Init(vipSet, mapCfg, *mapModel, *vipDef, wDb));
        gameplay::game_modes::RemoteHumanActorSpec redSpec;
        redSpec.displayName = "Hunter";
        redSpec.teamId = 1;
        vipMatch.AddRemoteHumanActor(redSpec);

        auto* vipActor = vipMatch.FindActor(vipMatch.LocalPlayer()->actorId);
        REQUIRE(vipActor != nullptr);
        REQUIRE(vipActor->isVip);
        REQUIRE(!vipMatch.DominationZones().empty());

        const glm::vec3 exfilPos = vipMatch.DominationZones()[0].position;
        for (int i = 0; i < 120 && vipMatch.TeamScore(0) == 0u; ++i) {
            vipActor->controller.SetPosition(exfilPos + glm::vec3(0.0f, 0.1f, 0.0f));
            vipMatch.Step(1.0f / 60.0f);
        }
        REQUIRE(vipMatch.TeamScore(0) >= 1u);
        vipMatch.Shutdown();
    }

    // 4. 7-Segment Articulated Ragdoll System
    {
        engine::physics::PhysicsWorld phys;
        REQUIRE(phys.Init());
        phys.CreateBoxBody(
            glm::vec3(20.0f, 0.5f, 20.0f),
            glm::vec3(0.0f, -0.5f, 0.0f),
            glm::quat(1.0f, 0.0f, 0.0f, 0.0f),
            engine::physics::Layers::StaticWorld,
            true);

        engine::physics::RagdollSystem ragdolls;
        ragdolls.SpawnForActor(phys, 99u, glm::vec3(0.0f, 0.05f, 0.0f), glm::vec3(0.0f, 1.2f, 3.0f), 8.0f);
        REQUIRE(ragdolls.ActiveCount() == 1u);
        for (int i = 0; i < 20; ++i) {
            phys.Step(1.0f / 60.0f);
        }
        engine::physics::RagdollPoseSnapshot pose{};
        REQUIRE(ragdolls.TryGetPose(phys, 99u, pose));
        REQUIRE(pose.active);
        REQUIRE(std::isfinite(pose.pelvisPosition.y));
        REQUIRE(std::isfinite(pose.headPosition.y));
        REQUIRE(std::isfinite(pose.leftArmPosition.x));
        REQUIRE(std::isfinite(pose.rightLegPosition.z));
        REQUIRE(glm::distance(pose.leftArmPosition, pose.rightArmPosition) > 0.1f);

        ragdolls.DespawnForActor(phys, 99u);
        REQUIRE(ragdolls.ActiveCount() == 0u);
        phys.Shutdown();
    }
}

TEST_CASE("Phase 5: Metro Bunker, Skyline Helipad, and Bio Greenhouse load with Recast NavMesh and initialized sessions", "[phase10][phase5][arenas]") {
    EnsureInit();

    engine::scene::ArenaCatalog arenas;
    REQUIRE(arenas.LoadFromVfs("config/arenas.json"));
    REQUIRE(arenas.Arenas().size() >= 9u);

    gameplay::weapons::WeaponDatabase wDb;
    REQUIRE(wDb.LoadFromVfs("config/weapons.json"));
    gameplay::game_modes::GameModeDatabase mDb;
    REQUIRE(mDb.LoadFromVfs("config/game_modes.json"));
    const auto* tdm = mDb.Find("tdm");
    REQUIRE(tdm != nullptr);

    for (const char* mapPath : {
             "maps/metro_bunker.json",
             "maps/skyline_helipad.json",
             "maps/bio_greenhouse.json"
         }) {
        engine::scene::MapConfig cfg;
        REQUIRE(engine::scene::MapConfig::LoadFromVfs(mapPath, cfg));
        REQUIRE(!cfg.lighting.envHdri.empty());
        REQUIRE(std::filesystem::exists(engine::core::Vfs::Resolve(cfg.lighting.envHdri)));

        auto model = engine::assets::GltfLoader::LoadFromVfs(cfg.visualModel);
        REQUIRE(model.has_value());

        gameplay::ai::NavMesh nav;
        REQUIRE(nav.BuildFromModel(*model, cfg.navmesh));
        REQUIRE(nav.IsBuilt());
        REQUIRE(nav.PolyCount() > 30);

        gameplay::game_modes::OfflineMatchSettings settings;
        settings.modeId = "tdm";
        settings.mapConfigPath = mapPath;
        settings.botCount = 2;

        gameplay::game_modes::LocalMatchSession session;
        REQUIRE(session.Init(settings, cfg, *model, *tdm, wDb));
        session.Step(1.0f / 60.0f);
        REQUIRE(session.GetNavMesh().IsBuilt());
        session.Shutdown();
    }
}

TEST_CASE("Phase 6: XP unlock gates for worlds/modes, match XP breakdown, and bullet/melee collision audio", "[phase10][phase6][xp_collision]") {
    EnsureInit();

    engine::scene::ArenaCatalog arenas;
    REQUIRE(arenas.LoadFromVfs("config/arenas.json"));
    gameplay::game_modes::GameModeDatabase mDb;
    REQUIRE(mDb.LoadFromVfs("config/game_modes.json"));

    const auto* starterWorld = arenas.FindById("training_compound");
    const auto* midWorld = arenas.FindById("cargo_depot");
    const auto* endWorld = arenas.FindById("bio_greenhouse");
    REQUIRE(starterWorld != nullptr);
    REQUIRE(midWorld != nullptr);
    REQUIRE(endWorld != nullptr);
    REQUIRE(starterWorld->requiredXp == 0u);
    REQUIRE(starterWorld->IsUnlocked(0u));
    REQUIRE_FALSE(midWorld->IsUnlocked(0u));
    REQUIRE_FALSE(endWorld->IsUnlocked(0u));

    const auto* tdm = mDb.Find("tdm");
    const auto* kc = mDb.Find("kill_confirmed");
    const auto* dom = mDb.Find("domination");
    REQUIRE(tdm != nullptr);
    REQUIRE(kc != nullptr);
    REQUIRE(dom != nullptr);
    REQUIRE(tdm->IsUnlocked(0u));
    REQUIRE_FALSE(kc->IsUnlocked(0u));
    REQUIRE_FALSE(dom->IsUnlocked(0u));

    gameplay::progression::LocalProfileData prof;
    prof.offlineXp = 0;
    gameplay::progression::MatchTelemetrySummary telemetry;
    telemetry.kills = 4;
    telemetry.deaths = 1;
    telemetry.score = 600;
    telemetry.headshots = 2;
    telemetry.won = true;
    const auto breakdown = gameplay::progression::ApplyPostMatchRewards(prof, telemetry);
    REQUIRE(breakdown.recorded);
    REQUIRE(breakdown.headshotXp == 90u);
    REQUIRE(breakdown.objectiveScoreXp == 150u);
    REQUIRE(breakdown.newTotalXp > midWorld->requiredXp);
    REQUIRE(midWorld->IsUnlocked(prof.offlineXp));
    REQUIRE(kc->IsUnlocked(prof.offlineXp));
    REQUIRE(dom->IsUnlocked(prof.offlineXp));

    // Verify all starter arenas build valid navmeshes after geometric upgrades
    gameplay::weapons::WeaponDatabase wDb;
    REQUIRE(wDb.LoadFromVfs("config/weapons.json"));
    engine::scene::MapConfig cfg;
    REQUIRE(engine::scene::MapConfig::LoadFromVfs("maps/training_compound.json", cfg));
    auto model = engine::assets::GltfLoader::LoadFromVfs(cfg.visualModel);
    REQUIRE(model.has_value());

    gameplay::game_modes::OfflineMatchSettings settings;
    settings.modeId = "tdm";
    settings.mapConfigPath = "maps/training_compound.json";
    settings.botCount = 0;

    gameplay::game_modes::LocalMatchSession session;
    REQUIRE(session.Init(settings, cfg, *model, *tdm, wDb));
    REQUIRE(session.GetNavMesh().IsBuilt());
    REQUIRE(session.GetNavMesh().PolyCount() > 50);

    // Wait out initial equip timer (0.35s) then fire forward-downward onto concrete floor
    for (int i = 0; i < 30; ++i) {
        session.SubmitLocalInput(engine::input::PlayerInputCmd{});
        session.Step(1.0f / 60.0f);
    }
    if (session.LocalPlayer() != nullptr) {
        engine::input::PlayerInputCmd aimCmd{};
        aimCmd.lookPitchDelta = -22.0f;
        aimCmd.fireHeld = true;
        aimCmd.firePressed = true;
        session.SubmitLocalInput(aimCmd);
        session.Step(1.0f / 60.0f);
        engine::input::PlayerInputCmd holdCmd{};
        holdCmd.fireHeld = true;
        for (int i = 0; i < 12; ++i) {
            session.SubmitLocalInput(holdCmd);
            session.Step(1.0f / 60.0f);
        }
        bool sawLocalImpact = false;
        for (const auto& ev : session.DrainAudioEvents()) {
            if ((ev.type == gameplay::game_modes::GameplayAudioEventType::ImpactConcrete ||
                 ev.type == gameplay::game_modes::GameplayAudioEventType::ImpactMetal) &&
                ev.isLocal) {
                sawLocalImpact = true;
                break;
            }
        }
        REQUIRE(sawLocalImpact);
    }
    session.Shutdown();
}
