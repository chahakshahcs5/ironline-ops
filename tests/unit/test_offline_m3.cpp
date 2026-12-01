#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include "engine/assets/GltfLoader.hpp"
#include "engine/core/Log.hpp"
#include "engine/core/Vfs.hpp"
#include "engine/scene/MapConfig.hpp"
#include "gameplay/ai/BotBrain.hpp"
#include "gameplay/ai/NavMesh.hpp"
#include "gameplay/combat/CombatSystem.hpp"
#include "gameplay/game_modes/GameModeConfig.hpp"
#include "gameplay/game_modes/LocalMatchSession.hpp"
#include "gameplay/progression/LocalProfile.hpp"
#include "gameplay/weapons/WeaponConfig.hpp"

#include <filesystem>

using Catch::Approx;

TEST_CASE("MapConfig and Recast NavMesh build and pathfind across training_compound", "[scene][ai][navmesh]") {
    engine::core::Log::Init();
    engine::core::Vfs::Init();

    engine::scene::MapConfig mapCfg;
    REQUIRE(engine::scene::MapConfig::LoadFromVfs("maps/training_compound.json", mapCfg));
    REQUIRE(mapCfg.spawnPoints.size() >= 4);

    auto mapModel = engine::assets::GltfLoader::LoadFromVfs(mapCfg.visualModel);
    REQUIRE(mapModel.has_value());

    gameplay::ai::NavMesh nav;
    REQUIRE(nav.BuildFromModel(*mapModel, mapCfg.navmesh));
    REQUIRE(nav.IsBuilt());

    std::vector<glm::vec3> path;
    // Path from Blue spawn side (+Z) to Red spawn side (-Z) around central pillar/cover
    REQUIRE(nav.FindPath(glm::vec3(0.0f, 0.2f, 15.5f), glm::vec3(0.0f, 0.2f, -15.5f), path));
    REQUIRE(path.size() >= 2);
}

TEST_CASE("CombatSystem applies armor absorption, headshots, friendly-fire rules, and kill feed", "[combat]") {
    gameplay::combat::CombatSystem combat;
    gameplay::combat::HealthArmorState target;
    target.actorId = 2;
    target.teamId = 1;
    target.displayName = "RedBot-1";
    target.health = 100.0f;
    target.armor = 50.0f;
    target.alive = true;

    // Friendly fire ignored
    const auto ff = combat.ApplyDamage(target, 3, 1, "RedBot-2", "M4", 40.0f, gameplay::combat::HitZone::Torso, glm::vec3(0.0f));
    REQUIRE_FALSE(ff.applied);
    REQUIRE(target.health == Approx(100.0f));

    // Enemy torso shot: 45% absorbed by armor
    const auto bodyHit = combat.ApplyDamage(target, 1, 0, "Operator", "M4", 40.0f, gameplay::combat::HitZone::Torso, glm::vec3(0.0f));
    REQUIRE(bodyHit.applied);
    REQUIRE(bodyHit.finalArmorDamage == Approx(18.0f));
    REQUIRE(bodyHit.finalHealthDamage == Approx(22.0f));
    REQUIRE(target.health == Approx(78.0f));
    REQUIRE(target.armor == Approx(32.0f));

    // Lethal headshot
    const auto hs = combat.ApplyDamage(target, 1, 0, "Operator", "AWM", 150.0f, gameplay::combat::HitZone::Head, glm::vec3(0.0f));
    REQUIRE(hs.killed);
    REQUIRE_FALSE(target.alive);
    REQUIRE(combat.KillFeed().size() == 1);
    REQUIRE(combat.KillFeed()[0].headshot);
    REQUIRE(combat.KillFeed()[0].killerName == "Operator");
}

TEST_CASE("BotBrain difficulty scales perception/reaction and drives patrol/combat", "[ai][bots]") {
    gameplay::ai::BotBrain easy(gameplay::ai::BotDifficulty::Easy, 1);
    gameplay::ai::BotBrain expert(gameplay::ai::BotDifficulty::Expert, 2);

    REQUIRE(easy.Profile().reactionTimeSec > expert.Profile().reactionTimeSec);
    REQUIRE(expert.Profile().aimSpeedDegPerSec > easy.Profile().aimSpeedDegPerSec);
    REQUIRE(expert.Profile().visionRangeMeters > easy.Profile().visionRangeMeters);

    gameplay::ai::BotSelfState self;
    self.actorId = 2;
    self.teamId = 1;
    self.position = glm::vec3(0.0f, 0.0f, -10.0f);
    self.eyePosition = glm::vec3(0.0f, 1.6f, -10.0f);
    self.currentYawDeg = 90.0f; // Looking +Z

    std::vector<gameplay::ai::PerceivedTarget> targets{
        gameplay::ai::PerceivedTarget{1, 0, glm::vec3(0.0f, 0.0f, 0.0f), glm::vec3(0.0f, 1.6f, 0.0f), false}
    };
    std::vector<glm::vec3> waypoints{glm::vec3(5.0f, 0.0f, 0.0f)};

    // Step past Expert's short reaction time
    engine::input::PlayerInputCmd cmd{};
    for (int i = 0; i < 20; ++i) {
        cmd = expert.Think(self, targets, waypoints, nullptr, nullptr, 1.0f / 60.0f);
    }
    REQUIRE(expert.HasVisibleEnemy());
    REQUIRE(expert.TargetActorId() == 1);
    REQUIRE(cmd.fireHeld);
}

TEST_CASE("LocalMatchSession runs TDM offline match with bots via IGameAuthority", "[game_modes][offline]") {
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
    const auto* tdm = mDb.Find("tdm");
    REQUIRE(tdm != nullptr);

    gameplay::game_modes::OfflineMatchSettings settings;
    settings.modeId = "tdm";
    settings.botCount = 3;
    settings.botDifficulty = gameplay::ai::BotDifficulty::Normal;

    gameplay::game_modes::LocalMatchSession session;
    REQUIRE(session.IsLocalAuthority());
    REQUIRE(session.Init(settings, mapCfg, *mapModel, *tdm, wDb));

    engine::input::PlayerInputCmd moveCmd{};
    moveCmd.moveForward = 1.0f;
    session.SubmitLocalInput(moveCmd);

    for (int i = 0; i < 30; ++i) {
        session.Step(1.0f / 60.0f);
    }

    const auto snap = session.BuildSnapshot();
    REQUIRE(snap.actors.size() == 4); // 1 player + 3 bots
    REQUIRE(snap.phase == gameplay::game_modes::MatchPhase::InProgress);
    REQUIRE(snap.remainingTimeSeconds < tdm->durationSeconds);

    session.Shutdown();
}

TEST_CASE("LocalProfileStore persists offline progression marked non-competitive", "[progression]") {
    const std::string tempPath = (std::filesystem::temp_directory_path() / "fps_test_profile.json").string();
    std::error_code ec;
    std::filesystem::remove(tempPath, ec);

    gameplay::progression::LocalProfileData prof;
    prof.playerName = "Tester";
    prof.preferredModeId = "ffa";
    gameplay::progression::LocalProfileStore::AwardMatchStats(prof, 8, 2, true);
    REQUIRE_FALSE(prof.trustedCompetitive);
    REQUIRE(prof.offlineXp == 1150);
    REQUIRE(prof.level == 2);
    REQUIRE(gameplay::progression::LocalProfileStore::Save(prof, tempPath));

    const auto loaded = gameplay::progression::LocalProfileStore::Load(tempPath);
    REQUIRE(loaded.playerName == "Tester");
    REQUIRE(loaded.preferredModeId == "ffa");
    REQUIRE(loaded.totalKills == 8);
    REQUIRE(loaded.wins == 1);
    REQUIRE_FALSE(loaded.trustedCompetitive);

    std::filesystem::remove(tempPath, ec);
}
