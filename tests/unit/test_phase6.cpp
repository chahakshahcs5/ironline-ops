#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include "engine/assets/GltfLoader.hpp"
#include "engine/assets/ImageLoader.hpp"
#include "engine/core/Log.hpp"
#include "engine/core/Vfs.hpp"
#include "engine/scene/ArenaCatalog.hpp"
#include "engine/scene/MapConfig.hpp"
#include "gameplay/game_modes/GameModeConfig.hpp"
#include "gameplay/game_modes/LocalMatchSession.hpp"
#include "gameplay/player/OperatorCatalog.hpp"
#include "gameplay/weapons/WeaponAttachments.hpp"
#include "gameplay/weapons/WeaponConfig.hpp"

using Catch::Approx;

TEST_CASE("Phase 6 organized CC0 assets, HDRIs, Arctic arena, Striker, and Launcher weapons load cleanly", "[phase6][assets][weapons]") {
    engine::core::Log::Init();
    engine::core::Vfs::Init();

    // 1. All 6 biome HDRIs load cleanly
    for (const char* hdrPath : {
        "textures/env/courtyard_1k.hdr",
        "textures/env/snow_field_1k.hdr",
        "textures/env/docklands_02_1k.hdr",
        "textures/env/industrial_sunset_02_1k.hdr",
        "textures/env/rooftop_night_1k.hdr",
        "textures/env/derelict_highway_noon_1k.hdr",
    }) {
        engine::assets::DecodedHdr hdr;
        REQUIRE(engine::assets::LoadHdrFromVfs(hdrPath, hdr));
        REQUIRE(hdr.width > 0u);
        REQUIRE(hdr.height > 0u);
    }

    // 2. Arctic Research Station arena & visual GLB
    engine::scene::ArenaCatalog arenas;
    REQUIRE(arenas.LoadFromVfs("config/arenas.json"));
    REQUIRE(arenas.FindById("arctic_outpost") != nullptr);

    engine::scene::MapConfig arcticCfg;
    REQUIRE(engine::scene::MapConfig::LoadFromVfs("maps/arctic_outpost.json", arcticCfg));
    REQUIRE(arcticCfg.lighting.envHdri == "textures/env/snow_field_1k.hdr");
    REQUIRE(arcticCfg.objectives.size() == 4u);
    auto arcticMesh = engine::assets::GltfLoader::LoadFromVfs(arcticCfg.visualModel);
    REQUIRE(arcticMesh.has_value());

    // 3. Organized Phase 6 weapons, attachments, props & rigged Striker operator
    for (const char* glbPath : {
        "models/weapons/firearms/br_scar_west.glb",
        "models/weapons/firearms/shotgun_auto.glb",
        "models/weapons/firearms/sniper_amr50.glb",
        "models/weapons/firearms/launcher_at4.glb",
        "models/weapons/melee/katana.glb",
        "models/weapons/melee/hatchet.glb",
        "models/weapons/attachments/laser_module.glb",
        "models/weapons/attachments/bipod_mount.glb",
        "models/props/industrial/propane_tank.glb",
        "models/props/industrial/generator.glb",
        "models/props/industrial/fire_extinguisher.glb",
        "models/props/industrial/security_camera.glb",
        "models/props/industrial/flood_lights.glb",
        "models/props/industrial/aircon_unit.glb",
        "models/props/tactical/field_radio.glb",
        "models/props/tactical/military_crate_wood.glb",
        "models/props/environment/fir_tree.glb",
    }) {
        auto m = engine::assets::GltfLoader::LoadFromVfs(glbPath);
        REQUIRE(m.has_value());
    }

    auto strikerMesh = engine::assets::GltfLoader::LoadFromVfs("models/characters/Striker.glb");
    REQUIRE(strikerMesh.has_value());
    REQUIRE(strikerMesh->HasSkins());
    REQUIRE(strikerMesh->animations.size() >= 10u);

    gameplay::player::OperatorDatabase opDb;
    REQUIRE(opDb.LoadFromVfs("config/operators.json"));
    const auto* strikerOp = opDb.Find("striker");
    REQUIRE(strikerOp != nullptr);
    REQUIRE(strikerOp->skinIndex == 6u);
    REQUIRE(strikerOp->modelPath == "models/characters/Striker.glb");

    gameplay::weapons::WeaponDatabase wDb;
    REQUIRE(wDb.LoadFromVfs("config/weapons.json"));
    const auto* at4 = wDb.Find("launcher_at4");
    REQUIRE(at4 != nullptr);
    REQUIRE(at4->category == gameplay::weapons::WeaponCategory::Launcher);
    REQUIRE(at4->ballistics == gameplay::weapons::BallisticsType::Projectile);
    const auto* rpg = wDb.Find("launcher_rpg");
    REQUIRE(rpg != nullptr);
    REQUIRE(rpg->category == gameplay::weapons::WeaponCategory::Launcher);
    REQUIRE(wDb.Find("ar_famas") != nullptr);
    REQUIRE(wDb.Find("shotgun_auto") != nullptr);
    REQUIRE(wDb.Find("sniper_50bmg") != nullptr);
    REQUIRE(wDb.Find("melee_katana") != nullptr);
    REQUIRE(wDb.Find("melee_hatchet") != nullptr);

    gameplay::weapons::AttachmentDatabase attDb;
    REQUIRE(attDb.LoadFromVfs("config/attachments.json"));
    REQUIRE(attDb.Find("grip_bipod") != nullptr);
    REQUIRE(attDb.Find("laser_tactical")->modelPath == "models/weapons/attachments/laser_module.glb");

    // 4. Phase 6 & upgraded ballistic/impact studio audio files exist and load cleanly
    for (const char* wavPath : {
        "audio/shot_launcher.wav",
        "audio/reload_launcher.wav",
        "audio/dry_fire.wav",
        "audio/shot_rifle.wav",
        "audio/shot_rifle_0.wav", "audio/shot_rifle_1.wav", "audio/shot_rifle_2.wav",
        "audio/shot_ak_0.wav", "audio/shot_ak_1.wav",
        "audio/shot_smg_0.wav", "audio/shot_lmg_0.wav",
        "audio/shot_pistol_0.wav", "audio/shot_deagle_0.wav", "audio/shot_revolver_0.wav",
        "audio/shot_shotgun_0.wav", "audio/shot_autoshotgun_0.wav",
        "audio/shot_sniper_0.wav", "audio/shot_50bmg_0.wav",
        "audio/shot_silenced_pistol_0.wav", "audio/shot_silenced_smg_0.wav",
        "audio/shot_silenced_rifle_0.wav", "audio/shot_silenced_sniper_0.wav",
        "audio/shot_dist_rifle_0.wav", "audio/shot_dist_heavy_0.wav", "audio/shot_dist_pistol_0.wav",
        "audio/impact_concrete_0.wav", "audio/impact_metal_0.wav",
        "audio/impact_wood_0.wav", "audio/impact_sand_0.wav", "audio/impact_flesh_0.wav",
        "audio/armor_hit_0.wav", "audio/armor_break_0.wav",
        "audio/hitmarker_0.wav", "audio/headshot_0.wav",
        "audio/ricochet_0.wav", "audio/bullet_whiz_0.wav", "audio/bullet_whiz_sub_0.wav",
        "audio/shell_clink_0.wav",
        "audio/explosion.wav",
    }) {
        std::vector<uint8_t> bytes;
        REQUIRE(engine::core::Vfs::ReadBinary(wavPath, bytes));
        REQUIRE(bytes.size() > 4096u);
    }
}

TEST_CASE("Hardpoint mode scores uncontested holds, pauses on contest, rotates zones, and records Killcam/MVP", "[phase6][hardpoint][killcam]") {
    engine::core::Log::Init();
    engine::core::Vfs::Init();

    engine::scene::MapConfig mapCfg;
    REQUIRE(engine::scene::MapConfig::LoadFromVfs("maps/arctic_outpost.json", mapCfg));
    auto mapModel = engine::assets::GltfLoader::LoadFromVfs(mapCfg.visualModel);
    REQUIRE(mapModel.has_value());

    gameplay::weapons::WeaponDatabase wDb;
    REQUIRE(wDb.LoadFromVfs("config/weapons.json"));
    gameplay::weapons::AttachmentDatabase aDb;
    REQUIRE(aDb.LoadFromVfs("config/attachments.json"));
    gameplay::game_modes::GameModeDatabase mDb;
    REQUIRE(mDb.LoadFromVfs("config/game_modes.json"));
    const auto* hpMode = mDb.Find("hardpoint");
    REQUIRE(hpMode != nullptr);

    gameplay::game_modes::OfflineMatchSettings settings;
    settings.mapConfigPath = "maps/arctic_outpost.json";
    settings.modeId = "hardpoint";
    settings.startingWeaponId = "launcher_at4";
    settings.botCount = 1;
    settings.botDifficulty = gameplay::ai::BotDifficulty::Hard;

    gameplay::game_modes::LocalMatchSession session;
    REQUIRE(session.Init(settings, mapCfg, *mapModel, *hpMode, wDb, &aDb));
    REQUIRE(session.HardpointZoneIndex() == 0);
    REQUIRE(session.HardpointRotateRemainingSec() == Approx(45.0f));

    const glm::vec3 z0 = session.DominationZones()[0].position;
    auto& actors = session.Actors();
    REQUIRE(actors.size() == 2u);
    actors[0]->controller.SetPosition(z0 + glm::vec3(0.0f, 0.25f, 0.0f));
    actors[1]->controller.SetPosition(z0 + glm::vec3(22.0f, 0.25f, 0.0f));

    engine::input::PlayerInputCmd idle{};
    session.SubmitLocalInput(idle);
    for (int i = 0; i < 75; ++i) {
        session.Step(1.0f / 60.0f);
        actors[0]->controller.SetPosition(z0 + glm::vec3(0.0f, 0.25f, 0.0f));
        actors[1]->controller.SetPosition(z0 + glm::vec3(22.0f, 0.25f, 0.0f));
    }
    auto snapHeld = session.BuildSnapshot();
    REQUIRE(snapHeld.teamScores[0] >= 1u);
    REQUIRE(!snapHeld.hardpointContested);

    // Contest the Hardpoint by putting both opposing teams inside z0 (keep both alive under close combat)
    const uint32_t scoreBeforeContest = snapHeld.teamScores[0];
    actors[0]->combat.health = 50000.0f;
    actors[1]->combat.health = 50000.0f;
    for (int i = 0; i < 70; ++i) {
        actors[0]->combat.downed = false;
        actors[0]->combat.alive = true;
        actors[0]->combat.spawnProtectionTimer = 2.0f;
        actors[1]->combat.downed = false;
        actors[1]->combat.alive = true;
        actors[1]->combat.spawnProtectionTimer = 2.0f;
        actors[0]->controller.SetPosition(z0 + glm::vec3(0.0f, 0.25f, 0.0f));
        actors[1]->controller.SetPosition(z0 + glm::vec3(0.5f, 0.25f, 0.0f));
        session.Step(1.0f / 60.0f);
    }
    auto snapContested = session.BuildSnapshot();
    REQUIRE(snapContested.hardpointContested);
    REQUIRE(snapContested.teamScores[0] == scoreBeforeContest);
    actors[0]->combat.health = 100.0f;
    actors[1]->combat.health = 100.0f;
    actors[0]->combat.spawnProtectionTimer = 0.0f;
    actors[1]->combat.spawnProtectionTimer = 0.0f;

    // Advance past 45 seconds total -> Hardpoint rotates cleanly to index 1
    for (int i = 0; i < 2700; ++i) {
        session.Step(1.0f / 60.0f);
    }
    REQUIRE(session.HardpointZoneIndex() == 1);

    // Trigger Hardpoint kill & MVP calculation cleanly
    const auto mvp = session.ComputeMvpSummary();
    REQUIRE(mvp.valid);
    REQUIRE(mvp.score > 0u);
    REQUIRE(mvp.highlightBadge == "OBJECTIVE ANCHOR");
}

TEST_CASE("Killcam replay buffer captures killer POV frames on local player elimination", "[phase6][killcam]") {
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
    settings.botCount = 1;
    settings.botDifficulty = gameplay::ai::BotDifficulty::Hard;

    gameplay::game_modes::LocalMatchSession session;
    REQUIRE(session.Init(settings, mapCfg, *mapModel, *mDb.Find("tdm"), wDb, &aDb));
    auto& actors = session.Actors();
    REQUIRE(actors.size() == 2u);

    // Clear lane at South spawn approach so RedBot sees and eliminates low-HP local player cleanly.
    actors[0]->controller.SetPosition(glm::vec3(0.0f, 0.2f, 15.0f));
    actors[1]->controller.SetPosition(glm::vec3(0.0f, 0.2f, 11.0f));
    actors[0]->combat.spawnProtectionTimer = 0.0f;
    actors[0]->combat.armor = 0.0f;
    actors[0]->combat.health = 5.0f;
    actors[1]->combat.spawnProtectionTimer = 0.0f;

    engine::input::PlayerInputCmd idle{};
    session.SubmitLocalInput(idle);
    for (int i = 0; i < 240 && actors[0]->combat.alive; ++i) {
        session.Step(1.0f / 60.0f);
    }

    REQUIRE(!actors[0]->combat.alive);
    const auto& clip = session.LastKillcamClip();
    REQUIRE(clip.valid);
    REQUIRE(clip.killerActorId == actors[1]->actorId);
    REQUIRE(clip.victimActorId == actors[0]->actorId);
    REQUIRE(!clip.frames.empty());
}
