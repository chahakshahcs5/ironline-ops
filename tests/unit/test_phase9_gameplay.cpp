#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "engine/assets/GltfLoader.hpp"
#include "engine/core/Log.hpp"
#include "engine/core/Vfs.hpp"
#include "engine/networking/NetProtocol.hpp"
#include "engine/scene/MapConfig.hpp"
#include "gameplay/ai/BotBrain.hpp"
#include "gameplay/game_modes/GameModeConfig.hpp"
#include "gameplay/game_modes/LocalMatchSession.hpp"
#include "gameplay/player/OperatorCatalog.hpp"
#include "gameplay/progression/CareerCatalog.hpp"
#include "gameplay/progression/ContractsCatalog.hpp"
#include "gameplay/progression/LocalProfile.hpp"
#include "gameplay/weapons/WeaponAttachments.hpp"
#include "gameplay/weapons/WeaponConfig.hpp"

#include <algorithm>
#include <cmath>
#include <unordered_set>

using Catch::Approx;

TEST_CASE("Phase 1: All 7 operators have unique abilities and role passives loaded from operators.json", "[phase9][phase1][operators]") {
    engine::core::Log::Init();
    engine::core::Vfs::Init();

    gameplay::player::OperatorDatabase opDb;
    REQUIRE(opDb.LoadFromVfs("config/operators.json"));
    REQUIRE(opDb.All().size() == 7u);

    std::unordered_set<uint8_t> abilities;
    for (const auto& op : opDb.All()) {
        REQUIRE(op.ability != gameplay::player::OperatorAbility::None);
        abilities.insert(static_cast<uint8_t>(op.ability));
        REQUIRE(!op.abilityName.empty());
        REQUIRE(!op.passiveDescription.empty());
    }
    REQUIRE(abilities.size() == 7u);

    const auto* hazmat = opDb.Find("hazmat");
    REQUIRE(hazmat != nullptr);
    REQUIRE(hazmat->ability == gameplay::player::OperatorAbility::CorrosiveCloud);
    REQUIRE(hazmat->hazardImmune);

    const auto* enforcer = opDb.Find("enforcer");
    REQUIRE(enforcer != nullptr);
    REQUIRE(enforcer->blastResistMult == Approx(0.65f));

    const auto* wraith = opDb.Find("wraith");
    REQUIRE(wraith != nullptr);
    REQUIRE(wraith->ability == gameplay::player::OperatorAbility::ActiveCloak);

    const auto* ronin = opDb.Find("ronin");
    REQUIRE(ronin != nullptr);
    REQUIRE(ronin->ability == gameplay::player::OperatorAbility::HoloDecoyDash);
    REQUIRE(ronin->silentMovement);

    const auto* striker = opDb.Find("striker");
    REQUIRE(striker != nullptr);
    REQUIRE(striker->ability == gameplay::player::OperatorAbility::BreachCharge);
    REQUIRE(striker->gadgetDamageMult == Approx(1.35f));
}

TEST_CASE("Phase 1: CorrosiveCloud, ActiveCloak, HoloDecoyDash, BreachCharge, and role passives function end-to-end", "[phase9][phase1][abilities]") {
    engine::core::Log::Init();
    engine::core::Vfs::Init();

    engine::scene::MapConfig mapCfg;
    REQUIRE(engine::scene::MapConfig::LoadFromVfs("maps/training_compound.json", mapCfg));
    auto mapModel = engine::assets::GltfLoader::LoadFromVfs(mapCfg.visualModel);
    REQUIRE(mapModel.has_value());

    gameplay::weapons::WeaponDatabase wDb;
    REQUIRE(wDb.LoadFromVfs("config/weapons.json"));
    gameplay::weapons::AttachmentDatabase aDb;
    REQUIRE(aDb.LoadFromVfs("config/attachments.json"));
    gameplay::game_modes::GameModeDatabase mDb;
    REQUIRE(mDb.LoadFromVfs("config/game_modes.json"));
    gameplay::player::OperatorDatabase opDb;
    REQUIRE(opDb.LoadFromVfs("config/operators.json"));

    const auto* tdm = mDb.Find("tdm");
    REQUIRE(tdm != nullptr);

    const auto* hazmatOp = opDb.Find("hazmat");
    REQUIRE(hazmatOp != nullptr);

    gameplay::game_modes::OfflineMatchSettings settings;
    settings.mapConfigPath = "maps/training_compound.json";
    settings.modeId = "tdm";
    settings.botCount = 1;
    settings.botDifficulty = gameplay::ai::BotDifficulty::Hard;
    settings.operatorId = hazmatOp->id;
    settings.operatorSkinIndex = hazmatOp->skinIndex;
    settings.operatorMaxHealth = hazmatOp->maxHealth;
    settings.operatorMaxArmor = hazmatOp->maxArmor;
    settings.operatorAbility = static_cast<uint8_t>(hazmatOp->ability);
    settings.operatorAbilityCooldown = hazmatOp->abilityCooldownSec;
    settings.operatorHazardImmune = hazmatOp->hazardImmune;

    gameplay::game_modes::LocalMatchSession session;
    REQUIRE(session.Init(settings, mapCfg, *mapModel, *tdm, wDb, &aDb));
    auto& actors = session.Actors();
    REQUIRE(actors.size() == 2u);

    // 1. Hazmat deploys Corrosive Cloud onto enemy bot -> strips armor & slows enemy while Hazmat stays unharmed.
    actors[0]->controller.SetPosition(glm::vec3(0.0f, 0.2f, 6.0f));
    actors[0]->controller.SetOrientation(-90.0f, 0.0f); // facing -Z
    actors[1]->controller.SetPosition(glm::vec3(0.0f, 0.2f, 3.0f));
    actors[0]->combat.spawnProtectionTimer = 0.0f;
    actors[1]->combat.spawnProtectionTimer = 0.0f;
    actors[1]->empDisruptedTimer = 5.0f;
    const float botInitArmor = actors[1]->combat.armor;
    const float hazInitHp = actors[0]->combat.health;

    engine::input::PlayerInputCmd abilityCmd{};
    abilityCmd.abilityPressed = true;
    session.SubmitLocalInput(abilityCmd);
    for (int i = 0; i < 45; ++i) {
        session.Step(1.0f / 60.0f);
        actors[0]->controller.SetPosition(glm::vec3(0.0f, 0.2f, 3.5f));
        actors[1]->controller.SetPosition(glm::vec3(0.0f, 0.2f, 3.0f));
    }
    REQUIRE(session.HazardZones().size() >= 1u);
    REQUIRE(session.HazardZones().back().kind == gameplay::game_modes::ActiveHazardZone::Kind::Corrosive);
    REQUIRE(actors[1]->combat.armor < botInitArmor);
    REQUIRE(actors[1]->corrosiveSlowTimer > 0.0f);
    REQUIRE(actors[0]->combat.health == Approx(hazInitHp));

    // 2. Wraith ActiveCloak hides Wraith from bot perception at medium range and replicates via NetProtocol.
    const auto* wraithOp = opDb.Find("wraith");
    REQUIRE(wraithOp != nullptr);
    session.SetLocalOperator(
        wraithOp->id, wraithOp->skinIndex, wraithOp->maxHealth, wraithOp->maxArmor,
        wraithOp->speedMult, wraithOp->reloadMult, wraithOp->creditMult, wraithOp->headshotBonusMult,
        static_cast<uint8_t>(wraithOp->ability), wraithOp->abilityCooldownSec,
        wraithOp->reviveSpeedMult, wraithOp->suppressionResistMult,
        wraithOp->hazardImmune, wraithOp->blastResistMult, wraithOp->silentMovement, wraithOp->gadgetDamageMult);
    actors[0]->abilityCooldown = 0.0f;
    actors[0]->controller.SetPosition(glm::vec3(0.0f, 0.2f, 16.0f));
    actors[1]->controller.SetPosition(glm::vec3(0.0f, 0.2f, 2.0f));
    actors[1]->controller.SetOrientation(90.0f, 0.0f); // looking +Z toward Wraith (14m away)
    session.SubmitLocalInput(abilityCmd);
    session.Step(1.0f / 60.0f);
    REQUIRE(actors[0]->cloakTimer > 5.0f);
    REQUIRE(session.BuildSnapshot().actors[0].isCloaked);
    REQUIRE(session.BuildWorldView().local.isCloaked);
    for (int i = 0; i < 15; ++i) {
        session.Step(1.0f / 60.0f);
    }
    REQUIRE_FALSE(actors[1]->botBrain->HasVisibleEnemy());

    // 3. NetProtocol v5 round-trips isCloaked, isCorroded, operatorAbility, abilityActiveTimer.
    engine::networking::NetActorState netSt;
    netSt.actorId = 7u;
    netSt.isCloaked = true;
    netSt.isCorroded = true;
    netSt.operatorAbility = static_cast<uint8_t>(gameplay::player::OperatorAbility::ActiveCloak);
    netSt.abilityActiveTimer = 4.25f;
    engine::networking::WorldSnapshotPacket pkt;
    pkt.serverTick = 12u;
    pkt.actorDeltas.emplace_back(engine::networking::ActorDeltaMask::All, netSt);
    const auto bytes = engine::networking::NetProtocol::EncodeWorldSnapshot(pkt);
    engine::networking::WorldSnapshotPacket decoded;
    std::vector<engine::networking::NetActorState> accum;
    REQUIRE(engine::networking::NetProtocol::DecodeWorldSnapshot(bytes.data(), bytes.size(), decoded, &accum));
    REQUIRE(accum.size() == 1u);
    REQUIRE(accum[0].isCloaked);
    REQUIRE(accum[0].isCorroded);
    REQUIRE(accum[0].operatorAbility == static_cast<uint8_t>(gameplay::player::OperatorAbility::ActiveCloak));
    REQUIRE(accum[0].abilityActiveTimer == Approx(4.25f));

    // 4. Ronin HoloDecoyDash spawns a Decoy hazard and launches forward.
    const auto* roninOp = opDb.Find("ronin");
    REQUIRE(roninOp != nullptr);
    session.SetLocalOperator(
        roninOp->id, roninOp->skinIndex, roninOp->maxHealth, roninOp->maxArmor,
        roninOp->speedMult, roninOp->reloadMult, roninOp->creditMult, roninOp->headshotBonusMult,
        static_cast<uint8_t>(roninOp->ability), roninOp->abilityCooldownSec,
        roninOp->reviveSpeedMult, roninOp->suppressionResistMult,
        roninOp->hazardImmune, roninOp->blastResistMult, roninOp->silentMovement, roninOp->gadgetDamageMult);
    actors[0]->abilityCooldown = 0.0f;
    actors[0]->cloakTimer = 0.0f;
    const size_t hazardsBefore = session.HazardZones().size();
    session.SubmitLocalInput(abilityCmd);
    session.Step(1.0f / 60.0f);
    REQUIRE(session.HazardZones().size() == hazardsBefore + 1u);
    REQUIRE(session.HazardZones().back().kind == gameplay::game_modes::ActiveHazardZone::Kind::Decoy);
    REQUIRE(actors[0]->controller.PlanarSpeed() > 5.0f);

    // 5. Striker BreachCharge shatters enemy ballistic shield & damages/knocks back hostiles in cone.
    const auto* strikerOp = opDb.Find("striker");
    REQUIRE(strikerOp != nullptr);
    session.SetLocalOperator(
        strikerOp->id, strikerOp->skinIndex, strikerOp->maxHealth, strikerOp->maxArmor,
        strikerOp->speedMult, strikerOp->reloadMult, strikerOp->creditMult, strikerOp->headshotBonusMult,
        static_cast<uint8_t>(strikerOp->ability), strikerOp->abilityCooldownSec,
        strikerOp->reviveSpeedMult, strikerOp->suppressionResistMult,
        strikerOp->hazardImmune, strikerOp->blastResistMult, strikerOp->silentMovement, strikerOp->gadgetDamageMult);
    actors[0]->abilityCooldown = 0.0f;
    actors[0]->controller.SetPosition(glm::vec3(0.0f, 0.2f, 10.0f));
    actors[0]->controller.SetOrientation(-90.0f, 0.0f);
    actors[1]->controller.SetPosition(glm::vec3(0.0f, 0.2f, 6.5f));
    actors[1]->hasBallisticShield = true;
    actors[1]->ballisticShieldHp = 130.0f;
    actors[1]->combat.spawnProtectionTimer = 0.0f;
    const float botHpBeforeBreach = actors[1]->combat.health + actors[1]->combat.armor;
    session.SubmitLocalInput(abilityCmd);
    session.Step(1.0f / 60.0f);
    REQUIRE_FALSE(actors[1]->hasBallisticShield);
    REQUIRE((actors[1]->combat.health + actors[1]->combat.armor) < botHpBeforeBreach);
}

TEST_CASE("Phase 2: Game modes catalog (16 modes), Tactical Econ round carryover/loss-streak, and Wave Survival archetypes", "[phase9][phase2][modes]") {
    engine::core::Log::Init();
    engine::core::Vfs::Init();

    engine::scene::MapConfig mapCfg;
    REQUIRE(engine::scene::MapConfig::LoadFromVfs("maps/training_compound.json", mapCfg));
    auto mapModel = engine::assets::GltfLoader::LoadFromVfs(mapCfg.visualModel);
    REQUIRE(mapModel.has_value());

    gameplay::weapons::WeaponDatabase wDb;
    REQUIRE(wDb.LoadFromVfs("config/weapons.json"));
    gameplay::weapons::AttachmentDatabase aDb;
    REQUIRE(aDb.LoadFromVfs("config/attachments.json"));
    gameplay::game_modes::GameModeDatabase mDb;
    REQUIRE(mDb.LoadFromVfs("config/game_modes.json"));

    REQUIRE(mDb.All().size() >= 16u);
    REQUIRE(mDb.Find("infection") != nullptr);
    REQUIRE(mDb.Find("extraction") != nullptr);
    REQUIRE(mDb.Find("one_in_chamber") != nullptr);

    // 1. Tactical Economy: buy LightKevlar, kill bot -> win round -> survivor keeps armor/weapon & +3000cr, loser gets +1400cr & stripped armor + 3s freeze
    {
        gameplay::game_modes::OfflineMatchSettings settings;
        settings.mapConfigPath = "maps/training_compound.json";
        settings.modeId = "tactical_econ";
        settings.botCount = 1;
        settings.botDifficulty = gameplay::ai::BotDifficulty::Easy;

        gameplay::game_modes::LocalMatchSession session;
        REQUIRE(session.Init(settings, mapCfg, *mapModel, *mDb.Find("tactical_econ"), wDb, &aDb));
        auto& actors = session.Actors();
        REQUIRE(actors.size() == 2u);
        REQUIRE(session.TryBuyArmor(gameplay::combat::ArmorTier::LightKevlar));
        actors[0]->credits = 5000;
        REQUIRE(session.TryBuyWeapon("ar_scar"));
        const int32_t survivorCreditsBefore = actors[0]->credits;
        const int32_t botCreditsBefore = actors[1]->credits;

        // Mark enemy bot eliminated so Team 0 wins Round 1
        actors[1]->combat.spawnProtectionTimer = 0.0f;
        actors[1]->combat.health = 0.0f;
        actors[1]->combat.armor = 0.0f;
        actors[1]->combat.alive = false;
        session.Step(1.0f / 60.0f);

        REQUIRE(session.BuildSnapshot().teamScores[0] == 1u);
        REQUIRE(session.RoundFreezeRemainingSec() > 2.0f);
        REQUIRE(actors[0]->credits == survivorCreditsBefore + 3000);
        REQUIRE(actors[1]->credits == botCreditsBefore + 1400);
        REQUIRE(actors[0]->slotWeapons[0].Def().id == "ar_scar");
        REQUIRE(actors[0]->combat.armorTier == gameplay::combat::ArmorTier::LightKevlar);
        REQUIRE(actors[1]->combat.armorTier == gameplay::combat::ArmorTier::None);
        session.Shutdown();
    }

    // 2. Wave Survival: clearing wave 1 triggers restock + spawns Wave 2 specialized archetypes
    {
        gameplay::game_modes::OfflineMatchSettings settings;
        settings.mapConfigPath = "maps/training_compound.json";
        settings.modeId = "wave_survival";
        settings.operatorMaxHealth = 100.0f;
        settings.botCount = 2;
        settings.botDifficulty = gameplay::ai::BotDifficulty::Easy;

        gameplay::game_modes::LocalMatchSession session;
        REQUIRE(session.Init(settings, mapCfg, *mapModel, *mDb.Find("wave_survival"), wDb, &aDb));
        auto& actors = session.Actors();
        REQUIRE(actors.size() == 3u);
        actors[0]->combat.health = 50.0f;
        actors[0]->spareArmorPlates = 0u;
        for (size_t i = 1; i < actors.size(); ++i) {
            actors[i]->combat.health = 0.0f;
            actors[i]->combat.alive = false;
        }
        session.Step(1.0f / 60.0f);
        REQUIRE(actors[0]->combat.health >= 89.0f);
        REQUIRE(actors[0]->spareArmorPlates == 1u);

        // Step past 6.0s wave break -> Wave 2 spawns specialized archetypes
        for (int i = 0; i < 370; ++i) {
            session.Step(1.0f / 60.0f);
        }
        REQUIRE(session.BuildWorldView().currentWave == 2u);
        bool sawArchetype = false;
        for (size_t i = 1; i < actors.size(); ++i) {
            REQUIRE(actors[i]->combat.alive);
            if (actors[i]->waveArchetype != 0u) sawArchetype = true;
        }
        REQUIRE(sawArchetype);
        session.Shutdown();
    }
}

TEST_CASE("Phase 2: Infection, Extraction, One in the Chamber modes and NetProtocol v6 roundtrip", "[phase9][phase2][newmodes]") {
    engine::core::Log::Init();
    engine::core::Vfs::Init();

    engine::scene::MapConfig mapCfg;
    REQUIRE(engine::scene::MapConfig::LoadFromVfs("maps/training_compound.json", mapCfg));
    auto mapModel = engine::assets::GltfLoader::LoadFromVfs(mapCfg.visualModel);
    REQUIRE(mapModel.has_value());
    gameplay::weapons::WeaponDatabase wDb;
    REQUIRE(wDb.LoadFromVfs("config/weapons.json"));
    gameplay::weapons::AttachmentDatabase aDb;
    REQUIRE(aDb.LoadFromVfs("config/attachments.json"));
    gameplay::game_modes::GameModeDatabase mDb;
    REQUIRE(mDb.LoadFromVfs("config/game_modes.json"));

    // 1. Infection: Patient Zero converts Survivors on strike; Infected team wins when 0 survivors remain.
    {
        gameplay::game_modes::OfflineMatchSettings settings;
        settings.mapConfigPath = "maps/training_compound.json";
        settings.modeId = "infection";
        settings.botCount = 1;
        settings.botDifficulty = gameplay::ai::BotDifficulty::Normal;

        gameplay::game_modes::LocalMatchSession session;
        REQUIRE(session.Init(settings, mapCfg, *mapModel, *mDb.Find("infection"), wDb, &aDb));
        auto& infActors = session.Actors();
        REQUIRE(infActors.size() == 2u);
        REQUIRE_FALSE(infActors[0]->isInfected);
        REQUIRE(infActors[1]->isInfected);
        REQUIRE(infActors[1]->isAlphaInfected);
        REQUIRE(infActors[1]->teamId == 1u);

        infActors[0]->combat.spawnProtectionTimer = 0.0f;
        infActors[0]->combat.armor = 0.0f;
        infActors[0]->combat.health = 10.0f;
        infActors[1]->controller.SetPosition(glm::vec3(0.0f, 0.2f, 6.0f));
        infActors[1]->controller.SetOrientation(-90.0f, 0.0f);
        infActors[0]->controller.SetPosition(glm::vec3(0.0f, 0.2f, 4.6f));
        infActors[1]->empDisruptedTimer = 0.0f;
        for (int i = 0; i < 120 && !infActors[0]->isInfected; ++i) {
            engine::input::PlayerInputCmd noop{};
            session.SubmitLocalInput(noop);
            session.Step(1.0f / 60.0f);
        }
        REQUIRE(infActors[0]->isInfected);
        REQUIRE(infActors[0]->teamId == 1u);
        const auto snap = session.BuildSnapshot();
        REQUIRE(snap.phase == gameplay::game_modes::MatchPhase::Finished);
        REQUIRE(snap.winningTeam == 1);
        session.Shutdown();
    }

    // 2. Extraction: pick up Intel Core at midpoint and hold inside active Exfil Zone 3s to score
    {
        gameplay::game_modes::OfflineMatchSettings settings;
        settings.mapConfigPath = "maps/training_compound.json";
        settings.modeId = "extraction";
        settings.botCount = 1;

        gameplay::game_modes::LocalMatchSession session;
        REQUIRE(session.Init(settings, mapCfg, *mapModel, *mDb.Find("extraction"), wDb, &aDb));
        auto& actors = session.Actors();
        actors[1]->empDisruptedTimer = 10.0f;
        const auto& corePos = session.Flags()[0].worldPosition;
        actors[0]->controller.SetPosition(corePos);
        session.Step(1.0f / 60.0f);
        REQUIRE(session.Flags()[0].carrierActorId == actors[0]->actorId);

        const int32_t zoneIdx = session.HardpointZoneIndex();
        REQUIRE(zoneIdx >= 0);
        const glm::vec3 exfilPos = session.DominationZones()[static_cast<size_t>(zoneIdx)].position;
        for (int i = 0; i < 200; ++i) {
            actors[0]->controller.SetPosition(exfilPos);
            actors[1]->empDisruptedTimer = 10.0f;
            session.Step(1.0f / 60.0f);
        }
        REQUIRE(session.BuildSnapshot().teamScores[0] >= 1u);
        session.Shutdown();
    }

    // 3. One in the Chamber: 3 lives, 1-shot chambered pistol (0 reserve), +1 bullet on melee/gun kill
    {
        gameplay::game_modes::OfflineMatchSettings settings;
        settings.mapConfigPath = "maps/training_compound.json";
        settings.modeId = "one_in_chamber";
        settings.botCount = 1;

        gameplay::game_modes::LocalMatchSession session;
        REQUIRE(session.Init(settings, mapCfg, *mapModel, *mDb.Find("one_in_chamber"), wDb, &aDb));
        auto& actors = session.Actors();
        REQUIRE(actors[0]->livesRemaining == 3);
        REQUIRE(actors[0]->weapon.AmmoInMag() == 1u);
        REQUIRE(actors[0]->weapon.ReserveAmmo() == 0u);
        REQUIRE_FALSE(session.IsBuyAllowedForLocal());

        // Shoot & kill enemy bot in 1 shot -> killer regains 1 bullet, bot drops to 2 lives
        actors[0]->controller.SetPosition(glm::vec3(0.0f, 0.2f, 5.0f));
        actors[0]->controller.SetOrientation(-90.0f, 0.0f);
        actors[1]->controller.SetPosition(glm::vec3(0.0f, 0.2f, 2.0f));
        actors[1]->combat.spawnProtectionTimer = 0.0f;
        actors[1]->empDisruptedTimer = 10.0f;

        engine::input::PlayerInputCmd fireCmd{};
        fireCmd.firePressed = true;
        fireCmd.fireHeld = true;
        session.SubmitLocalInput(fireCmd);
        for (int i = 0; i < 15 && actors[1]->combat.alive; ++i) {
            session.Step(1.0f / 60.0f);
            fireCmd.firePressed = false;
            fireCmd.fireHeld = false;
            session.SubmitLocalInput(fireCmd);
        }
        REQUIRE_FALSE(actors[1]->combat.alive);
        REQUIRE(actors[1]->livesRemaining == 2);
        REQUIRE(actors[0]->weapon.AmmoInMag() == 1u);
        session.Shutdown();
    }

    // 4. NetProtocol v6 roundtrip for Phase 2 snapshot/actor fields
    {
        engine::networking::WorldSnapshotPacket pkt;
        pkt.serverTick = 123u;
        pkt.roundFreezeRemainingSec = 2.75f;
        pkt.extractionProgress = 0.65f;
        engine::networking::NetActorState st;
        st.actorId = 7u;
        st.isInfected = true;
        st.livesRemaining = 2;
        pkt.actorDeltas.emplace_back(engine::networking::ActorDeltaMask::All, st);
        const auto bytes = engine::networking::NetProtocol::EncodeWorldSnapshot(pkt);
        engine::networking::WorldSnapshotPacket decoded;
        std::vector<engine::networking::NetActorState> accum;
        REQUIRE(engine::networking::NetProtocol::DecodeWorldSnapshot(bytes.data(), bytes.size(), decoded, &accum));
        REQUIRE(decoded.roundFreezeRemainingSec == Approx(2.75f));
        REQUIRE(decoded.extractionProgress == Approx(0.65f));
        REQUIRE(accum.size() == 1u);
        REQUIRE(accum[0].isInfected);
        REQUIRE(accum[0].livesRemaining == 2);
    }
}

TEST_CASE("Phase 3: Selective fire, bipod bracing, weapon drops/swap, Crossbow & Akimbo, Claymore & MotionSensor, NetProtocol v7", "[phase9][phase3][weapons][gadgets]") {
    engine::core::Log::Init();
    engine::core::Vfs::Init();

    engine::scene::MapConfig mapCfg;
    REQUIRE(engine::scene::MapConfig::LoadFromVfs("maps/training_compound.json", mapCfg));
    auto mapModel = engine::assets::GltfLoader::LoadFromVfs(mapCfg.visualModel);
    REQUIRE(mapModel.has_value());
    gameplay::weapons::WeaponDatabase wDb;
    REQUIRE(wDb.LoadFromVfs("config/weapons.json"));
    gameplay::weapons::AttachmentDatabase aDb;
    REQUIRE(aDb.LoadFromVfs("config/attachments.json"));
    gameplay::game_modes::GameModeDatabase mDb;
    REQUIRE(mDb.LoadFromVfs("config/game_modes.json"));

    // 1. New weapons loaded cleanly (29 total)
    REQUIRE(wDb.All().size() >= 29u);
    const auto* xbow = wDb.Find("sniper_crossbow");
    const auto* akimbo = wDb.Find("pistol_akimbo");
    REQUIRE(xbow != nullptr);
    REQUIRE(xbow->silenced);
    REQUIRE(xbow->baseDamage >= 120.0f);
    REQUIRE(akimbo != nullptr);
    REQUIRE(akimbo->pelletsPerShot == 2u);
    REQUIRE(akimbo->magazineSize == 28u);

    gameplay::game_modes::OfflineMatchSettings settings;
    settings.mapConfigPath = "maps/training_compound.json";
    settings.modeId = "tdm";
    settings.startingWeaponId = "ar_m4";
    settings.operatorMaxHealth = 100.0f;
    settings.botCount = 1;

    gameplay::game_modes::LocalMatchSession session;
    REQUIRE(session.Init(settings, mapCfg, *mapModel, *mDb.Find("tdm"), wDb, &aDb));
    auto& actors = session.Actors();
    REQUIRE(actors.size() == 2u);
    actors[1]->empDisruptedTimer = 10.0f;

    // 2. Selective Fire cycling (Auto -> Burst -> Semi -> Auto)
    REQUIRE(actors[0]->weapon.ActiveFireMode() == gameplay::weapons::FireMode::Auto);
    engine::input::PlayerInputCmd toggleCmd{};
    toggleCmd.fireModeTogglePressed = true;
    session.SubmitLocalInput(toggleCmd);
    session.Step(1.0f / 60.0f);
    REQUIRE(actors[0]->weapon.ActiveFireMode() == gameplay::weapons::FireMode::Burst);
    session.SubmitLocalInput(toggleCmd);
    session.Step(1.0f / 60.0f);
    REQUIRE(actors[0]->weapon.ActiveFireMode() == gameplay::weapons::FireMode::Semi);
    session.SubmitLocalInput(toggleCmd);
    session.Step(1.0f / 60.0f);
    REQUIRE(actors[0]->weapon.ActiveFireMode() == gameplay::weapons::FireMode::Auto);

    // 3. Bipod bracing activates when crouched/prone & stationary with LMG or grip_bipod
    REQUIRE(session.TryBuyAttachment("grip_bipod"));
    engine::input::PlayerInputCmd crouchCmd{};
    crouchCmd.crouchHeld = true;
    session.SubmitLocalInput(crouchCmd);
    for (int i = 0; i < 12; ++i) session.Step(1.0f / 60.0f);
    REQUIRE(actors[0]->isBipodBraced);
    REQUIRE(session.BuildWorldView().local.isBipodBraced);

    // 4. Weapon drop & [F] swap preserves ammo
    actors[0]->credits = 8000;
    REQUIRE(session.TryBuyWeapon("sniper_crossbow"));
    engine::input::PlayerInputCmd dropCmd{};
    dropCmd.dropWeaponPressed = true;
    session.SubmitLocalInput(dropCmd);
    session.Step(1.0f / 60.0f);
    REQUIRE(actors[0]->activeSlot == 1u);

    bool foundDropped = false;
    glm::vec3 dropPos{0.0f};
    for (const auto& p : session.WorldPickups()) {
        if (p.available && p.kind == gameplay::game_modes::WorldPickupKind::DroppedWeapon && p.weaponId == "sniper_crossbow") {
            foundDropped = true;
            dropPos = p.position;
            break;
        }
    }
    REQUIRE(foundDropped);
    actors[0]->controller.SetPosition(dropPos);
    session.Step(1.0f / 60.0f);
    REQUIRE(session.BuildWorldView().local.interactPromptText.find("SWAP") != std::string::npos);

    engine::input::PlayerInputCmd swapCmd{};
    swapCmd.interactPressed = true;
    session.SubmitLocalInput(swapCmd);
    session.Step(1.0f / 60.0f);
    REQUIRE(actors[0]->weapon.Def().id == "sniper_crossbow");

    // 5. ClaymoreMine detonates when enemy walks in front cone
    actors[0]->credits = 5000;
    actors[0]->controller.SetPosition(glm::vec3(0.0f, 0.2f, 6.0f));
    actors[0]->controller.SetOrientation(-90.0f, 0.0f);
    REQUIRE(session.TryBuyGadget(gameplay::game_modes::GadgetKind::ClaymoreMine));
    engine::input::PlayerInputCmd depCmd{};
    depCmd.deployGadgetPressed = true;
    session.SubmitLocalInput(depCmd);
    session.Step(1.0f / 60.0f);
    REQUIRE(session.DeployableGadgets().size() == 1u);
    REQUIRE(session.DeployableGadgets()[0].kind == gameplay::game_modes::GadgetKind::ClaymoreMine);

    // Wait 0.9s arm time, then place enemy bot in Claymore front cone (z ~ 2.6..4.0)
    for (int i = 0; i < 60; ++i) session.Step(1.0f / 60.0f);
    actors[1]->combat.spawnProtectionTimer = 0.0f;
    const float botTotalBefore = actors[1]->combat.health + actors[1]->combat.armor;
    const glm::vec3 minePos = session.DeployableGadgets()[0].position;
    actors[1]->controller.SetPosition(minePos + glm::vec3(0.0f, 0.0f, -1.6f));
    session.Step(1.0f / 60.0f);
    REQUIRE((actors[1]->combat.health + actors[1]->combat.armor) < botTotalBefore);
    REQUIRE(session.DeployableGadgets().empty());

    // 6. MotionSensor detects non-cloaked moving enemy within 14m
    actors[1]->combat.alive = true;
    actors[1]->combat.downed = false;
    actors[1]->combat.health = 100.0f;
    actors[1]->respawnTimer = 0.0f;
    actors[1]->empDisruptedTimer = 10.0f;
    actors[1]->cloakTimer = 0.0f;
    actors[1]->sensorRevealTimer = 0.0f;
    actors[0]->controller.SetPosition(glm::vec3(0.0f, 0.2f, 6.0f));
    REQUIRE(session.TryBuyGadget(gameplay::game_modes::GadgetKind::MotionSensor));
    session.SubmitLocalInput(depCmd);
    session.Step(1.0f / 60.0f);
    REQUIRE(session.DeployableGadgets().size() == 1u);
    REQUIRE(session.DeployableGadgets()[0].kind == gameplay::game_modes::GadgetKind::MotionSensor);
    for (int i = 0; i < 110; ++i) {
        actors[1]->controller.SetPosition(session.DeployableGadgets()[0].position + glm::vec3(3.0f, 0.0f, 0.0f));
        session.Step(1.0f / 60.0f);
    }
    REQUIRE(actors[1]->sensorRevealTimer > 0.0f);
    session.Shutdown();

    // 7. NetProtocol v7 roundtrip for fireMode/dropWeapon inputs + DroppedWeapon & bipod/sensor snapshots
    {
        engine::networking::ClientInputPacket inPkt;
        inPkt.cmd.fireModeTogglePressed = true;
        inPkt.cmd.dropWeaponPressed = true;
        const auto inBytes = engine::networking::NetProtocol::EncodeClientInput(inPkt);
        engine::networking::ClientInputPacket decIn;
        REQUIRE(engine::networking::NetProtocol::DecodeClientInput(inBytes.data(), inBytes.size(), decIn));
        REQUIRE(decIn.cmd.fireModeTogglePressed);
        REQUIRE(decIn.cmd.dropWeaponPressed);

        engine::networking::WorldSnapshotPacket ws;
        engine::networking::NetActorState st;
        st.actorId = 4u;
        st.activeFireMode = 1u;
        st.isBipodBraced = true;
        st.sensorRevealed = true;
        ws.actorDeltas.emplace_back(engine::networking::ActorDeltaMask::All, st);
        engine::networking::NetWorldPickup dp;
        dp.id = 88u;
        dp.kind = 9u;
        dp.available = true;
        dp.oneShotDrop = true;
        dp.weaponId = "sniper_crossbow";
        dp.displayName = "Phantom Compound Crossbow";
        dp.ammoInMag = 1u;
        dp.reserveAmmo = 12u;
        ws.pickups.push_back(dp);

        const auto wsBytes = engine::networking::NetProtocol::EncodeWorldSnapshot(ws);
        engine::networking::WorldSnapshotPacket decWs;
        std::vector<engine::networking::NetActorState> accum;
        REQUIRE(engine::networking::NetProtocol::DecodeWorldSnapshot(wsBytes.data(), wsBytes.size(), decWs, &accum));
        REQUIRE(accum.size() == 1u);
        REQUIRE(accum[0].activeFireMode == 1u);
        REQUIRE(accum[0].isBipodBraced);
        REQUIRE(accum[0].sensorRevealed);
        REQUIRE(decWs.pickups.size() == 1u);
        REQUIRE(decWs.pickups[0].weaponId == "sniper_crossbow");
        REQUIRE(decWs.pickups[0].reserveAmmo == 12u);
    }
}

TEST_CASE("Phase 4: BunkerDoor & BreachPanel destruction, JumpPads, Ziplines, Power Switch blackout, Weather Squalls, NetProtocol v8", "[phase9][phase4][arena]") {
    engine::core::Log::Init();
    engine::core::Vfs::Init();

    engine::scene::MapConfig mapCfg;
    REQUIRE(engine::scene::MapConfig::LoadFromVfs("maps/training_compound.json", mapCfg));
    auto mapModel = engine::assets::GltfLoader::LoadFromVfs(mapCfg.visualModel);
    REQUIRE(mapModel.has_value());
    gameplay::weapons::WeaponDatabase wDb;
    REQUIRE(wDb.LoadFromVfs("config/weapons.json"));
    gameplay::weapons::AttachmentDatabase aDb;
    REQUIRE(aDb.LoadFromVfs("config/attachments.json"));
    gameplay::game_modes::GameModeDatabase mDb;
    REQUIRE(mDb.LoadFromVfs("config/game_modes.json"));

    gameplay::game_modes::OfflineMatchSettings settings;
    settings.mapConfigPath = "maps/training_compound.json";
    settings.modeId = "tdm";
    settings.startingWeaponId = "shotgun_breacher";
    settings.operatorMaxHealth = 100.0f;
    settings.botCount = 1;

    gameplay::game_modes::LocalMatchSession session;
    REQUIRE(session.Init(settings, mapCfg, *mapModel, *mDb.Find("tdm"), wDb, &aDb));
    auto& actors = session.Actors();
    REQUIRE(actors.size() == 2u);
    actors[1]->empDisruptedTimer = 10.0f;

    // 1. BunkerDoor resists light damage (<70) yet shatters under heavy breach damage (>=70);
    //    BreachPanel takes <70 damage and breaks.
    uint32_t doorId = 0;
    float doorInitHp = 0.0f;
    uint32_t panelId = 0;
    for (const auto& p : session.Destructibles()) {
        if (doorId == 0 && p.kind == gameplay::game_modes::DestructiblePropState::Kind::BunkerDoor) {
            doorId = p.id;
            doorInitHp = p.hp;
        }
        if (panelId == 0 && p.kind == gameplay::game_modes::DestructiblePropState::Kind::BreachPanel) {
            panelId = p.id;
        }
    }
    REQUIRE(doorId != 0u);
    REQUIRE(panelId != 0u);

    session.DamageDestructible(doorId, 35.0f, actors[0]->actorId, actors[0]->teamId, "Tester");
    auto findProp = [&](uint32_t id) -> const gameplay::game_modes::DestructiblePropState* {
        for (const auto& p : session.Destructibles()) {
            if (p.id == id) return &p;
        }
        return nullptr;
    };
    REQUIRE(findProp(doorId) != nullptr);
    REQUIRE(!findProp(doorId)->destroyed);
    REQUIRE(findProp(doorId)->hp == Approx(doorInitHp));

    session.DamageDestructible(doorId, 240.0f, actors[0]->actorId, actors[0]->teamId, "Tester");
    REQUIRE(findProp(doorId)->destroyed);
    REQUIRE(findProp(doorId)->bodyId.IsInvalid());

    session.DamageDestructible(panelId, 60.0f, actors[0]->actorId, actors[0]->teamId, "Tester");
    REQUIRE(!findProp(panelId)->destroyed);
    REQUIRE(findProp(panelId)->hp < findProp(panelId)->maxHp);
    session.DamageDestructible(panelId, 80.0f, actors[0]->actorId, actors[0]->teamId, "Tester");
    REQUIRE(findProp(panelId)->destroyed);
    REQUIRE(findProp(panelId)->bodyId.IsInvalid());

    // 2. JumpPad upward launch
    REQUIRE_FALSE(session.JumpPads().empty());
    actors[0]->controller.SetPosition(session.JumpPads()[0].position + glm::vec3(0.0f, 0.25f, 0.0f));
    actors[0]->jumpPadCooldown = 0.0f;
    session.Step(1.0f / 60.0f);
    REQUIRE(actors[0]->controller.Velocity().y > 5.0f);

    // 3. Zipline [F] attachment and traversal toward opposite endpoint
    REQUIRE_FALSE(session.Ziplines().empty());
    const auto& zip = session.Ziplines()[0];
    actors[0]->controller.SetPosition(zip.startPos);
    actors[0]->jumpPadCooldown = 0.0f;
    session.Step(1.0f / 60.0f);
    REQUIRE(session.BuildWorldView().local.interactPromptText.find("ZIPLINE") != std::string::npos);

    engine::input::PlayerInputCmd useCmd{};
    useCmd.interactPressed = true;
    session.SubmitLocalInput(useCmd);
    session.Step(1.0f / 60.0f);
    REQUIRE(actors[0]->onZipline);
    const float distStart = glm::length(actors[0]->controller.Position() - zip.endPos);
    for (int i = 0; i < 30; ++i) {
        session.SubmitLocalInput(engine::input::PlayerInputCmd{});
        session.Step(1.0f / 60.0f);
    }
    const float distAfter = glm::length(actors[0]->controller.Position() - zip.endPos);
    REQUIRE(distAfter < distStart);
    actors[0]->onZipline = false;

    // 4. Power Switch [F] triggers Blackout & dims BotBrain perception via envVisibilityMult
    REQUIRE(session.HasPowerSwitch());
    actors[0]->controller.SetPosition(session.PowerSwitchPos());
    session.Step(1.0f / 60.0f);
    REQUIRE(session.BuildWorldView().local.interactPromptText.find("POWER") != std::string::npos);
    session.SubmitLocalInput(useCmd);
    session.Step(1.0f / 60.0f);
    REQUIRE(session.BlackoutRemainingSec() > 10.0f);
    {
        const auto wv = session.BuildWorldView();
        REQUIRE(wv.blackoutRemainingSec > 10.0f);
        REQUIRE_FALSE(wv.powerSwitchReady);
    }
    {
        gameplay::ai::BotBrain brain(gameplay::ai::BotDifficulty::Normal, 7u);
        gameplay::ai::BotSelfState self{};
        self.actorId = 2u;
        self.teamId = 1u;
        self.position = glm::vec3(0.0f);
        self.eyePosition = glm::vec3(0.0f, 1.5f, 0.0f);
        self.currentYawDeg = 0.0f;
        self.envVisibilityMult = 1.0f;
        std::vector<gameplay::ai::PerceivedTarget> cands{
            gameplay::ai::PerceivedTarget{1u, 0u, glm::vec3(20.0f, 0.0f, 0.0f), glm::vec3(20.0f, 1.5f, 0.0f), false, false}
        };
        (void)brain.Think(self, cands, {}, nullptr, nullptr, 1.0f / 60.0f);
        REQUIRE(brain.HasVisibleEnemy());

        brain.Reset();
        self.envVisibilityMult = 0.45f;
        (void)brain.Think(self, cands, {}, nullptr, nullptr, 1.0f / 60.0f);
        REQUIRE_FALSE(brain.HasVisibleEnemy());
    }

    // 5. Weather Squalls trigger on desert_outpost (sandstorm kind=1) & arctic_outpost (blizzard kind=2)
    auto shortTdm = *mDb.Find("tdm");
    shortTdm.durationSeconds = 25.0f;
    {
        engine::scene::MapConfig dCfg;
        REQUIRE(engine::scene::MapConfig::LoadFromVfs("maps/desert_outpost.json", dCfg));
        auto dModel = engine::assets::GltfLoader::LoadFromVfs(dCfg.visualModel);
        REQUIRE(dModel.has_value());
        gameplay::game_modes::OfflineMatchSettings dSet = settings;
        dSet.mapConfigPath = "maps/desert_outpost.json";
        dSet.botCount = 0;
        gameplay::game_modes::LocalMatchSession dSess;
        REQUIRE(dSess.Init(dSet, dCfg, *dModel, shortTdm, wDb, &aDb));
        for (int i = 0; i < 210 && dSess.WeatherSquallRemainingSec() <= 0.0f; ++i) {
            dSess.Step(0.05f);
        }
        REQUIRE(dSess.WeatherSquallRemainingSec() > 15.0f);
        REQUIRE(dSess.WeatherSquallKind() == 1u);
    }
    {
        engine::scene::MapConfig aCfg;
        REQUIRE(engine::scene::MapConfig::LoadFromVfs("maps/arctic_outpost.json", aCfg));
        auto aModel = engine::assets::GltfLoader::LoadFromVfs(aCfg.visualModel);
        REQUIRE(aModel.has_value());
        gameplay::game_modes::OfflineMatchSettings aSet = settings;
        aSet.mapConfigPath = "maps/arctic_outpost.json";
        aSet.botCount = 0;
        gameplay::game_modes::LocalMatchSession aSess;
        REQUIRE(aSess.Init(aSet, aCfg, *aModel, shortTdm, wDb, &aDb));
        for (int i = 0; i < 210 && aSess.WeatherSquallRemainingSec() <= 0.0f; ++i) {
            aSess.Step(0.05f);
        }
        REQUIRE(aSess.WeatherSquallRemainingSec() > 15.0f);
        REQUIRE(aSess.WeatherSquallKind() == 2u);
    }

    // 6. NetProtocol v8 WorldSnapshot roundtrip for blackout & weather squalls
    {
        engine::networking::WorldSnapshotPacket ws;
        ws.blackoutRemainingSec = 14.5f;
        ws.weatherSquallRemainingSec = 19.25f;
        ws.weatherSquallKind = 2u;
        ws.powerSwitchReady = false;
        const auto bytes = engine::networking::NetProtocol::EncodeWorldSnapshot(ws);
        engine::networking::WorldSnapshotPacket dec;
        REQUIRE(engine::networking::NetProtocol::DecodeWorldSnapshot(bytes.data(), bytes.size(), dec, nullptr));
        REQUIRE(dec.blackoutRemainingSec == Approx(14.5f));
        REQUIRE(dec.weatherSquallRemainingSec == Approx(19.25f));
        REQUIRE(dec.weatherSquallKind == 2u);
        REQUIRE_FALSE(dec.powerSwitchReady);
    }
}

TEST_CASE("Phase 5: Bot archetypes, cover armor plates, tactical throwables, ability usage, medic rescue, and ladder/jump-pad nav", "[phase9][phase5][ai]") {
    engine::core::Log::Init();
    engine::core::Vfs::Init();

    engine::scene::MapConfig mapCfg;
    REQUIRE(engine::scene::MapConfig::LoadFromVfs("maps/training_compound.json", mapCfg));
    auto mapModel = engine::assets::GltfLoader::LoadFromVfs(mapCfg.visualModel);
    REQUIRE(mapModel.has_value());
    gameplay::weapons::WeaponDatabase wDb;
    REQUIRE(wDb.LoadFromVfs("config/weapons.json"));
    gameplay::game_modes::GameModeDatabase mDb;
    REQUIRE(mDb.LoadFromVfs("config/game_modes.json"));

    // 1. Multi-archetype bot spawning in LocalMatchSession
    gameplay::game_modes::OfflineMatchSettings settings;
    settings.mapConfigPath = "maps/training_compound.json";
    settings.modeId = "tdm";
    settings.startingWeaponId = "ar_m4";
    settings.operatorMaxHealth = 100.0f;
    settings.botCount = 5;

    gameplay::game_modes::LocalMatchSession session;
    REQUIRE(session.Init(settings, mapCfg, *mapModel, *mDb.Find("tdm"), wDb));
    const auto& actors = session.Actors();
    REQUIRE(actors.size() == 6u);
    std::unordered_set<uint8_t> seenArch;
    std::unordered_set<uint8_t> seenAbil;
    for (size_t i = 1; i < actors.size(); ++i) {
        REQUIRE(actors[i]->isBot);
        REQUIRE(actors[i]->botBrain != nullptr);
        seenArch.insert(static_cast<uint8_t>(actors[i]->botBrain->Archetype()));
        seenAbil.insert(actors[i]->operatorAbility);
    }
    REQUIRE(seenArch.size() == 5u);
    REQUIRE(seenAbil.count(1u) == 1u);
    REQUIRE(seenAbil.count(3u) == 1u);
    REQUIRE(seenAbil.count(4u) == 1u);
    REQUIRE(seenAbil.count(6u) == 1u);
    REQUIRE(seenAbil.count(8u) == 1u);

    // 2. Bot uses armor plate in cover inside LocalMatchSession (armor increases)
    auto* testBot = actors[1].get();
    for (const auto& a : actors) {
        if (a->teamId != testBot->teamId) {
            a->controller.SetPosition(glm::vec3(90.0f, 0.0f, 90.0f));
        }
    }
    testBot->controller.SetPosition(glm::vec3(0.0f, 0.2f, 0.0f));
    testBot->combat.armor = 0.0f;
    testBot->spareArmorPlates = 1;
    for (int i = 0; i < 6 && testBot->spareArmorPlates > 0u; ++i) {
        session.Step(1.0f / 60.0f);
    }
    REQUIRE(testBot->spareArmorPlates == 0u);
    REQUIRE(testBot->combat.armor > 10.0f);
    {
        gameplay::ai::BotBrain brain(gameplay::ai::BotDifficulty::Hard, 11u);
        gameplay::ai::BotSelfState self{};
        self.actorId = 2u;
        self.teamId = 1u;
        self.position = glm::vec3(0.0f);
        self.eyePosition = glm::vec3(0.0f, 1.5f, 0.0f);
        self.armorRatio = 0.1f;
        self.spareArmorPlates = 1u;
        const auto plateCmd = brain.Think(self, {}, {}, nullptr, nullptr, 1.0f / 60.0f);
        REQUIRE(plateCmd.useEquipmentPressed);
        REQUIRE(plateCmd.crouchHeld);
    }

    // 3. Flush occluded/heard target with offensive Frag throwable
    {
        gameplay::ai::BotBrain brain(gameplay::ai::BotDifficulty::Hard, 12u);
        gameplay::ai::BotSelfState self{};
        self.actorId = 2u;
        self.teamId = 1u;
        self.position = glm::vec3(0.0f);
        self.eyePosition = glm::vec3(0.0f, 1.5f, 0.0f);
        self.currentYawDeg = 0.0f; // facing +X
        self.throwableCounts = {1u, 1u, 1u, 1u, 0u, 0u};
        // Heard behind bot (-X at 12m), so not visible -> triggers memory flush throw
        std::vector<gameplay::ai::PerceivedTarget> cands{
            gameplay::ai::PerceivedTarget{1u, 0u, glm::vec3(-12.0f, 0.0f, 0.0f), glm::vec3(-12.0f, 1.5f, 0.0f), true, false}
        };
        const auto flushCmd = brain.Think(self, cands, {}, nullptr, nullptr, 1.0f / 60.0f);
        REQUIRE_FALSE(brain.HasVisibleEnemy());
        REQUIRE(flushCmd.throwGrenadePressed);
        REQUIRE(flushCmd.weaponSlot == 4u);
    }

    // 4. Visible combat triggers archetype ability
    {
        gameplay::ai::BotBrain brain(gameplay::ai::BotDifficulty::Hard, 13u);
        brain.SetArchetype(gameplay::ai::BotArchetype::Breacher);
        gameplay::ai::BotSelfState self{};
        self.actorId = 2u;
        self.teamId = 1u;
        self.position = glm::vec3(0.0f);
        self.eyePosition = glm::vec3(0.0f, 1.5f, 0.0f);
        self.currentYawDeg = 0.0f;
        self.abilityReady = true;
        std::vector<gameplay::ai::PerceivedTarget> cands{
            gameplay::ai::PerceivedTarget{1u, 0u, glm::vec3(9.0f, 0.0f, 0.0f), glm::vec3(9.0f, 1.5f, 0.0f), false, false}
        };
        const auto combatCmd = brain.Think(self, cands, {}, nullptr, nullptr, 1.0f / 60.0f);
        REQUIRE(brain.HasVisibleEnemy());
        REQUIRE(combatCmd.abilityPressed);
    }

    // 5. Medic archetype pops Smoke on approach to downed ally and interacts + FieldMedic at close range
    {
        gameplay::ai::BotBrain brain(gameplay::ai::BotDifficulty::Hard, 14u);
        brain.SetArchetype(gameplay::ai::BotArchetype::Medic);
        gameplay::ai::BotSelfState self{};
        self.actorId = 2u;
        self.teamId = 0u;
        self.position = glm::vec3(0.0f);
        self.eyePosition = glm::vec3(0.0f, 1.5f, 0.0f);
        self.hasDownedAllyNearby = true;
        self.downedAllyPos = glm::vec3(6.0f, 0.0f, 0.0f);
        self.throwableCounts = {0u, 1u, 0u, 0u, 0u, 0u};
        const auto approachCmd = brain.Think(self, {}, {}, nullptr, nullptr, 1.0f / 60.0f);
        REQUIRE(approachCmd.throwGrenadePressed);
        REQUIRE(approachCmd.weaponSlot == 5u);

        self.downedAllyPos = glm::vec3(1.5f, 0.0f, 0.0f);
        self.abilityReady = true;
        const auto reviveCmd = brain.Think(self, {}, {}, nullptr, nullptr, 1.0f / 60.0f);
        REQUIRE(reviveCmd.interactHeld);
        REQUIRE(reviveCmd.abilityPressed);
    }

    // 6. Vertical navigation: JumpPad redirect + ladder climbing for bots
    {
        gameplay::ai::BotBrain brain(gameplay::ai::BotDifficulty::Normal, 15u);
        brain.SetSquadOrder(gameplay::ai::BotSquadOrder::RushObjective, glm::vec3(0.0f, 4.0f, 20.0f));
        gameplay::ai::BotSelfState self{};
        self.actorId = 2u;
        self.teamId = 1u;
        self.position = glm::vec3(0.0f);
        self.eyePosition = glm::vec3(0.0f, 1.5f, 0.0f);
        self.currentYawDeg = 90.0f; // facing +Z objective
        self.hasJumpPad = true;
        self.nearestJumpPadPos = glm::vec3(5.0f, 0.0f, 0.0f); // JumpPad along +X
        const auto navCmd = brain.Think(self, {}, {}, nullptr, nullptr, 1.0f / 60.0f);
        REQUIRE(navCmd.sprintHeld);
        REQUIRE(navCmd.lookYawDelta < -0.5f); // turns from +Z (90 deg) toward +X (0 deg) JumpPad
    }

    REQUIRE_FALSE(session.Ladders().empty());
    const auto& lad = session.Ladders()[0];
    testBot->controller.SetPosition(lad.bottomPos + lad.facingNormal * 0.4f);
    const float yBeforeLadder = testBot->controller.Position().y;
    for (int i = 0; i < 18; ++i) {
        testBot->botBrain->SetSquadOrder(gameplay::ai::BotSquadOrder::RushObjective,
            lad.topPos - lad.facingNormal * 2.5f);
        session.Step(1.0f / 60.0f);
    }
    REQUIRE(testBot->controller.Position().y > yBeforeLadder + 0.1f);
}

TEST_CASE("Phase 6: Play of the Game, Dynamic Field Bounties, Firing Range Drills, Ranked Divisions & Rotating Contracts, NetProtocol v9", "[phase9][phase6][meta]") {
    engine::core::Log::Init();
    engine::core::Vfs::Init();

    engine::scene::MapConfig mapCfg;
    REQUIRE(engine::scene::MapConfig::LoadFromVfs("maps/training_compound.json", mapCfg));
    auto mapModel = engine::assets::GltfLoader::LoadFromVfs(mapCfg.visualModel);
    REQUIRE(mapModel.has_value());
    gameplay::weapons::WeaponDatabase wDb;
    REQUIRE(wDb.LoadFromVfs("config/weapons.json"));
    gameplay::game_modes::GameModeDatabase mDb;
    REQUIRE(mDb.LoadFromVfs("config/game_modes.json"));

    // 1. Play of the Game rolling 5.5s multi-kill window & Dynamic Field Bounty spawn/claim
    {
        gameplay::game_modes::OfflineMatchSettings settings;
        settings.mapConfigPath = "maps/training_compound.json";
        settings.modeId = "ffa";
        settings.startingWeaponId = "ar_m4";
        settings.operatorMaxHealth = 100.0f;
        settings.botCount = 2;

        gameplay::game_modes::LocalMatchSession session;
        REQUIRE(session.Init(settings, mapCfg, *mapModel, *mDb.Find("ffa"), wDb));
        auto& actors = session.Actors();
        REQUIRE(actors.size() == 3u);
        for (int w = 0; w < 35; ++w) {
            for (const auto& a : actors) a->empDisruptedTimer = 5.0f;
            session.Step(1.0f / 60.0f);
        }

        auto elimBot = [&](size_t idx) {
            const size_t other = (idx == 1u) ? 2u : 1u;
            actors[other]->controller.SetPosition(glm::vec3(45.0f, 0.2f, 45.0f));
            actors[0]->combat.spawnProtectionTimer = 0.0f;
            actors[idx]->controller.SetPosition(
                actors[0]->controller.Position() + actors[0]->controller.PlanarForward() * 1.25f);
            actors[idx]->combat.spawnProtectionTimer = 0.0f;
            actors[idx]->combat.armor = 0.0f;
            actors[idx]->combat.health = 10.0f;
            actors[idx]->empDisruptedTimer = 10.0f;

            engine::input::PlayerInputCmd meleeCmd{};
            meleeCmd.meleePressed = true;
            session.SubmitLocalInput(meleeCmd);
            session.Step(1.0f / 60.0f);
            session.SubmitLocalInput(engine::input::PlayerInputCmd{});
            REQUIRE_FALSE(actors[idx]->combat.alive);
        };

        elimBot(1u);
        elimBot(2u);
        REQUIRE(session.PlayOfTheGame().valid);
        REQUIRE(session.PlayOfTheGame().actorId == actors[0]->actorId);
        REQUIRE(session.PlayOfTheGame().multiKills >= 2u);
        REQUIRE(session.ComputeMvpSummary().potg.valid);

        // Step past 18s initial bounty cooldown to spawn a Dynamic Field Bounty on leading alive actor
        for (int s = 0; s < 380 && !session.ActiveFieldBounty().active; ++s) {
            for (const auto& a : actors) a->empDisruptedTimer = 5.0f;
            session.Step(0.05f);
        }
        REQUIRE(session.ActiveFieldBounty().active);
        const uint32_t bountyTargetId = session.ActiveFieldBounty().targetActorId;
        const uint32_t bountyReward = session.ActiveFieldBounty().rewardCredits;
        REQUIRE(bountyReward == 450u);
        REQUIRE(session.BuildWorldView().bounty.active);

        // If enemy bot is the bounty target, eliminate them for +$450 reward; else let bounty expire cleanly for survival bonus
        size_t targetIdx = 0;
        for (size_t i = 0; i < actors.size(); ++i) {
            if (actors[i]->actorId == bountyTargetId) {
                targetIdx = i;
                break;
            }
        }
        if (targetIdx > 0u) {
            const int32_t creditsBefore = actors[0]->credits;
            elimBot(targetIdx);
            REQUIRE_FALSE(session.ActiveFieldBounty().active);
            REQUIRE(actors[0]->credits >= creditsBefore + static_cast<int32_t>(bountyReward));
        } else {
            // Local player is leading bounty target: step remaining 35s evasion to earn +250 survival bonus
            const int32_t creditsBefore = actors[0]->credits;
            for (int s = 0; s < 710 && session.ActiveFieldBounty().active; ++s) {
                actors[0]->combat.health = 100.0f;
                for (const auto& a : actors) a->empDisruptedTimer = 5.0f;
                session.Step(0.05f);
            }
            REQUIRE_FALSE(session.ActiveFieldBounty().active);
            REQUIRE(actors[0]->credits >= creditsBefore + 250);
        }
        session.Shutdown();
    }

    // 2. Firing Range timed drills (Flick 30s, Strafe Tracking 30s) & scoring
    {
        gameplay::game_modes::OfflineMatchSettings frCfg;
        frCfg.mapConfigPath = "maps/training_compound.json";
        frCfg.modeId = "firing_range";
        frCfg.startingWeaponId = "sniper_awm";
        frCfg.botCount = 0;
        gameplay::game_modes::LocalMatchSession frSession;
        REQUIRE(frSession.Init(frCfg, mapCfg, *mapModel, *mDb.Find("firing_range"), wDb));

        frSession.StartFiringRangeDrill(static_cast<uint8_t>(gameplay::game_modes::FiringRangeDrillMode::StrafeTracking30s));
        REQUIRE(frSession.FiringRangeTelemetry().drillRunning);
        REQUIRE(frSession.RangeTargets().size() >= 3u);
        REQUIRE(frSession.RangeTargets()[0].moving);

        frSession.StartFiringRangeDrill(static_cast<uint8_t>(gameplay::game_modes::FiringRangeDrillMode::Flick30s));
        REQUIRE(frSession.FiringRangeTelemetry().drillRunning);
        REQUIRE(frSession.FiringRangeTelemetry().drillRemainingSec == Approx(30.0f));

        // Shoot center dummy head to score drill points
        const auto& centerT = frSession.RangeTargets()[2];
        const glm::vec3 eyePos = frSession.Actors()[0]->controller.Position() +
            glm::vec3(0.0f, frSession.Actors()[0]->controller.CurrentEyeHeight(), 0.0f);
        const glm::vec3 toHead = (centerT.position + glm::vec3(0.0f, 1.61f, 0.0f)) - eyePos;
        const float horiz = std::max(0.01f, std::sqrt(toHead.x * toHead.x + toHead.z * toHead.z));
        frSession.Actors()[0]->controller.SetOrientation(
            glm::degrees(std::atan2(toHead.z, toHead.x)),
            glm::degrees(std::atan2(toHead.y, horiz)));
        engine::input::PlayerInputCmd shot{};
        shot.firePressed = true;
        shot.fireHeld = true;
        frSession.SubmitLocalInput(shot);
        frSession.Step(1.0f / 60.0f);
        frSession.SubmitLocalInput(engine::input::PlayerInputCmd{});
        for (int s = 0; s < 610 && frSession.FiringRangeTelemetry().drillRunning; ++s) {
            frSession.Step(0.05f);
        }
        REQUIRE(frSession.FiringRangeTelemetry().drillCompleted);
        REQUIRE(frSession.FiringRangeTelemetry().drillScore > 0u);
        frSession.Shutdown();
    }

    // 3. Ranked Divisions & Rotating Daily/Weekly Contracts + LocalProfile persistence
    {
        REQUIRE(std::string(gameplay::progression::ComputeRankedDivision(700).tierName) == "Bronze");
        REQUIRE(std::string(gameplay::progression::ComputeRankedDivision(1000).tierName) == "Silver");
        REQUIRE(std::string(gameplay::progression::ComputeRankedDivision(1200).tierName) == "Gold");
        REQUIRE(std::string(gameplay::progression::ComputeRankedDivision(1500).tierName) == "Platinum");
        REQUIRE(std::string(gameplay::progression::ComputeRankedDivision(1800).tierName) == "Diamond");
        REQUIRE(std::string(gameplay::progression::ComputeRankedDivision(2100).tierName) == "Master");
        REQUIRE(std::string(gameplay::progression::ComputeRankedDivision(2500).tierName) == "Apex");

        gameplay::progression::LocalProfileData prof{};
        gameplay::progression::RotateContractsIfNeeded(prof, 100ull, 14ull);
        size_t dailyCount = 0;
        size_t weeklyCount = 0;
        std::string firstDailyId;
        for (const auto& c : prof.activeContracts) {
            const auto* def = gameplay::progression::FindContract(c.id);
            REQUIRE(def != nullptr);
            if (def->cadence == gameplay::progression::ContractCadence::Daily) {
                ++dailyCount;
                if (firstDailyId.empty()) firstDailyId = c.id;
            } else if (def->cadence == gameplay::progression::ContractCadence::Weekly) {
                ++weeklyCount;
            }
        }
        REQUIRE(dailyCount == 3u);
        REQUIRE(weeklyCount == 2u);

        gameplay::progression::RotateContractsIfNeeded(prof, 101ull, 14ull);
        REQUIRE(prof.dailyContractCycle == 101ull);
        REQUIRE(prof.weeklyContractCycle == 14ull);

        gameplay::progression::MatchTelemetrySummary winSum;
        winSum.kills = 12;
        winSum.deaths = 4;
        winSum.won = true;
        (void)gameplay::progression::ApplyPostMatchRewards(prof, winSum);
        REQUIRE(prof.localMmr > 1000u);
        REQUIRE(prof.peakLocalMmr == prof.localMmr);
    }

    // 4. NetProtocol v9 roundtrip for Field Bounty metadata
    {
        engine::networking::WorldSnapshotPacket ws;
        ws.bountyActive = true;
        ws.bountyTargetActorId = 3u;
        ws.bountyRemainingSec = 27.5f;
        ws.bountyRewardCredits = 450u;
        const auto bytes = engine::networking::NetProtocol::EncodeWorldSnapshot(ws);
        engine::networking::WorldSnapshotPacket dec;
        REQUIRE(engine::networking::NetProtocol::DecodeWorldSnapshot(bytes.data(), bytes.size(), dec, nullptr));
        REQUIRE(dec.bountyActive);
        REQUIRE(dec.bountyTargetActorId == 3u);
        REQUIRE(dec.bountyRemainingSec == Approx(27.5f));
        REQUIRE(dec.bountyRewardCredits == 450u);
    }
}
