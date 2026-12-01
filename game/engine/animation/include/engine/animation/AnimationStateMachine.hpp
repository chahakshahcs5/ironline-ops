#pragma once

#include <cstdint>
#include <string>
#include <vector>
#include <glm/glm.hpp>

namespace engine::animation {

enum class LocomotionState : uint8_t {
    Idle = 0,
    Walk,
    Run,
    Sprint,
    CrouchIdle,
    CrouchWalk,
    Jump,
    Fall,
    Slide
};

enum class UpperBodyAction : uint8_t {
    None = 0,
    Aiming,
    Firing,
    Reloading,
    Equipping
};

struct AnimationInputs {
    float planarSpeed = 0.0f;
    float verticalSpeed = 0.0f;
    float moveForward = 0.0f;
    float moveRight = 0.0f;
    bool isGrounded = true;
    bool isCrouching = false;
    bool isSprinting = false;
    bool isSliding = false;
    bool isAds = false;
    bool isFiring = false;
    bool isReloading = false;
    float aimPitchDeg = 0.0f;
    float aimYawOffsetDeg = 0.0f;
};

struct PoseSummary {
    LocomotionState currentLocomotion = LocomotionState::Idle;
    LocomotionState previousLocomotion = LocomotionState::Idle;
    float locomotionBlendAlpha = 1.0f; // 0 = previous, 1 = current
    float locomotionTimeSec = 0.0f;

    UpperBodyAction upperAction = UpperBodyAction::None;
    float upperActionTimeSec = 0.0f;
    float upperLayerWeight = 0.0f; // [0, 1] upper body override blend

    float aimPitchNorm = 0.0f; // [-1, 1] for aim offset blendspace
    float stridePhase = 0.0f;  // [0, 1) procedural/sync phase
};

/// Gameplay-driven animation state machine with crossfade blending,
/// upper/lower body layering, and ozz-animation runtime integration hooks.
class AnimationStateMachine {
public:
    void SetTransitionDuration(float seconds) { m_transitionDuration = seconds; }

    void Update(const AnimationInputs& inputs, float dt);

    [[nodiscard]] const PoseSummary& CurrentPose() const { return m_pose; }
    [[nodiscard]] static const char* LocomotionName(LocomotionState state);
    [[nodiscard]] static const char* UpperActionName(UpperBodyAction action);
    [[nodiscard]] static bool IsOzzRuntimeLinked();

private:
    LocomotionState SelectLocomotionState(const AnimationInputs& in) const;
    UpperBodyAction SelectUpperAction(const AnimationInputs& in) const;

    PoseSummary m_pose{};
    float m_transitionDuration = 0.14f;
};

} // namespace engine::animation
