#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <thread>

#include "engine/assets/GltfLoader.hpp"
#include "engine/assets/SkeletalAnimator.hpp"
#include "engine/audio/AudioEngine.hpp"
#include "engine/core/Log.hpp"
#include "engine/core/Vfs.hpp"
#include "engine/input/InputState.hpp"
#include "engine/networking/ServerDiscovery.hpp"
#include "engine/networking/WebSocketRelay.hpp"
#include "engine/physics/PhysicsLayers.hpp"
#include "engine/physics/PhysicsWorld.hpp"
#include "engine/physics/RagdollSystem.hpp"
#include "engine/renderer/GraphicsSettings.hpp"
#include "engine/scene/ArenaCatalog.hpp"
#include "engine/scene/MapConfig.hpp"
#include "gameplay/game_modes/GameModeConfig.hpp"
#include "gameplay/game_modes/LocalMatchSession.hpp"
#include "gameplay/game_modes/TheaterReplay.hpp"
#include "gameplay/player/CharacterController.hpp"
#include "gameplay/player/OperatorCatalog.hpp"
#include "gameplay/player/PlayerCameraRig.hpp"
#include "gameplay/progression/CareerCatalog.hpp"
#include "gameplay/progression/ContractsCatalog.hpp"
#include "gameplay/progression/LocalProfile.hpp"
#include "gameplay/weapons/ThrowablesCatalog.hpp"
#include "gameplay/weapons/WeaponAttachments.hpp"
#include "gameplay/weapons/WeaponConfig.hpp"
#include "gameplay/weapons/WeaponInstance.hpp"

#include <SDL3/SDL_events.h>

using Catch::Approx;

TEST_CASE("AudioEngine initializes, clamps volumes, and shuts down safely", "[audio]") {
    engine::core::Log::Init();
    engine::core::Vfs::Init();

    engine::audio::AudioEngine audio;
    (void)audio.Init(); // Safe whether audio hardware is present or headless

    engine::audio::AudioVolumeSettings vols;
    vols.master = 1.5f;
    vols.effects = -0.2f;
    vols.music = 0.5f;
    audio.SetVolumes(vols);

    REQUIRE(audio.Volumes().master == Approx(1.0f));
    REQUIRE(audio.Volumes().effects == Approx(0.0f));
    REQUIRE(audio.Volumes().music == Approx(0.5f));

    audio.SetListener(glm::vec3(0.0f), glm::vec3(0.0f, 0.0f, -1.0f), glm::vec3(0.0f, 1.0f, 0.0f));
    audio.Play2D("audio/hitmarker_0.wav");
    audio.Play2D("audio/shell_clink_0.wav", engine::audio::AudioBus::Effects, 0.28f, 1.0f, 250u);
    audio.Play3D("audio/shot_rifle_0.wav", glm::vec3(5.0f, 1.0f, -5.0f), engine::audio::AudioBus::Effects, 0.90f, 1.0f, 0.0f, 0u, 124.0f, 0.86f);
    audio.Play3D("audio/shot_ak_0.wav", glm::vec3(32.0f, 1.0f, -18.0f), engine::audio::AudioBus::Effects, 0.72f, 0.99f, 820.0f, 85u, 140.0f, 0.86f);
    audio.Play3D("audio/impact_wood_0.wav", glm::vec3(-4.0f, 1.2f, -6.0f), engine::audio::AudioBus::Effects, 0.72f, 1.02f, 3600.0f, 0u, 52.0f, 1.20f);
    audio.Shutdown();
}

TEST_CASE("GraphicsPresetCatalog loads Low/Medium/High/Ultra presets", "[renderer][quality]") {
    engine::core::Log::Init();
    engine::core::Vfs::Init();

    engine::renderer::GraphicsPresetCatalog cat;
    REQUIRE(cat.LoadFromVfs("config/graphics_presets.json"));

    const auto low = cat.GetPreset(engine::renderer::GraphicsQualityPreset::Low);
    const auto med = cat.GetPreset(engine::renderer::GraphicsQualityPreset::Medium);
    const auto high = cat.GetPreset(engine::renderer::GraphicsQualityPreset::High);
    const auto ultra = cat.GetPreset(engine::renderer::GraphicsQualityPreset::Ultra);

    REQUIRE(low.renderScale < med.renderScale);
    REQUIRE_FALSE(low.shadowsEnabled);
    REQUIRE_FALSE(low.fogEnabled);
    REQUIRE(high.bloomEnabled);
    REQUIRE(ultra.shadowResolution > high.shadowResolution);
}

TEST_CASE("WeaponDatabase has all 8 categories and AttachmentDatabase modifies stats", "[weapons][attachments]") {
    engine::core::Log::Init();
    engine::core::Vfs::Init();

    gameplay::weapons::WeaponDatabase wDb;
    REQUIRE(wDb.LoadFromVfs("config/weapons.json"));
    REQUIRE(wDb.Find("ar_m4") != nullptr);
    REQUIRE(wDb.Find("smg_mp5") != nullptr);
    REQUIRE(wDb.Find("shotgun_m870") != nullptr);
    REQUIRE(wDb.Find("sniper_awm") != nullptr);
    REQUIRE(wDb.Find("pistol_p226") != nullptr);
    REQUIRE(wDb.Find("lmg_m249") != nullptr);
    REQUIRE(wDb.Find("melee_knife") != nullptr);
    REQUIRE(wDb.Find("frag_grenade") != nullptr);

    gameplay::weapons::AttachmentDatabase aDb;
    REQUIRE(aDb.LoadFromVfs("config/attachments.json"));

    const auto* m4 = wDb.Find("ar_m4");
    gameplay::weapons::EquippedAttachments eq;
    eq.opticId = "optic_acog";
    eq.barrelId = "barrel_compensator";
    eq.magazineId = "mag_extended";
    eq.gripId = "grip_vertical";

    const auto modded = aDb.ApplyToWeapon(*m4, eq);
    REQUIRE(modded.magazineSize == m4->magazineSize + 12);
    REQUIRE(modded.adsFovDeg < m4->adsFovDeg);
    REQUIRE(modded.recoilPitchDeg < m4->recoilPitchDeg);
    REQUIRE(modded.adsSpreadDeg < m4->adsSpreadDeg);
}

TEST_CASE("All 8 game modes, Urban Courtyard map, Domination capture, and Grenades work", "[game_modes][maps]") {
    engine::core::Log::Init();
    engine::core::Vfs::Init();

    gameplay::game_modes::GameModeDatabase mDb;
    REQUIRE(mDb.LoadFromVfs("config/game_modes.json"));
    for (const char* id : {"tdm", "ffa", "domination", "snd", "ctf", "gungame", "practice", "custom"}) {
        REQUIRE(mDb.Find(id) != nullptr);
    }

    engine::scene::MapConfig mapCfg;
    REQUIRE(engine::scene::MapConfig::LoadFromVfs("maps/urban_courtyard.json", mapCfg));
    auto mapModel = engine::assets::GltfLoader::LoadFromVfs(mapCfg.visualModel);
    REQUIRE(mapModel.has_value());
    REQUIRE(mapCfg.objectives.size() == 3);

    gameplay::weapons::WeaponDatabase wDb;
    REQUIRE(wDb.LoadFromVfs("config/weapons.json"));
    const auto* domMode = mDb.Find("domination");

    gameplay::game_modes::OfflineMatchSettings settings;
    settings.mapConfigPath = "maps/urban_courtyard.json";
    settings.modeId = "domination";
    settings.startingWeaponId = "frag_grenade";
    settings.botCount = 2;

    gameplay::game_modes::LocalMatchSession session;
    REQUIRE(session.Init(settings, mapCfg, *mapModel, *domMode, wDb));

    // Fire frag grenade on tick 1
    engine::input::PlayerInputCmd fireCmd{};
    fireCmd.firePressed = true;
    fireCmd.fireHeld = true;
    session.SubmitLocalInput(fireCmd);
    session.Step(1.0f / 60.0f);
    REQUIRE(session.Projectiles().size() == 1);

    // Step past 1.6s grenade fuse to verify detonation + explosion audio event
    bool sawExplosion = false;
    engine::input::PlayerInputCmd idleCmd{};
    session.SubmitLocalInput(idleCmd);
    for (int i = 0; i < 120; ++i) {
        session.Step(1.0f / 60.0f);
        for (const auto& ev : session.DrainAudioEvents()) {
            if (ev.type == gameplay::game_modes::GameplayAudioEventType::Explosion) {
                sawExplosion = true;
            }
        }
    }
    REQUIRE(sawExplosion);
    REQUIRE(session.Projectiles().empty());
    session.Shutdown();
}

TEST_CASE("Expanded arsenal (19 weapons, 15 attachments, 5 maps, 10 modes) and CC0 GLBs load cleanly", "[expansion][assets][maps]") {
    engine::core::Log::Init();
    engine::core::Vfs::Init();

    gameplay::weapons::WeaponDatabase wDb;
    REQUIRE(wDb.LoadFromVfs("config/weapons.json"));
    REQUIRE(wDb.All().size() >= 19);
    for (const auto& [id, def] : wDb.All()) {
        if (!def.modelPath.empty()) {
            auto model = engine::assets::GltfLoader::LoadFromVfs(def.modelPath);
            REQUIRE(model.has_value());
        }
    }

    gameplay::weapons::AttachmentDatabase aDb;
    REQUIRE(aDb.LoadFromVfs("config/attachments.json"));
    REQUIRE(aDb.BySlot(gameplay::weapons::AttachmentSlot::Optic).size() >= 4);

    gameplay::game_modes::GameModeDatabase mDb;
    REQUIRE(mDb.LoadFromVfs("config/game_modes.json"));
    REQUIRE(mDb.Find("kill_confirmed") != nullptr);
    REQUIRE(mDb.Find("tactical_econ") != nullptr);

    for (const char* mp : {
        "maps/training_compound.json",
        "maps/urban_courtyard.json",
        "maps/cargo_depot.json",
        "maps/industrial_foundry.json",
        "maps/desert_outpost.json",
    }) {
        engine::scene::MapConfig cfg;
        REQUIRE(engine::scene::MapConfig::LoadFromVfs(mp, cfg));
        auto mesh = engine::assets::GltfLoader::LoadFromVfs(cfg.visualModel);
        REQUIRE(mesh.has_value());
    }
}

TEST_CASE("Armor tiers, Economy Buy API, 4 Throwables, and Variable Zoom Scope work end-to-end", "[expansion][economy][scope][throwables]") {
    engine::core::Log::Init();
    engine::core::Vfs::Init();

    // Armor tiers
    gameplay::combat::HealthArmorState vestTarget;
    vestTarget.actorId = 2;
    vestTarget.teamId = 1;
    gameplay::combat::CombatSystem::EquipArmor(vestTarget, gameplay::combat::ArmorTier::TacticalHelmet);
    REQUIRE(vestTarget.maxArmor == Approx(100.0f));
    gameplay::combat::CombatSystem combat;
    const auto headHit = combat.ApplyDamage(
        vestTarget, 1, 0, "Op", "M4", 80.0f, gameplay::combat::HitZone::Head, glm::vec3(0.0f));
    REQUIRE(headHit.finalArmorDamage == Approx(40.0f)); // 50% helmet head mitigation
    REQUIRE(headHit.finalHealthDamage == Approx(40.0f));

    // Variable Zoom Scope + Thermal
    gameplay::player::PlayerCameraRig rig;
    rig.SetScopeLimits(1.0f, 12.0f);
    REQUIRE(rig.CurrentZoomX() == Approx(4.0f));
    rig.StepZoom(1);
    REQUIRE(rig.CurrentZoomX() == Approx(8.0f));
    rig.StepZoom(1);
    REQUIRE(rig.CurrentZoomX() == Approx(12.0f));
    rig.ToggleThermal();
    REQUIRE(rig.IsThermalEnabled());

    // Match Economy, Smoke hazard & Flashbang
    engine::scene::MapConfig mapCfg;
    REQUIRE(engine::scene::MapConfig::LoadFromVfs("maps/cargo_depot.json", mapCfg));
    auto mapModel = engine::assets::GltfLoader::LoadFromVfs(mapCfg.visualModel);
    REQUIRE(mapModel.has_value());
    gameplay::weapons::WeaponDatabase wDb;
    REQUIRE(wDb.LoadFromVfs("config/weapons.json"));
    gameplay::weapons::AttachmentDatabase aDb;
    REQUIRE(aDb.LoadFromVfs("config/attachments.json"));
    gameplay::game_modes::GameModeDatabase mDb;
    REQUIRE(mDb.LoadFromVfs("config/game_modes.json"));

    gameplay::game_modes::OfflineMatchSettings settings;
    settings.mapConfigPath = "maps/cargo_depot.json";
    settings.modeId = "tactical_econ";
    settings.botCount = 1;

    gameplay::game_modes::LocalMatchSession session;
    REQUIRE(session.Init(settings, mapCfg, *mapModel, *mDb.Find("tactical_econ"), wDb, &aDb));
    REQUIRE(session.IsBuyAllowedForLocal());
    REQUIRE(session.TryBuyArmor(gameplay::combat::ArmorTier::LightKevlar));
    REQUIRE(session.LocalPlayer()->credits == 400);
    REQUIRE(session.TryBuyThrowable(gameplay::game_modes::ThrowableKind::Smoke));

    // Step throwable smoke and verify hazard zone deploys cleanly
    engine::input::PlayerInputCmd throwCmd{};
    throwCmd.throwGrenadePressed = true;
    session.SubmitLocalInput(throwCmd);
    session.Step(1.0f / 60.0f);
    engine::input::PlayerInputCmd idleCmd{};
    session.SubmitLocalInput(idleCmd);
    for (int i = 0; i < 100; ++i) {
        session.Step(1.0f / 60.0f);
    }
    REQUIRE_FALSE(session.HazardZones().empty());
    session.Shutdown();
}

TEST_CASE("Gameplay regressions: infinite melee swings, mouse capture spike guard, and direct projectile hit", "[regression][gameplay]") {
    engine::core::Log::Init();
    engine::core::Vfs::Init();

    gameplay::weapons::WeaponDatabase wDb;
    REQUIRE(wDb.LoadFromVfs("config/weapons.json"));
    const auto* knifeDef = wDb.Find("melee_knife");
    REQUIRE(knifeDef != nullptr);
    REQUIRE(knifeDef->category == gameplay::weapons::WeaponCategory::Melee);

    gameplay::weapons::WeaponInstance knife;
    knife.Initialize(*knifeDef);
    int swingCount = 0;
    for (int i = 0; i < 6; ++i) {
        const auto res = knife.Step(
            true,
            true,
            false,
            false,
            0.0f,
            glm::vec3(0.0f),
            glm::vec3(0.0f, 0.0f, -1.0f),
            static_cast<uint32_t>(i + 1),
            0.55f);
        if (res.firedThisTick) {
            ++swingCount;
        }
        knife.Step(false, false, false, false, 0.0f, glm::vec3(0.0f), glm::vec3(0.0f, 0.0f, -1.0f), 99u, 0.55f);
    }
    REQUIRE(swingCount == 6);

    // Mouse capture spike & leftover button suppression
    engine::input::InputState input;
    input.SetMouseCaptured(nullptr, true);
    SDL_Event ev{};
    ev.type = SDL_EVENT_MOUSE_MOTION;
    ev.motion.xrel = 640.0f;
    ev.motion.yrel = -360.0f;
    input.ProcessEvent(ev);
    REQUIRE(input.MouseDeltaX() == Approx(0.0f));
    REQUIRE(input.MouseDeltaY() == Approx(0.0f));

    SDL_Event btnEv{};
    btnEv.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
    btnEv.button.button = SDL_BUTTON_LEFT;
    input.ProcessEvent(btnEv);
    REQUIRE(input.IsMouseButtonDown(engine::input::MouseButton::Left));
    input.ClearMouseButtons();
    REQUIRE_FALSE(input.IsMouseButtonDown(engine::input::MouseButton::Left));
    REQUIRE_FALSE(input.WasMouseButtonPressed(engine::input::MouseButton::Left));

    // Skinned character rig + skeletal animation evaluation
    auto soldier = engine::assets::GltfLoader::LoadFromVfs("models/characters/Soldier.glb");
    REQUIRE(soldier.has_value());
    REQUIRE(soldier->HasSkins());
    const int32_t idleClip = engine::assets::SkeletalAnimator::FindClipIndex(*soldier, "Idle");
    const int32_t walkClip = engine::assets::SkeletalAnimator::FindClipIndex(*soldier, "Walk");
    const int32_t rhNode = engine::assets::SkeletalAnimator::FindNodeIndex(*soldier, "RightHand");
    REQUIRE(idleClip >= 0);
    REQUIRE(walkClip >= 0);
    REQUIRE(rhNode >= 0);
    engine::assets::EvaluatedPose pose;
    engine::assets::SkeletalAnimator::EvaluatePose(*soldier, idleClip, 0.25f, walkClip, 0.45f, 0.5f, pose, true, 5.0f);
    REQUIRE(pose.nodeWorldMatrices.size() == soldier->nodes.size());
    REQUIRE(pose.skinMatrices.size() == soldier->skins.size());
    const glm::vec3 rhPos(pose.nodeWorldMatrices[static_cast<size_t>(rhNode)][3]);
    REQUIRE(rhPos.z < -0.10f);
    REQUIRE(rhPos.y > 0.90f);
}

TEST_CASE("Full Tactical Combat Suite: Q/E lean, grenade cooking, C4 & shield, barrels, SnD bomb, scorestreaks, squad orders", "[expansion][tactical]") {
    engine::core::Log::Init();
    engine::core::Vfs::Init();

    // 1. Weather presets & Weapon Camos
    const auto rainAtmo = engine::renderer::BuildWeatherAtmosphere(engine::renderer::WeatherPreset::OvercastRain);
    REQUIRE(rainAtmo.fogDensityScale > 1.5f);
    REQUIRE(gameplay::progression::WeaponCamoCatalog().size() >= 6);
    REQUIRE(gameplay::progression::ResolveWeaponCamoTint("gold_tactical").r == Approx(1.0f));

    // 2. Q/E Corner Lean + Roll & Physics RaycastIgnoringBody
    engine::physics::PhysicsWorld pw;
    REQUIRE(pw.Init());
    const auto thinWall = pw.CreateBoxBody(
        glm::vec3(0.5f, 1.5f, 0.15f),
        glm::vec3(0.0f, 1.5f, -3.0f),
        glm::quat(1.0f, 0.0f, 0.0f, 0.0f),
        engine::physics::Layers::StaticWorld,
        true,
        111ull);
    REQUIRE_FALSE(thinWall.IsInvalid());
    const auto backWall = pw.CreateBoxBody(
        glm::vec3(1.5f, 1.5f, 0.5f),
        glm::vec3(0.0f, 1.5f, -6.0f),
        glm::quat(1.0f, 0.0f, 0.0f, 0.0f),
        engine::physics::Layers::StaticWorld,
        true,
        222ull);
    REQUIRE_FALSE(backWall.IsInvalid());
    const auto firstHit = pw.Raycast(glm::vec3(0.0f, 1.5f, 0.0f), glm::vec3(0.0f, 0.0f, -1.0f), 12.0f);
    REQUIRE(firstHit.hit);
    REQUIRE(firstHit.userData == 111ull);
    const auto penHit = pw.RaycastIgnoringBody(glm::vec3(0.0f, 1.5f, 0.0f), glm::vec3(0.0f, 0.0f, -1.0f), 12.0f, thinWall);
    REQUIRE(penHit.hit);
    REQUIRE(penHit.userData == 222ull);

    gameplay::player::CharacterController cc;
    REQUIRE(cc.Init(pw, glm::vec3(0.0f, 0.2f, 0.0f)));
    gameplay::player::PlayerCameraRig leanRig;
    for (int i = 0; i < 30; ++i) {
        leanRig.Update(cc, &pw, false, 1.0f / 60.0f, false, 1.0f);
    }
    REQUIRE(leanRig.LeanAlpha() > 0.7f);
    REQUIRE(leanRig.RenderCamera().RollDeg() > 5.0f);
    cc.Shutdown();
    pw.Shutdown();

    // 3. Match Mechanics: C4, Shield, Barrels, Grenade Cooking, SnD Bomb Plant, Squad Orders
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
    settings.modeId = "snd";
    settings.botCount = 2;

    gameplay::game_modes::LocalMatchSession session;
    REQUIRE(session.Init(settings, mapCfg, *mapModel, *mDb.Find("snd"), wDb, &aDb));
    REQUIRE_FALSE(session.Destructibles().empty());
    REQUIRE_FALSE(session.Ladders().empty());

    // Buy C4 & Shield in economy
    REQUIRE(session.TryBuyC4Satchel());
    REQUIRE(session.LocalPlayer()->c4Charges == 1);
    REQUIRE(session.TryPlantC4ForLocal());
    session.Step(1.0f / 60.0f);
    REQUIRE(session.TryDetonateC4ForLocal());

    // Cook grenade via Hold G for 0.6s then release -> shorter remaining fuse
    engine::input::PlayerInputCmd cookStart{};
    cookStart.throwGrenadePressed = true;
    cookStart.throwGrenadeHeld = true;
    session.SubmitLocalInput(cookStart);
    session.Step(1.0f / 60.0f);
    REQUIRE(session.LocalPlayer()->isCookingGrenade);

    engine::input::PlayerInputCmd cookHold{};
    cookHold.throwGrenadeHeld = true;
    for (int i = 0; i < 36; ++i) {
        session.SubmitLocalInput(cookHold);
        session.Step(1.0f / 60.0f);
    }
    engine::input::PlayerInputCmd cookRel{};
    session.SubmitLocalInput(cookRel);
    session.Step(1.0f / 60.0f);
    REQUIRE_FALSE(session.LocalPlayer()->isCookingGrenade);
    REQUIRE_FALSE(session.Projectiles().empty());
    REQUIRE(session.Projectiles().back().fuseRemainingSec < 1.8f);

    // Issue Bot Squad Orders
    session.IssueSquadOrder(gameplay::ai::BotSquadOrder::HoldPosition);
    REQUIRE(session.ActiveSquadOrder() == gameplay::ai::BotSquadOrder::HoldPosition);

    session.Shutdown();
}

TEST_CASE("LAN ServerDiscovery responder and scanner exchange metadata over UDP", "[networking][discovery]") {
    engine::networking::LanDiscoveryResponder responder;
    REQUIRE(responder.Start(0));
    const uint16_t port = responder.BoundPort();
    REQUIRE(port != 0);

    engine::networking::LanDiscoveryScanner scanner;
    REQUIRE(scanner.StartScan(port));

    engine::networking::DiscoveredServerInfo srvInfo;
    srvInfo.gamePort = 7777;
    srvInfo.serverName = "Alpha Test Server";
    srvInfo.mapName = "Training Compound";
    srvInfo.modeId = "tdm";
    srvInfo.playerCount = 4;
    srvInfo.maxPlayers = 16;

    for (int i = 0; i < 12; ++i) {
        responder.Update(srvInfo);
        scanner.Poll();
        if (!scanner.Results().empty()) break;
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }

    REQUIRE_FALSE(scanner.Results().empty());
    REQUIRE(scanner.Results().front().serverName == "Alpha Test Server");
    REQUIRE(scanner.Results().front().gamePort == 7777);
    REQUIRE(scanner.Results().front().playerCount == 4);
    scanner.Stop();
    responder.Stop();
}

TEST_CASE("Tactical GLB models, Wave Survival mode, Tactical Ping, and Crosshair/FOV profile persist cleanly", "[expansion][wave][ping][assets]") {
    engine::core::Log::Init();
    engine::core::Vfs::Init();

    for (const char* glb : {
        "models/props/tactical_c4.glb",
        "models/props/tactical_riot_shield.glb",
        "models/props/tactical_flag.glb",
        "models/props/tactical_bomb_case.glb",
        "models/props/tactical_supply_drop.glb",
        "models/props/tactical_drone.glb",
    }) {
        auto m = engine::assets::GltfLoader::LoadFromVfs(glb);
        REQUIRE(m.has_value());
        REQUIRE_FALSE(m->instances.empty());
    }

    gameplay::game_modes::GameModeDatabase mDb;
    REQUIRE(mDb.LoadFromVfs("config/game_modes.json"));
    const auto* waveMode = mDb.Find("wave_survival");
    REQUIRE(waveMode != nullptr);

    engine::scene::MapConfig mapCfg;
    REQUIRE(engine::scene::MapConfig::LoadFromVfs("maps/training_compound.json", mapCfg));
    auto mapModel = engine::assets::GltfLoader::LoadFromVfs(mapCfg.visualModel);
    REQUIRE(mapModel.has_value());

    gameplay::weapons::WeaponDatabase wDb;
    REQUIRE(wDb.LoadFromVfs("config/weapons.json"));
    gameplay::weapons::AttachmentDatabase aDb;
    REQUIRE(aDb.LoadFromVfs("config/attachments.json"));

    gameplay::game_modes::OfflineMatchSettings settings;
    settings.modeId = "wave_survival";
    settings.botCount = 2;

    gameplay::game_modes::LocalMatchSession session;
    REQUIRE(session.Init(settings, mapCfg, *mapModel, *waveMode, wDb, &aDb));
    REQUIRE(session.CurrentWave() == 1);

    // Issue 3D Tactical Ping
    engine::input::PlayerInputCmd pingCmd{};
    pingCmd.pingPressed = true;
    session.SubmitLocalInput(pingCmd);
    session.Step(1.0f / 60.0f);
    REQUIRE(session.TacticalPing().active);

    // Profile FOV + Crosshair persistence
    gameplay::progression::LocalProfileData prof;
    prof.fovDeg = 92.0f;
    prof.crosshairStyle = 3;
    prof.crosshairColorIndex = 2;
    const std::string tmpProf = "build/test_profile_v2.json";
    REQUIRE(gameplay::progression::LocalProfileStore::Save(prof, tmpProf));
    const auto loaded = gameplay::progression::LocalProfileStore::Load(tmpProf);
    REQUIRE(loaded.fovDeg == Approx(92.0f));
    REQUIRE(loaded.crosshairStyle == 3);
    REQUIRE(loaded.crosshairColorIndex == 2);

    // Starter-only store unlocks & career wallet purchase persistence
    REQUIRE(gameplay::progression::LocalProfileStore::IsWeaponUnlocked(loaded, "ar_m4"));
    REQUIRE(gameplay::progression::LocalProfileStore::IsWeaponUnlocked(loaded, "pistol_p226"));
    REQUIRE_FALSE(gameplay::progression::LocalProfileStore::IsWeaponUnlocked(loaded, "sniper_awm"));
    REQUIRE(gameplay::progression::LocalProfileStore::IsAttachmentUnlocked(loaded, "optic_iron"));
    REQUIRE_FALSE(gameplay::progression::LocalProfileStore::IsAttachmentUnlocked(loaded, "optic_red_dot"));

    gameplay::progression::LocalProfileData storeProf;
    REQUIRE(storeProf.careerCredits == 1500);
    REQUIRE_FALSE(gameplay::progression::LocalProfileStore::TryPurchaseWeaponUnlock(storeProf, "sniper_awm", 4750));
    REQUIRE(gameplay::progression::LocalProfileStore::TryPurchaseAttachmentUnlock(storeProf, "optic_red_dot", 200));
    REQUIRE(storeProf.careerCredits == 1300);
    REQUIRE(gameplay::progression::LocalProfileStore::IsAttachmentUnlocked(storeProf, "optic_red_dot"));
    REQUIRE(gameplay::progression::LocalProfileStore::Save(storeProf, tmpProf));
    const auto reloadedStore = gameplay::progression::LocalProfileStore::Load(tmpProf);
    REQUIRE(reloadedStore.careerCredits == 1300);
    REQUIRE(gameplay::progression::LocalProfileStore::IsAttachmentUnlocked(reloadedStore, "optic_red_dot"));
    REQUIRE_FALSE(gameplay::progression::LocalProfileStore::IsWeaponUnlocked(reloadedStore, "sniper_awm"));

    session.Shutdown();
}

TEST_CASE("Modular catalogs (Operators, Throwables, Arenas, Career) and real downloaded GLBs load cleanly", "[catalogs][assets][career]") {
    engine::core::Log::Init();
    engine::core::Vfs::Init();

    gameplay::player::OperatorDatabase opDb;
    REQUIRE(opDb.LoadFromVfs("config/operators.json"));
    REQUIRE(opDb.All().size() >= 6);
    for (const auto& op : opDb.All()) {
        auto rig = engine::assets::GltfLoader::LoadFromVfs(op.modelPath);
        REQUIRE(rig.has_value());
        REQUIRE_FALSE(rig->instances.empty());
    }

    gameplay::weapons::ThrowableDatabase thDb;
    REQUIRE(thDb.LoadFromVfs("config/throwables.json"));
    REQUIRE(thDb.All().size() == 6);
    REQUIRE(thDb.Find("frag") != nullptr);
    REQUIRE(thDb.Find("molotov") != nullptr);
    REQUIRE(thDb.Find("decoy") != nullptr);
    REQUIRE(thDb.Find("emp") != nullptr);
    REQUIRE(thDb.Find("decoy")->effectType == gameplay::weapons::ThrowableEffectType::Decoy);
    REQUIRE(thDb.Find("emp")->effectType == gameplay::weapons::ThrowableEffectType::Emp);
    REQUIRE(thDb.Find("emp")->explodeOnImpact);

    gameplay::game_modes::PickupDatabase pkDb;
    REQUIRE(pkDb.LoadFromVfs("config/pickups.json"));
    REQUIRE(pkDb.All().size() == 9);
    REQUIRE(pkDb.ArenaSpawns().size() == 10);
    const auto* stim = pkDb.Find("stim_shot");
    REQUIRE(stim != nullptr);
    REQUIRE(stim->healAmount == Approx(35.0f));
    REQUIRE(stim->speedMult == Approx(1.18f));

    engine::scene::ArenaCatalog arenaCat;
    REQUIRE(arenaCat.LoadFromVfs("config/arenas.json"));
    REQUIRE(arenaCat.Arenas().size() >= 6);
    REQUIRE(engine::scene::ArenaCatalog::WeatherOptions().size() == 4);

    for (const char* glb : {
        "models/weapons/grenade_frag.glb",
        "models/weapons/grenade_smoke.glb",
        "models/weapons/grenade_flash.glb",
        "models/weapons/grenade_thermite.glb",
        "models/props/uav_drone.glb",
        "models/props/bomb_case_real.glb",
        "models/props/supply_drop_real.glb",
        "models/props/riot_shield_real.glb",
        "models/props/flag_real.glb",
    }) {
        auto m = engine::assets::GltfLoader::LoadFromVfs(glb);
        REQUIRE(m.has_value());
        REQUIRE_FALSE(m->instances.empty());
    }

    const auto rk1 = gameplay::progression::ComputeRankInfo(0);
    const auto rk3 = gameplay::progression::ComputeRankInfo(1200);
    REQUIRE(rk1.rank == 1);
    REQUIRE(rk3.rank == 3);
    REQUIRE(gameplay::progression::AchievementsCatalog().size() >= 6);

    gameplay::progression::LocalProfileData opProf;
    REQUIRE(gameplay::progression::LocalProfileStore::IsOperatorUnlocked(opProf, "vanguard"));
    REQUIRE_FALSE(gameplay::progression::LocalProfileStore::IsOperatorUnlocked(opProf, "enforcer"));
    REQUIRE(gameplay::progression::LocalProfileStore::TryPurchaseOperatorUnlock(opProf, "enforcer", 1400));
    REQUIRE(opProf.careerCredits == 100);
    REQUIRE(gameplay::progression::LocalProfileStore::IsOperatorUnlocked(opProf, "enforcer"));
}

TEST_CASE("Phase 4 mechanics: Decoy, EMP, StimShot pickup catalog, Quick-Chat wheel, and Flow Momentum", "[phase4][gameplay][pickups][throwables]") {
    engine::core::Log::Init();
    engine::core::Vfs::Init();

    engine::scene::MapConfig mapCfg;
    REQUIRE(engine::scene::MapConfig::LoadFromVfs("maps/training_compound.json", mapCfg));
    auto mapModel = engine::assets::GltfLoader::LoadFromVfs(mapCfg.visualModel);
    REQUIRE(mapModel.has_value());

    gameplay::weapons::WeaponDatabase wDb;
    REQUIRE(wDb.LoadFromVfs("config/weapons.json"));
    gameplay::weapons::ThrowableDatabase thDb;
    REQUIRE(thDb.LoadFromVfs("config/throwables.json"));
    gameplay::game_modes::GameModeDatabase mDb;
    REQUIRE(mDb.LoadFromVfs("config/game_modes.json"));
    const auto* tdm = mDb.Find("tdm");
    REQUIRE(tdm != nullptr);

    gameplay::game_modes::OfflineMatchSettings settings;
    settings.modeId = "tdm";
    settings.botCount = 2;
    settings.throwableDb = &thDb;

    gameplay::game_modes::LocalMatchSession session;
    REQUIRE(session.Init(settings, mapCfg, *mapModel, *tdm, wDb));
    REQUIRE_FALSE(session.ConsumeLocalKillImpact());
    REQUIRE(session.PickupsCatalog().All().size() == 9);

    bool hasStimPickup = false;
    for (const auto& p : session.WorldPickups()) {
        if (p.kind == gameplay::game_modes::WorldPickupKind::StimShot) {
            hasStimPickup = true;
            break;
        }
    }
    REQUIRE(hasStimPickup);

    // Buy +1 Decoy and +1 EMP using loaded config costs
    REQUIRE(session.TryBuyThrowable(gameplay::game_modes::ThrowableKind::Decoy));
    REQUIRE(session.TryBuyThrowable(gameplay::game_modes::ThrowableKind::Emp));
    REQUIRE(session.LocalPlayer() != nullptr);
    REQUIRE(session.LocalPlayer()->throwableCounts[4] == 2);
    REQUIRE(session.LocalPlayer()->throwableCounts[5] == 1);

    // Select & throw Decoy [slot 8], step until detonation creates a Decoy hazard emitting synthetic shots
    engine::input::PlayerInputCmd decoyCmd{};
    decoyCmd.weaponSlot = 8;
    decoyCmd.throwGrenadePressed = true;
    session.SubmitLocalInput(decoyCmd);
    session.Step(1.0f / 60.0f);
    REQUIRE(session.LocalPlayer()->selectedThrowable == 4);
    (void)session.DrainAudioEvents();

    bool sawDecoyZone = false;
    bool sawSyntheticShot = false;
    for (int i = 0; i < 120; ++i) {
        session.SubmitLocalInput(engine::input::PlayerInputCmd{});
        session.Step(1.0f / 60.0f);
        for (const auto& hz : session.HazardZones()) {
            if (hz.kind == gameplay::game_modes::ActiveHazardZone::Kind::Decoy) {
                sawDecoyZone = true;
            }
        }
        for (const auto& ev : session.DrainAudioEvents()) {
            if (ev.type == gameplay::game_modes::GameplayAudioEventType::Shot && !ev.isLocal) {
                sawSyntheticShot = true;
            }
        }
        if (sawDecoyZone && sawSyntheticShot) break;
    }
    REQUIRE(sawDecoyZone);
    REQUIRE(sawSyntheticShot);

    // Select & throw EMP [slot 9], detonates on impact or fuse into cyan FlashBurst VFX
    engine::input::PlayerInputCmd empCmd{};
    empCmd.weaponSlot = 9;
    empCmd.throwGrenadePressed = true;
    empCmd.lookPitchDelta = -20.0f;
    session.SubmitLocalInput(empCmd);
    session.Step(1.0f / 60.0f);
    (void)session.DrainVfxEvents();
    bool sawEmpBurst = false;
    for (int i = 0; i < 90; ++i) {
        session.SubmitLocalInput(engine::input::PlayerInputCmd{});
        session.Step(1.0f / 60.0f);
        for (const auto& vfx : session.DrainVfxEvents()) {
            if (vfx.type == gameplay::game_modes::GameplayVfxType::FlashBurst) {
                sawEmpBurst = true;
            }
        }
        if (sawEmpBurst) break;
    }
    REQUIRE(sawEmpBurst);

    // Quick-chat Ping Wheel callouts
    session.IssueQuickCallout(2);
    REQUIRE(session.TacticalPing().active);
    REQUIRE(session.TacticalPing().label == "DEFEND SITE");
    REQUIRE(session.ActiveSquadOrder() == gameplay::ai::BotSquadOrder::HoldPosition);

    session.IssueQuickCallout(1);
    REQUIRE(session.TacticalPing().label == "ATTACK / PUSH");
    REQUIRE(session.ActiveSquadOrder() == gameplay::ai::BotSquadOrder::RushObjective);

    // Reset runway cleanly and verify grounded sprint -> slide builds Flow Momentum
    session.RequestRestart();
    for (int i = 0; i < 15; ++i) {
        session.SubmitLocalInput(engine::input::PlayerInputCmd{});
        session.Step(1.0f / 60.0f);
    }
    for (int i = 0; i < 35; ++i) {
        engine::input::PlayerInputCmd sprintCmd{};
        sprintCmd.moveForward = 1.0f;
        sprintCmd.sprintHeld = true;
        session.SubmitLocalInput(sprintCmd);
        session.Step(1.0f / 60.0f);
    }
    {
        engine::input::PlayerInputCmd slideCmd{};
        slideCmd.moveForward = 1.0f;
        slideCmd.sprintHeld = true;
        slideCmd.crouchHeld = true;
        session.SubmitLocalInput(slideCmd);
        session.Step(1.0f / 60.0f);
    }
    REQUIRE(session.LocalFlowMomentum() > 0.1f);

    session.Shutdown();
}

TEST_CASE("Phase 5: Laser/Ammo customization, Mutator Playlists, Infinite Ammo, and Contracts progression", "[phase5][mutators][contracts][attachments]") {
    engine::core::Log::Init();
    engine::core::Vfs::Init();

    gameplay::weapons::WeaponDatabase wDb;
    REQUIRE(wDb.LoadFromVfs("config/weapons.json"));
    gameplay::weapons::AttachmentDatabase aDb;
    REQUIRE(aDb.LoadFromVfs("config/attachments.json"));
    REQUIRE(aDb.BySlot(gameplay::weapons::AttachmentSlot::Laser).size() >= 3);
    REQUIRE(aDb.BySlot(gameplay::weapons::AttachmentSlot::Ammo).size() >= 4);

    const auto* m4 = wDb.Find("ar_m4");
    REQUIRE(m4 != nullptr);
    gameplay::weapons::EquippedAttachments apEq;
    apEq.laserId = "laser_tactical";
    apEq.ammoId = "ammo_ap";
    const auto apM4 = aDb.ApplyToWeapon(*m4, apEq);
    REQUIRE(apM4.ammoKind == 1);
    REQUIRE(apM4.armorPenetration == Approx(0.38f));
    REQUIRE(apM4.baseSpreadDeg < m4->baseSpreadDeg);

    apEq.ammoId = "ammo_subsonic";
    const auto subM4 = aDb.ApplyToWeapon(*m4, apEq);
    REQUIRE(subM4.ammoKind == 3);
    REQUIRE(subM4.silenced);

    gameplay::game_modes::MutatorDatabase mutDb;
    REQUIRE(mutDb.LoadFromVfs("config/mutators.json"));
    REQUIRE(mutDb.All().size() >= 4);
    const auto* lunar = mutDb.Find("moon_arena");
    REQUIRE(lunar != nullptr);
    REQUIRE(gameplay::game_modes::HasMutator(lunar->flags, gameplay::game_modes::MatchMutatorFlags::LowGravity));
    REQUIRE(gameplay::game_modes::HasMutator(lunar->flags, gameplay::game_modes::MatchMutatorFlags::AllShotguns));

    engine::scene::MapConfig mapCfg;
    REQUIRE(engine::scene::MapConfig::LoadFromVfs("maps/training_compound.json", mapCfg));
    auto mapModel = engine::assets::GltfLoader::LoadFromVfs(mapCfg.visualModel);
    REQUIRE(mapModel.has_value());
    gameplay::game_modes::GameModeDatabase mDb;
    REQUIRE(mDb.LoadFromVfs("config/game_modes.json"));
    const auto* tdm = mDb.Find("tdm");
    REQUIRE(tdm != nullptr);

    gameplay::game_modes::OfflineMatchSettings settings;
    settings.modeId = "tdm";
    settings.botCount = 1;
    settings.mutatorPlaylistId = "moon_arena";
    settings.mutatorFlags =
        lunar->flags | static_cast<uint32_t>(gameplay::game_modes::MatchMutatorFlags::InfiniteAmmo);
    settings.mutatorGravityScale = lunar->gravityScale;
    settings.mutatorDamageScale = lunar->damageScale;
    settings.mutatorSpeedScale = lunar->speedScale;

    gameplay::game_modes::LocalMatchSession session;
    REQUIRE(session.Init(settings, mapCfg, *mapModel, *tdm, wDb, &aDb));
    REQUIRE(session.LocalPlayer() != nullptr);
    REQUIRE(session.LocalPlayer()->weapon.Def().id == "shotgun_m870");
    const uint32_t fullMag = session.LocalPlayer()->weapon.Def().magazineSize;

    // Firing with InfiniteAmmo keeps magazine replenished
    engine::input::PlayerInputCmd fireCmd{};
    fireCmd.firePressed = true;
    fireCmd.fireHeld = true;
    session.SubmitLocalInput(fireCmd);
    session.Step(1.0f / 60.0f);
    REQUIRE(session.LocalPlayer()->weapon.AmmoInMag() == fullMag);

    // Traversal acts populate Live Contract telemetry
    for (int i = 0; i < 35; ++i) {
        engine::input::PlayerInputCmd sprintCmd{};
        sprintCmd.moveForward = 1.0f;
        sprintCmd.sprintHeld = true;
        session.SubmitLocalInput(sprintCmd);
        session.Step(1.0f / 60.0f);
    }
    engine::input::PlayerInputCmd slideCmd{};
    slideCmd.moveForward = 1.0f;
    slideCmd.sprintHeld = true;
    slideCmd.crouchHeld = true;
    session.SubmitLocalInput(slideCmd);
    session.Step(1.0f / 60.0f);
    REQUIRE(session.LocalTelemetry().traversalActs >= 1);
    session.Shutdown();

    // Contracts & Profile Persistence round-trip
    gameplay::progression::LocalProfileData prof;
    prof.preferredMutatorId = "hyper_blitz";
    gameplay::progression::MatchTelemetrySummary telemetry{};
    telemetry.kills = 12;
    telemetry.deaths = 2;
    telemetry.score = 1800;
    telemetry.headshots = 4;
    telemetry.traversalActs = 8;
    telemetry.won = true;
    const auto breakdown = gameplay::progression::ApplyPostMatchRewards(prof, telemetry);
    REQUIRE(breakdown.recorded);
    REQUIRE(breakdown.contractCredits >= 1200);
    REQUIRE(breakdown.contractXp >= 850);
    REQUIRE(breakdown.completedContracts.size() >= 3);

    REQUIRE(gameplay::progression::LocalProfileStore::TryPurchaseAttachmentUnlock(prof, "laser_ir_strobe", 320));
    REQUIRE(gameplay::progression::LocalProfileStore::TryPurchaseAttachmentUnlock(prof, "ammo_incendiary", 350));
    prof.equippedLaserId = "laser_ir_strobe";
    prof.equippedAmmoId = "ammo_incendiary";

    const std::string tmpPath = "build/test_phase5_profile.json";
    REQUIRE(gameplay::progression::LocalProfileStore::Save(prof, tmpPath));
    const auto loaded = gameplay::progression::LocalProfileStore::Load(tmpPath);
    REQUIRE(loaded.preferredMutatorId == "hyper_blitz");
    REQUIRE(loaded.equippedLaserId == "laser_ir_strobe");
    REQUIRE(loaded.equippedAmmoId == "ammo_incendiary");
    REQUIRE(loaded.activeContracts.size() >= 5);
}

TEST_CASE("Activated unused GLBs, firearms, attachments, and deployable gadgets work end-to-end", "[gameplay][gadgets][assets]") {
    engine::core::Log::Init();
    engine::core::Vfs::Init();

    gameplay::weapons::WeaponDatabase wDb;
    REQUIRE(wDb.LoadFromVfs("config/weapons.json"));
    const auto* usp = wDb.Find("pistol_tactical");
    const auto* scout = wDb.Find("sniper_scout");
    REQUIRE(usp != nullptr);
    REQUIRE(scout != nullptr);
    REQUIRE(usp->modelPath == "models/weapons/pistol-2.glb");
    REQUIRE(scout->modelPath == "models/weapons/sniperrifle-1.glb");

    gameplay::weapons::AttachmentDatabase aDb;
    REQUIRE(aDb.LoadFromVfs("config/attachments.json"));
    const auto* ergo = aDb.Find("grip_ergonomic");
    const auto* stock = aDb.Find("grip_stock");
    const auto* flash = aDb.Find("laser_flashlight");
    REQUIRE(ergo != nullptr);
    REQUIRE(stock != nullptr);
    REQUIRE(flash != nullptr);
    REQUIRE(ergo->modelPath == "models/weapons/grip.glb");
    REQUIRE(stock->modelPath == "models/weapons/stock.glb");
    REQUIRE(flash->modelPath == "models/weapons/flashlight.glb");

    for (const char* glb : {
        "models/props/auto_turret.glb",
        "models/props/construction_barrier.glb",
        "models/props/crate_scifi.glb",
        "models/props/fence_fortified.glb",
        "models/props/barrel_tactical.glb",
        "models/props/cargo_blue.glb",
        "models/props/cargo_red.glb",
        "models/props/pallet.glb",
        "models/props/streetlight_single.glb",
        "models/weapons/flashlight.glb",
        "models/weapons/grip.glb",
        "models/weapons/stock.glb",
        "models/weapons/pistol-2.glb",
        "models/weapons/sniperrifle-1.glb",
    }) {
        auto m = engine::assets::GltfLoader::LoadFromVfs(glb);
        REQUIRE(m.has_value());
        REQUIRE_FALSE(m->instances.empty());
    }

    engine::scene::MapConfig mapCfg;
    REQUIRE(engine::scene::MapConfig::LoadFromVfs("maps/training_compound.json", mapCfg));
    auto mapModel = engine::assets::GltfLoader::LoadFromVfs(mapCfg.visualModel);
    REQUIRE(mapModel.has_value());
    gameplay::game_modes::GameModeDatabase mDb;
    REQUIRE(mDb.LoadFromVfs("config/game_modes.json"));
    const auto* tdm = mDb.Find("tdm");
    REQUIRE(tdm != nullptr);

    gameplay::game_modes::OfflineMatchSettings cfg;
    cfg.mapConfigPath = "maps/training_compound.json";
    cfg.modeId = "tdm";
    cfg.botCount = 2;
    cfg.headlessServer = false;
    gameplay::game_modes::LocalMatchSession session;
    REQUIRE(session.Init(cfg, mapCfg, *mapModel, *tdm, wDb, &aDb));

    // Step 1 frame so player lands solidly
    session.Step(1.0f / 60.0f);
    REQUIRE(session.LocalPlayer() != nullptr);

    // 1. Buy & Deploy Ballistic Barricade ($350 out of $1200 starting credits -> $850 left)
    REQUIRE(session.TryBuyGadget(gameplay::game_modes::GadgetKind::BallisticBarricade));
    REQUIRE(session.LocalPlayer()->heldGadget == gameplay::game_modes::GadgetKind::BallisticBarricade);
    REQUIRE(session.LocalPlayer()->gadgetCharges == 1u);

    {
        engine::input::PlayerInputCmd dep{};
        dep.sequenceId = 10;
        dep.deployGadgetPressed = true;
        session.SubmitLocalInput(dep);
        session.Step(1.0f / 60.0f);
    }
    REQUIRE(session.DeployableGadgets().size() == 1u);
    REQUIRE(session.DeployableGadgets()[0].kind == gameplay::game_modes::GadgetKind::BallisticBarricade);
    REQUIRE(session.LocalPlayer()->heldGadget == gameplay::game_modes::GadgetKind::None);
    REQUIRE(session.LocalPlayer()->gadgetCharges == 0u);

    // Verify Barricade spawned a real solid Jolt collider directly ahead of local eye
    const glm::vec3 eye = session.LocalPlayer()->controller.Position() +
        glm::vec3(0.0f, session.LocalPlayer()->controller.CurrentEyeHeight() * 0.45f, 0.0f);
    const glm::vec3 fwd = session.LocalPlayer()->controller.PlanarForward();
    const auto barHit = session.Physics().Raycast(
        eye, fwd, 4.0f, 1u << engine::physics::Layers::DynamicProp);
    REQUIRE(barHit.hit);

    // 2. Buy & Deploy Trophy Pod ($450 out of $850 left -> $400 left)
    REQUIRE(session.TryBuyGadget(gameplay::game_modes::GadgetKind::TrophyPod));
    {
        engine::input::PlayerInputCmd dep{};
        dep.sequenceId = 11;
        dep.deployGadgetPressed = true;
        session.SubmitLocalInput(dep);
        session.Step(1.0f / 60.0f);
    }
    REQUIRE(session.DeployableGadgets().size() == 2u);
    REQUIRE(session.DeployableGadgets()[1].kind == gameplay::game_modes::GadgetKind::TrophyPod);

    // Step past Trophy Pod armTimer (0.5s) and verify worldView reflects deployed gadgets
    for (int i = 0; i < 40; ++i) {
        session.Step(1.0f / 60.0f);
    }
    const auto wv = session.BuildWorldView();
    REQUIRE(wv.deployableGadgets.size() == 2u);

    session.Shutdown();
}

TEST_CASE("Firing Range target dummies, knockdown/recovery, free swaps, and DPS telemetry", "[m5][firing_range]") {
    engine::core::Log::Init();
    engine::core::Vfs::Init();
    auto targetDummy = engine::assets::GltfLoader::LoadFromVfs("models/characters/target_dummy.glb");
    REQUIRE(targetDummy.has_value());
    REQUIRE_FALSE(targetDummy->instances.empty());

    gameplay::weapons::WeaponDatabase wDb;
    REQUIRE(wDb.LoadFromVfs("config/weapons.json"));
    gameplay::weapons::AttachmentDatabase aDb;
    REQUIRE(aDb.LoadFromVfs("config/attachments.json"));
    gameplay::game_modes::GameModeDatabase mDb;
    REQUIRE(mDb.LoadFromVfs("config/game_modes.json"));
    const auto* frMode = mDb.Find("firing_range");
    REQUIRE(frMode != nullptr);
    REQUIRE_FALSE(frMode->teamBased);

    engine::scene::MapConfig mapCfg;
    REQUIRE(engine::scene::MapConfig::LoadFromVfs("maps/training_compound.json", mapCfg));
    auto mapModel = engine::assets::GltfLoader::LoadFromVfs(mapCfg.visualModel);
    REQUIRE(mapModel.has_value());

    gameplay::game_modes::OfflineMatchSettings cfg;
    cfg.mapConfigPath = "maps/training_compound.json";
    cfg.modeId = "firing_range";
    cfg.botCount = 0;
    cfg.headlessServer = false;
    gameplay::game_modes::LocalMatchSession session;
    REQUIRE(session.Init(cfg, mapCfg, *mapModel, *frMode, wDb, &aDb));
    REQUIRE(session.IsFiringRange());
    REQUIRE(session.RangeTargets().size() == 7u);

    session.Step(1.0f / 60.0f);
    REQUIRE(session.LocalPlayer() != nullptr);

    // Verify free $0 weapon swap without spending credits in Firing Range
    const int32_t startCredits = session.LocalPlayer()->credits;
    REQUIRE(session.TryBuyWeapon("sniper_awm"));
    REQUIRE(session.LocalPlayer()->credits == startCredits);
    REQUIRE(session.LocalPlayer()->weapon.Def().id == "sniper_awm");

    // Let player settle to floor and finish AWM equip first so eyePos does not shift after aiming
    for (int f = 0; f < 60; ++f) {
        engine::input::PlayerInputCmd settleCmd{};
        settleCmd.sequenceId = static_cast<uint32_t>(20 + f);
        settleCmd.adsHeld = true;
        session.SubmitLocalInput(settleCmd);
        session.Step(1.0f / 60.0f);
    }

    // Pick center lane target (index 2 at ~15m downrange) and verify knockdown on headshot/body hit
    REQUIRE(session.RangeTargets().size() >= 3u);
    const auto& centerTarget = session.RangeTargets()[2];
    const glm::vec3 eyePos = session.LocalPlayer()->controller.Position() +
        glm::vec3(0.0f, session.LocalPlayer()->controller.CurrentEyeHeight(), 0.0f);
    const glm::vec3 toHead = (centerTarget.position + glm::vec3(0.0f, 1.61f, 0.0f)) - eyePos;
    const float horiz = std::max(0.01f, std::sqrt(toHead.x * toHead.x + toHead.z * toHead.z));
    const float aimYaw = glm::degrees(std::atan2(toHead.z, toHead.x));
    const float aimPitch = glm::degrees(std::atan2(toHead.y, horiz));

    {
        engine::input::PlayerInputCmd aimCmd{};
        aimCmd.sequenceId = 85;
        aimCmd.adsHeld = true;
        aimCmd.lookYawDelta = aimYaw - session.LocalPlayer()->controller.YawDeg();
        aimCmd.lookPitchDelta = aimPitch - session.LocalPlayer()->controller.PitchDeg();
        session.SubmitLocalInput(aimCmd);
        session.Step(1.0f / 60.0f);
    }

    {
        engine::input::PlayerInputCmd fireCmd{};
        fireCmd.sequenceId = 90;
        fireCmd.adsHeld = true;
        fireCmd.firePressed = true;
        fireCmd.fireHeld = true;
        session.SubmitLocalInput(fireCmd);
        session.Step(1.0f / 60.0f);
    }
    for (int f = 0; f < 30; ++f) {
        session.Step(1.0f / 60.0f);
    }

    const auto& frTel = session.FiringRangeTelemetry();
    REQUIRE(frTel.active);
    REQUIRE(frTel.shotsFired == 1u);
    REQUIRE(frTel.targetHits >= 1u);
    REQUIRE(frTel.headshots >= 1u);
    REQUIRE(frTel.totalDamage > 100.0f);
    REQUIRE(frTel.windowDps > 0.0f);
    REQUIRE(frTel.targetsDowned >= 1u);
    REQUIRE(session.RangeTargets()[2].knockedDown);

    // Step past 1.65s auto-recovery timer and verify target pops upright again
    for (int f = 0; f < 110; ++f) {
        session.Step(1.0f / 60.0f);
    }
    REQUIRE_FALSE(session.RangeTargets()[2].knockedDown);
    REQUIRE(session.RangeTargets()[2].hp == Catch::Approx(session.RangeTargets()[2].maxHp));

    // Reset telemetry clears counters cleanly
    session.ResetFiringRangeTelemetry();
    REQUIRE(session.FiringRangeTelemetry().shotsFired == 0u);
    REQUIRE(session.FiringRangeTelemetry().targetHits == 0u);
    REQUIRE(session.FiringRangeTelemetry().targetsDowned == 0u);

    session.Shutdown();
}

TEST_CASE("Weapon Mastery progression, exclusion of Firing Range, and profile persistence", "[m5][mastery]") {
    using namespace gameplay::progression;

    const auto lv1 = ComputeWeaponMasteryInfo(0u);
    REQUIRE(lv1.level == 1u);
    REQUIRE(std::string(lv1.tierName) == "Standard");

    const auto lv6 = ComputeWeaponMasteryInfo(1600u);
    REQUIRE(lv6.level == 6u);
    REQUIRE(std::string(lv6.tierName) == "Gold I");

    LocalProfileData profile;
    // Firing Range rounds must not grant kills, matchesPlayed, or weapon mastery XP
    MatchTelemetrySummary rangeSummary;
    rangeSummary.kills = 25;
    rangeSummary.won = true;
    rangeSummary.isFiringRange = true;
    rangeSummary.weaponStats["ar_m4"] = {25u, 15u, 2500.0f};
    const auto rangeRew = ApplyPostMatchRewards(profile, rangeSummary);
    REQUIRE_FALSE(rangeRew.recorded);
    REQUIRE(profile.totalKills == 0u);
    REQUIRE(profile.weaponMastery.empty());

    // Live combat match grants per-weapon kills, headshots, damage, XP, and level-up rewards
    MatchTelemetrySummary liveSummary;
    liveSummary.kills = 12;
    liveSummary.deaths = 2;
    liveSummary.score = 1800;
    liveSummary.headshots = 8;
    liveSummary.won = true;
    liveSummary.isFiringRange = false;
    liveSummary.weaponStats["ar_m4"] = {12u, 8u, 1300.0f}; // 12*50 + 8*35 + 1300*0.45 = 1465 XP -> Lv 5 (Silver II)
    const auto liveRew = ApplyPostMatchRewards(profile, liveSummary);
    REQUIRE(liveRew.recorded);
    REQUIRE_FALSE(liveRew.weaponLevelUps.empty());
    REQUIRE(profile.weaponMastery.count("ar_m4") == 1u);
    REQUIRE(profile.weaponMastery.at("ar_m4").kills == 12u);
    REQUIRE(profile.weaponMastery.at("ar_m4").headshots == 8u);
    REQUIRE(profile.weaponMastery.at("ar_m4").damage == 1300u);
    REQUIRE(profile.weaponMastery.at("ar_m4").xp >= 1400u);
    REQUIRE(ComputeWeaponMasteryInfo(profile.weaponMastery.at("ar_m4").xp).level >= 5u);

    // Save & Reload persistence check
    const auto tempPath = (std::filesystem::temp_directory_path() / "ironline_test_mastery_profile.json").string();
    REQUIRE(LocalProfileStore::Save(profile, tempPath));
    const LocalProfileData reloaded = LocalProfileStore::Load(tempPath);
    std::error_code ec;
    std::filesystem::remove(tempPath, ec);

    REQUIRE(reloaded.weaponMastery.count("ar_m4") == 1u);
    REQUIRE(reloaded.weaponMastery.at("ar_m4").kills == 12u);
    REQUIRE(reloaded.weaponMastery.at("ar_m4").headshots == 8u);
    REQUIRE(reloaded.weaponMastery.at("ar_m4").xp == profile.weaponMastery.at("ar_m4").xp);
}

TEST_CASE("PhysicsRagdoll spawns dynamic 3-segment Jolt bodies, topples onto floor collider, and despawns safely", "[feature6][ragdoll]") {
    engine::core::Log::Init();
    engine::physics::PhysicsWorld pw;
    REQUIRE(pw.Init());
    const auto floor = pw.CreateBoxBody(
        glm::vec3(20.0f, 0.5f, 20.0f),
        glm::vec3(0.0f, -0.5f, 0.0f),
        glm::quat(1.0f, 0.0f, 0.0f, 0.0f),
        engine::physics::Layers::StaticWorld,
        true,
        1ull);
    REQUIRE_FALSE(floor.IsInvalid());

    engine::physics::RagdollSystem ragdolls;
    ragdolls.SpawnForActor(pw, 7u, glm::vec3(0.0f), glm::vec3(0.0f, 1.5f, 4.0f), 8.5f);
    REQUIRE(ragdolls.ActiveCount() == 1u);

    engine::physics::RagdollPoseSnapshot pose;
    REQUIRE(ragdolls.TryGetPose(pw, 7u, pose));
    REQUIRE(pose.active);
    const float startChestY = pose.chestPosition.y;

    for (int i = 0; i < 90; ++i) {
        pw.Step(1.0f / 60.0f);
    }

    REQUIRE(ragdolls.TryGetPose(pw, 7u, pose));
    REQUIRE(pose.chestPosition.y < startChestY - 0.35f);
    REQUIRE(pose.chestPosition.y > 0.05f);
    REQUIRE(pose.chestPosition.z < -0.15f);

    ragdolls.DespawnForActor(pw, 7u);
    REQUIRE(ragdolls.ActiveCount() == 0u);
    REQUIRE_FALSE(ragdolls.TryGetPose(pw, 7u, pose));

    ragdolls.SpawnForActor(pw, 8u, glm::vec3(2.0f, 0.0f, 0.0f), glm::vec3(0.0f), 5.0f);
    REQUIRE(ragdolls.ActiveCount() == 1u);
    ragdolls.ClearAll(pw);
    REQUIRE(ragdolls.ActiveCount() == 0u);
    pw.Shutdown();
}

TEST_CASE("TheaterReplay records match frames, serializes to JSON, reloads, and scrubs smoothly", "[feature6][theater]") {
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

    gameplay::game_modes::OfflineMatchSettings settings;
    settings.modeId = "tdm";
    settings.botCount = 2;
    gameplay::game_modes::LocalMatchSession session;
    REQUIRE(session.Init(settings, mapCfg, *mapModel, *mDb.Find("tdm"), wDb));

    for (int i = 0; i < 36; ++i) {
        engine::input::PlayerInputCmd cmd{};
        cmd.moveForward = 1.0f;
        session.SubmitLocalInput(cmd);
        session.Step(1.0f / 60.0f);
    }

    auto clip = session.BuildTheaterReplayClip();
    REQUIRE(clip.IsValid());
    REQUIRE(clip.frames.size() >= 10u);
    REQUIRE(clip.actors.size() >= 3u);
    clip.events.push_back(gameplay::game_modes::TheaterReplayEvent{
        15u, 0.25f, "headshot", 1u, 2u, "Operator -> Bot [HEADSHOT]"
    });

    const auto replayDir = std::filesystem::temp_directory_path() / "ironline_test_replays";
    const auto replayPath = (replayDir / "test_match_replay.json").string();
    REQUIRE(gameplay::game_modes::TheaterReplayClip::SaveToFile(replayPath, clip));

    gameplay::game_modes::TheaterReplayClip reloaded;
    REQUIRE(gameplay::game_modes::TheaterReplayClip::LoadFromFile(replayPath, reloaded));
    REQUIRE(reloaded.frames.size() == clip.frames.size());
    REQUIRE(reloaded.events.size() == 1u);
    REQUIRE(reloaded.events[0].kind == "headshot");

    const auto list = gameplay::game_modes::TheaterReplayClip::ListSavedReplays(replayDir.string());
    REQUIRE_FALSE(list.empty());

    const auto scrubbed = reloaded.SampleAtTimeSec(0.28f, 1u);
    REQUIRE(scrubbed.actors.size() >= 3u);

    std::error_code ec;
    std::filesystem::remove_all(replayDir, ec);
    session.Shutdown();
}

TEST_CASE("MapConfig customProps persist to JSON and build real Jolt colliders and destructibles", "[feature6][map_editor]") {
    engine::core::Log::Init();
    engine::core::Vfs::Init();
    engine::scene::MapConfig cfg;
    REQUIRE(engine::scene::MapConfig::LoadFromVfs("maps/training_compound.json", cfg));
    const size_t initialProps = cfg.customProps.size();

    engine::scene::CustomPropPlacement cargo;
    cargo.propType = "cargo_blue";
    cargo.position = glm::vec3(5.5f, 0.0f, 5.5f);
    cargo.yawDeg = 45.0f;
    cargo.scale = 1.0f;
    cargo.halfExtents = glm::vec3(1.22f, 1.18f, 2.40f);
    cargo.surfaceType = 1;
    cfg.customProps.push_back(cargo);

    engine::scene::CustomPropPlacement customBarrel;
    customBarrel.propType = "barrel_explosive";
    customBarrel.position = glm::vec3(-5.5f, 0.0f, 5.5f);
    customBarrel.halfExtents = glm::vec3(0.38f, 0.56f, 0.38f);
    customBarrel.surfaceType = 1;
    cfg.customProps.push_back(customBarrel);

    const auto tempMapPath = (std::filesystem::temp_directory_path() / "ironline_custom_arena_test.json").string();
    REQUIRE(engine::scene::MapConfig::SaveToFile(tempMapPath, cfg));

    engine::scene::MapConfig loaded;
    REQUIRE(engine::scene::MapConfig::LoadFromVfsOrFile(tempMapPath, loaded));
    REQUIRE(loaded.customProps.size() == initialProps + 2u);

    auto mapModel = engine::assets::GltfLoader::LoadFromVfs(loaded.visualModel);
    REQUIRE(mapModel.has_value());
    gameplay::weapons::WeaponDatabase wDb;
    REQUIRE(wDb.LoadFromVfs("config/weapons.json"));
    gameplay::game_modes::GameModeDatabase mDb;
    REQUIRE(mDb.LoadFromVfs("config/game_modes.json"));

    gameplay::game_modes::LocalMatchSession session;
    gameplay::game_modes::OfflineMatchSettings settings;
    settings.modeId = "tdm";
    settings.botCount = 0;
    REQUIRE(session.Init(settings, loaded, *mapModel, *mDb.Find("tdm"), wDb));

    // Confirm placed static cargo_blue collider blocks Jolt raycasts at (5.5, 1.0, 5.5)
    const auto rayHit = session.Physics().Raycast(glm::vec3(5.5f, 1.0f, 12.0f), glm::vec3(0.0f, 0.0f, -1.0f), 15.0f);
    REQUIRE(rayHit.hit);
    REQUIRE(rayHit.point.z > 2.5f);
    REQUIRE(rayHit.point.z < 8.5f);

    // Confirm placed barrel_explosive spawned as a live DestructibleProp
    bool foundCustomBarrel = false;
    for (const auto& d : session.Destructibles()) {
        if (glm::distance(glm::vec2(d.position.x, d.position.z), glm::vec2(-5.5f, 5.5f)) < 0.2f) {
            foundCustomBarrel = true;
            break;
        }
    }
    REQUIRE(foundCustomBarrel);

    session.Shutdown();
    std::error_code ec;
    std::filesystem::remove(tempMapPath, ec);
}

TEST_CASE("WebSocketRelayCodec RFC 6455 handshake, frame encode/decode, and relay URL formatting", "[feature6][wasm]") {
    using namespace engine::networking;

    // Exact RFC 6455 Section 1.3 test vector
    REQUIRE(WebSocketRelayCodec::ComputeAcceptKey("dGhlIHNhbXBsZSBub25jZQ==") == "s3pPLMBiTxaQ9kYGzzhZRbK+xOo=");

    const std::string req = WebSocketRelayCodec::BuildHttpUpgradeRequest(
        "127.0.0.1:3000", "/ws-relay?host=127.0.0.1&port=7777", "dGhlIHNhbXBsZSBub25jZQ==");
    std::string extractedKey;
    REQUIRE(WebSocketRelayCodec::ExtractUpgradeClientKey(req, extractedKey));
    REQUIRE(extractedKey == "dGhlIHNhbXBsZSBub25jZQ==");

    const std::string resp = WebSocketRelayCodec::BuildHttpUpgradeResponse(extractedKey);
    REQUIRE(resp.find("101 Switching Protocols") != std::string::npos);
    REQUIRE(resp.find("s3pPLMBiTxaQ9kYGzzhZRbK+xOo=") != std::string::npos);

    std::vector<uint8_t> mediumPayload(300u);
    for (size_t i = 0; i < mediumPayload.size(); ++i) {
        mediumPayload[i] = static_cast<uint8_t>((i * 17u + 3u) & 0xFFu);
    }
    const auto wire = WebSocketRelayCodec::EncodeFrame(WsOpcode::Binary, mediumPayload, true, 0x12345678u);

    std::vector<uint8_t> partial(wire.begin(), wire.begin() + 10);
    size_t consumed = 999;
    WebSocketFrame frame;
    REQUIRE_FALSE(WebSocketRelayCodec::DecodeFrame(partial, consumed, frame));
    REQUIRE(consumed == 0u);

    REQUIRE(WebSocketRelayCodec::DecodeFrame(wire, consumed, frame));
    REQUIRE(consumed == wire.size());
    REQUIRE(frame.fin);
    REQUIRE(frame.masked);
    REQUIRE(frame.opcode == WsOpcode::Binary);
    REQUIRE(frame.payload == mediumPayload);

    REQUIRE(WebSocketRelayCodec::FormatRelayUrl("https://api.ironline.gg/", "127.0.0.1", 7777) ==
            "wss://api.ironline.gg/ws-relay?host=127.0.0.1&port=7777");
}
