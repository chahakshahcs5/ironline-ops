#pragma once

#include <Jolt/Jolt.h>
#include <Jolt/Physics/Character/CharacterVirtual.h>
#include <glm/glm.hpp>

namespace engine::physics {

class PhysicsWorld;

/// Jolt CharacterVirtual wrapper providing capsule collision, stair-stepping,
/// slope limits, and standing/crouching shape switching.
class CharacterBody {
public:
    struct Settings {
        glm::vec3 spawnPosition{0.0f, 1.0f, 0.0f};
        float radius = 0.35f;
        float standingHeight = 1.80f;
        float crouchHeight = 1.15f;
        float proneHeight = 0.70f;
        float maxSlopeAngleDeg = 48.0f;
        float maxStepUpHeight = 0.38f;
        float massKg = 75.0f;
    };

    bool Init(PhysicsWorld& world, const Settings& settings);
    void Shutdown();

    void SetVelocity(const glm::vec3& vel);
    [[nodiscard]] glm::vec3 Velocity() const;

    void SetPosition(const glm::vec3& pos);
    [[nodiscard]] glm::vec3 Position() const;

    bool SetCrouching(PhysicsWorld& world, bool crouching);
    /// Lower, third capsule stance used for prone. Mutually exclusive with crouch.
    bool SetProne(PhysicsWorld& world, bool prone);
    void Update(PhysicsWorld& world, float fixedDt, float gravityY = -20.0f);

    [[nodiscard]] bool IsGrounded() const;
    [[nodiscard]] bool IsOnSteepSlope() const;
    [[nodiscard]] glm::vec3 GroundNormal() const;
    [[nodiscard]] bool IsCrouching() const { return m_isCrouching; }
    [[nodiscard]] bool IsProne() const { return m_isProne; }

private:
    bool ApplyStanceShape(PhysicsWorld& world, const JPH::Shape* targetShape);

    Settings m_settings{};
    bool m_isCrouching = false;
    bool m_isProne = false;
    JPH::Ref<JPH::Shape> m_standingShape;
    JPH::Ref<JPH::Shape> m_crouchShape;
    JPH::Ref<JPH::Shape> m_proneShape;
    JPH::Ref<JPH::CharacterVirtual> m_character;
};

} // namespace engine::physics
