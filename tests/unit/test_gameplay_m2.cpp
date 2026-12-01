#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include "engine/animation/AnimationStateMachine.hpp"
#include "engine/core/Log.hpp"
#include "engine/core/Vfs.hpp"
#include "engine/ecs/SimulationClock.hpp"
#include "engine/ecs/World.hpp"
#include "engine/input/InputActions.hpp"
#include "engine/physics/PhysicsLayers.hpp"
#include "engine/physics/PhysicsWorld.hpp"
#include "gameplay/player/CharacterConfig.hpp"
#include "gameplay/player/CharacterController.hpp"
#include "gameplay/player/PlayerCameraRig.hpp"
#include "gameplay/weapons/WeaponConfig.hpp"
#include "gameplay/weapons/WeaponInstance.hpp"

using Catch::Approx;

TEST_CASE("SimulationClock accumulates and steps deterministically", "[ecs][clock]") {
    engine::ecs::SimulationClock clock(1.0f / 60.0f, 4);
    clock.Accumulate(0.05f); // 3 steps (3 / 60 = 0.05)

    int steps = 0;
    while (clock.ConsumeStep()) {
        ++steps;
    }
    REQUIRE(steps == 3);
    REQUIRE(clock.TickIndex() == 3);
    REQUIRE(clock.Alpha() >= 0.0f);
    REQUIRE(clock.Alpha() <= 1.0f);
}

TEST_CASE("CharacterController lands, walks, sprints, crouches, and slides on Jolt floor", "[physics][player]") {
    engine::core::Log::Init();

    engine::physics::PhysicsWorld physics;
    REQUIRE(physics.Init());

    // Static floor at y = 0 (top surface at y = 0)
    physics.CreateBoxBody(
        glm::vec3(50.0f, 0.5f, 50.0f),
        glm::vec3(0.0f, -0.5f, 0.0f),
        glm::quat(1.0f, 0.0f, 0.0f, 0.0f),
        engine::physics::Layers::StaticWorld,
        true);

    gameplay::player::CharacterController character;
    REQUIRE(character.Init(physics, glm::vec3(0.0f, 0.5f, 0.0f)));

    const float fixedDt = 1.0f / 60.0f;
    engine::input::PlayerInputCmd idleCmd{};

    // Settle onto floor
    for (int i = 0; i < 40; ++i) {
        character.Step(physics, idleCmd, fixedDt);
        physics.Step(fixedDt);
    }
    REQUIRE(character.IsGrounded());
    REQUIRE(character.Position().y == Approx(0.0f).margin(0.05f));

    // Sprint forward and verify stamina drain + speed increase
    engine::input::PlayerInputCmd sprintCmd{};
    sprintCmd.moveForward = 1.0f;
    sprintCmd.sprintHeld = true;

    const float startStamina = character.Stamina();
    for (int i = 0; i < 30; ++i) {
        character.Step(physics, sprintCmd, fixedDt);
        physics.Step(fixedDt);
    }
    REQUIRE(character.IsSprinting());
    REQUIRE(character.PlanarSpeed() > character.Config().walkSpeed);
    REQUIRE(character.Stamina() < startStamina);

    // Trigger slide from sprint + crouch
    engine::input::PlayerInputCmd slideCmd = sprintCmd;
    slideCmd.crouchHeld = true;
    const auto slideEvents = character.Step(physics, slideCmd, fixedDt);
    physics.Step(fixedDt);
    REQUIRE(slideEvents.startedSlide);
    REQUIRE(character.IsSliding());
    REQUIRE(character.IsCrouching());

    character.Shutdown();
    physics.Shutdown();
}

TEST_CASE("PlayerCameraRig switches FPS/TPS and pulls back before walls", "[player][camera]") {
    engine::core::Log::Init();

    engine::physics::PhysicsWorld physics;
    REQUIRE(physics.Init());

    // Floor + wall behind player (+Z side since yaw=-90 faces -Z)
    physics.CreateBoxBody(
        glm::vec3(20.0f, 0.5f, 20.0f),
        glm::vec3(0.0f, -0.5f, 0.0f),
        glm::quat(1.0f, 0.0f, 0.0f, 0.0f),
        engine::physics::Layers::StaticWorld,
        true);
    physics.CreateBoxBody(
        glm::vec3(5.0f, 3.0f, 0.25f),
        glm::vec3(0.0f, 1.5f, 1.25f),
        glm::quat(1.0f, 0.0f, 0.0f, 0.0f),
        engine::physics::Layers::StaticWorld,
        true);

    gameplay::player::CharacterController character;
    REQUIRE(character.Init(physics, glm::vec3(0.0f, 0.0f, 0.0f)));

    gameplay::player::PlayerCameraRig rig;
    rig.SetPerspective(gameplay::player::CameraPerspective::FirstPerson);
    rig.Update(character, &physics, false, 0.1f);
    const glm::vec3 fpsPos = rig.RenderCamera().Position();
    REQUIRE(fpsPos.z == Approx(0.0f).margin(0.05f));

    rig.ToggleFpsTps();
    REQUIRE(rig.Perspective() == gameplay::player::CameraPerspective::ThirdPerson);
    for (int i = 0; i < 30; ++i) {
        rig.Update(character, &physics, false, 1.0f / 60.0f);
    }
    // Wall is at z = 1.0 (center 1.25, halfExtent 0.25), so TPS camera must stay in front of z = 1.0
    REQUIRE(rig.RenderCamera().Position().z < 1.05f);

    character.Shutdown();
    physics.Shutdown();
}

TEST_CASE("WeaponDatabase and WeaponInstance handle firing, spread, reload, and falloff", "[weapons]") {
    engine::core::Log::Init();
    engine::core::Vfs::Init();

    gameplay::weapons::WeaponDatabase db;
    REQUIRE(db.LoadFromVfs("config/weapons.json"));
    const auto* m4 = db.Find("ar_m4");
    REQUIRE(m4 != nullptr);
    REQUIRE(m4->magazineSize == 30);

    // Damage falloff check
    REQUIRE(m4->ComputeDamageAtDistance(10.0f, 1.0f) == Approx(m4->baseDamage));
    REQUIRE(m4->ComputeDamageAtDistance(10.0f, m4->headshotMultiplier) == Approx(m4->baseDamage * 2.0f));
    REQUIRE(m4->ComputeDamageAtDistance(100.0f, 1.0f) == Approx(m4->baseDamage * m4->minDamageRatio));

    gameplay::weapons::WeaponInstance weapon;
    weapon.Initialize(*m4);
    REQUIRE(weapon.AmmoInMag() == 30);

    // Fire 1 shot
    const auto res = weapon.Step(
        true, true, false, false, 0.0f,
        glm::vec3(0.0f, 1.6f, 0.0f),
        glm::vec3(0.0f, 0.0f, -1.0f),
        42u,
        1.0f / 60.0f);
    REQUIRE(res.firedThisTick);
    REQUIRE(res.rays.size() == 1);
    REQUIRE(weapon.AmmoInMag() == 29);

    // Trigger reload and step through reload duration
    const auto reloadStart = weapon.Step(
        false, false, true, false, 0.0f,
        glm::vec3(0.0f),
        glm::vec3(0.0f, 0.0f, -1.0f),
        43u,
        1.0f / 60.0f);
    REQUIRE(reloadStart.startedReload);
    REQUIRE(weapon.IsReloading());

    bool finished = false;
    for (int i = 0; i < 150; ++i) {
        const auto s = weapon.Step(
            false, false, false, false, 0.0f,
            glm::vec3(0.0f),
            glm::vec3(0.0f, 0.0f, -1.0f),
            44u + static_cast<uint32_t>(i),
            1.0f / 60.0f);
        if (s.finishedReload) {
            finished = true;
            break;
        }
    }
    REQUIRE(finished);
    REQUIRE(weapon.AmmoInMag() == 30);
    REQUIRE(weapon.ReserveAmmo() == m4->reserveAmmoMax - 1);
}

TEST_CASE("AnimationStateMachine blends locomotion and upper-body actions", "[animation]") {
    engine::animation::AnimationStateMachine anim;
    engine::animation::AnimationInputs in;
    in.isGrounded = true;
    in.planarSpeed = 7.2f;
    in.isSprinting = true;
    in.isReloading = true;

    anim.Update(in, 0.2f);
    REQUIRE(anim.CurrentPose().currentLocomotion == engine::animation::LocomotionState::Sprint);
    REQUIRE(anim.CurrentPose().upperAction == engine::animation::UpperBodyAction::Reloading);
    REQUIRE(anim.CurrentPose().upperLayerWeight > 0.5f);
    REQUIRE(engine::animation::AnimationStateMachine::IsOzzRuntimeLinked());
}
