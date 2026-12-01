#pragma once

#include <string>

namespace gameplay::player {

struct CharacterMovementConfig {
    float walkSpeed = 4.8f;
    float sprintSpeed = 7.6f;
    float crouchSpeed = 2.7f;
    float adsSpeedMultiplier = 0.65f;
    float slideInitialSpeed = 10.5f;
    float slideDurationSec = 0.55f;
    float slideCooldownSec = 0.85f;

    float groundAccel = 48.0f;
    float groundDecel = 38.0f;
    float airAccel = 14.0f;
    float jumpVelocity = 7.8f;
    float gravity = 20.0f;

    float staminaMax = 100.0f;
    float sprintStaminaDrainPerSec = 18.0f;
    float jumpStaminaCost = 10.0f;
    float slideStaminaCost = 20.0f;
    float staminaRegenPerSec = 22.0f;
    float staminaRegenDelaySec = 0.9f;

    float capsuleRadius = 0.35f;
    float standingHeight = 1.80f;
    float crouchHeight = 1.15f;
    float proneHeight = 0.70f;
    float eyeHeightStanding = 1.62f;
    float eyeHeightCrouching = 0.98f;
    float eyeHeightProne = 0.52f;
    float maxSlopeAngleDeg = 48.0f;
    float footstepStrideMeters = 2.1f;

    // Advanced traversal: wall run / wall jump
    float wallRunMinSpeed = 5.2f;         // minimum planar speed to latch onto a wall
    float wallRunMaxDurationSec = 1.8f;   // per-latch duration
    float wallRunGravityScale = 0.18f;    // fraction of gravity applied while latched
    float wallRunBoostSpeed = 8.5f;       // minimum forward speed sustained during a run
    float wallRunProbeDistance = 0.85f;   // side raycast length from capsule center
    float wallRunStaminaCost = 12.0f;     // cost per latch
    float wallJumpImpulse = 7.4f;         // upward component of a wall jump
    float wallJumpPushImpulse = 6.2f;     // push away from the wall
    float wallJumpForwardImpulse = 4.0f;  // retained forward momentum

    // Advanced traversal: contextual mantle / vault
    float mantleReach = 1.25f;            // forward probe length
    float mantleMaxHeight = 1.35f;        // highest ledge that can be mantled
    float mantleMinHeight = 0.30f;        // ignore floor-level bumps
    float mantleDurationSec = 0.32f;      // lockout while climbing
    float mantleCooldownSec = 0.45f;
    float mantleForwardImpulse = 6.4f;
    float mantleUpImpulse = 7.0f;
    float mantleStaminaCost = 14.0f;

    // Advanced traversal: prone & slide hop
    float proneSpeed = 1.75f;
    float proneAccel = 18.0f;
    float proneAccuracyMultiplier = 0.62f; // spread multiplier while prone
    float slideHopSpeedBonus = 1.18f;      // speed retained per chained hop
    float slideHopMaxChains = 3;           // diminishing returns after this many hops

    static CharacterMovementConfig LoadFromVfs(const std::string& path = "config/movement.json");
};

} // namespace gameplay::player
