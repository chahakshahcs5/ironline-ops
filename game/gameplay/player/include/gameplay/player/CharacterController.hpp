#pragma once

#include "engine/input/InputActions.hpp"
#include "engine/physics/CharacterBody.hpp"
#include "gameplay/player/CharacterConfig.hpp"

#include <glm/glm.hpp>
#include <cstdint>

namespace engine::physics {
class PhysicsWorld;
}

namespace gameplay::player {

struct CharacterSimEvents {
    bool jumped = false;
    bool landed = false;
    float landingImpactSpeed = 0.0f;
    bool footstepTriggered = false;
    bool startedSlide = false;

    // Advanced traversal events (driven by wall run / mantle / prone / slide hop).
    bool wallRunStarted = false;
    bool wallRunEnded = false;
    bool wallJumped = false;
    bool mantled = false;
    bool proneEntered = false;
    bool proneExited = false;
    bool slideHopped = false;
    uint32_t slideHopChain = 0;
};

/// Perspective-independent FPS/TPS character controller backed by Jolt CharacterVirtual.
class CharacterController {
public:
    bool Init(
        engine::physics::PhysicsWorld& world,
        const glm::vec3& spawnPos,
        const CharacterMovementConfig& config = CharacterMovementConfig{});
    void Shutdown();

    CharacterSimEvents Step(
        engine::physics::PhysicsWorld& world,
        const engine::input::PlayerInputCmd& cmd,
        float fixedDt);

    void SetPosition(const glm::vec3& pos) { m_body.SetPosition(pos); }
    void ApplyImpulse(const glm::vec3& impulse) {
        m_body.SetVelocity(m_body.Velocity() + impulse);
    }
    void SetOrientation(float yawDeg, float pitchDeg) {
        m_yawDeg = yawDeg;
        m_pitchDeg = pitchDeg;
    }

    [[nodiscard]] glm::vec3 Position() const { return m_body.Position(); }
    [[nodiscard]] glm::vec3 Velocity() const { return m_body.Velocity(); }
    [[nodiscard]] float PlanarSpeed() const;
    [[nodiscard]] float YawDeg() const { return m_yawDeg; }
    [[nodiscard]] float PitchDeg() const { return m_pitchDeg; }
    [[nodiscard]] glm::vec3 ViewForward() const;
    [[nodiscard]] glm::vec3 PlanarForward() const;
    [[nodiscard]] glm::vec3 PlanarRight() const;
    [[nodiscard]] float CurrentEyeHeight() const;

    [[nodiscard]] bool IsGrounded() const { return m_wasGrounded; }
    [[nodiscard]] bool IsCrouching() const { return m_body.IsCrouching(); }
    [[nodiscard]] bool IsProne() const { return m_body.IsProne(); }
    [[nodiscard]] bool IsWallRunning() const { return m_wallRunTimer > 0.0f; }
    [[nodiscard]] bool IsMantling() const { return m_mantleTimer > 0.0f; }
    [[nodiscard]] int8_t WallRunSide() const { return m_wallRunSide; } // -1 = left, +1 = right, 0 = none
    [[nodiscard]] uint32_t SlideHopChain() const { return m_slideHopChain; }
    [[nodiscard]] float AccuracyMultiplier() const {
        return IsProne() ? m_config.proneAccuracyMultiplier : 1.0f;
    }
    [[nodiscard]] bool IsSprinting() const { return m_isSprinting; }
    [[nodiscard]] bool IsSliding() const { return m_slideTimer > 0.0f; }
    [[nodiscard]] float Stamina() const { return m_stamina; }
    [[nodiscard]] float MaxStamina() const { return m_config.staminaMax; }
    [[nodiscard]] const CharacterMovementConfig& Config() const { return m_config; }
    void SetMovementConfig(const CharacterMovementConfig& config) { m_config = config; }
    void SetSpeedMultiplier(float mult) { m_speedMultiplier = (mult < 0.5f) ? 0.5f : ((mult > 2.0f) ? 2.0f : mult); }
    [[nodiscard]] float SpeedMultiplier() const { return m_speedMultiplier; }

private:
    CharacterMovementConfig m_config{};
    float m_speedMultiplier = 1.0f;
    engine::physics::CharacterBody m_body;

    float m_yawDeg = -90.0f;
    float m_pitchDeg = 0.0f;
    float m_stamina = 100.0f;
    float m_staminaRegenCooldown = 0.0f;

    bool m_wasGrounded = false;
    bool m_isSprinting = false;
    float m_slideTimer = 0.0f;
    float m_slideCooldownTimer = 0.0f;
    glm::vec3 m_slideDirection{0.0f, 0.0f, -1.0f};
    float m_footstepAccumMeters = 0.0f;

    // Advanced traversal state
    float m_wallRunTimer = 0.0f;
    int8_t m_wallRunSide = 0;
    glm::vec3 m_wallRunNormal{0.0f};
    float m_mantleTimer = 0.0f;
    float m_mantleCooldownTimer = 0.0f;
    uint32_t m_slideHopChain = 0;
    float m_slideHopWindowTimer = 0.0f;
    bool m_wasSlideHeld = false;
};

} // namespace gameplay::player
