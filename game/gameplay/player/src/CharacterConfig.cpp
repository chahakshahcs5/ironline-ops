#include "gameplay/player/CharacterConfig.hpp"
#include "engine/core/Log.hpp"
#include "engine/core/Vfs.hpp"

#include <nlohmann/json.hpp>

namespace gameplay::player {

CharacterMovementConfig CharacterMovementConfig::LoadFromVfs(const std::string& path) {
    CharacterMovementConfig cfg;
    std::string text;
    if (!engine::core::Vfs::ReadText(path, text)) {
        ENGINE_WARN("Using default CharacterMovementConfig ({} not found)", path);
        return cfg;
    }

    try {
        const auto j = nlohmann::json::parse(text);
        cfg.walkSpeed = j.value("walkSpeed", cfg.walkSpeed);
        cfg.sprintSpeed = j.value("sprintSpeed", cfg.sprintSpeed);
        cfg.crouchSpeed = j.value("crouchSpeed", cfg.crouchSpeed);
        cfg.adsSpeedMultiplier = j.value("adsSpeedMultiplier", cfg.adsSpeedMultiplier);
        cfg.slideInitialSpeed = j.value("slideInitialSpeed", cfg.slideInitialSpeed);
        cfg.slideDurationSec = j.value("slideDurationSec", cfg.slideDurationSec);
        cfg.slideCooldownSec = j.value("slideCooldownSec", cfg.slideCooldownSec);
        cfg.groundAccel = j.value("groundAccel", cfg.groundAccel);
        cfg.groundDecel = j.value("groundDecel", cfg.groundDecel);
        cfg.airAccel = j.value("airAccel", cfg.airAccel);
        cfg.jumpVelocity = j.value("jumpVelocity", cfg.jumpVelocity);
        cfg.gravity = j.value("gravity", cfg.gravity);
        cfg.staminaMax = j.value("staminaMax", cfg.staminaMax);
        cfg.sprintStaminaDrainPerSec = j.value("sprintStaminaDrainPerSec", cfg.sprintStaminaDrainPerSec);
        cfg.jumpStaminaCost = j.value("jumpStaminaCost", cfg.jumpStaminaCost);
        cfg.slideStaminaCost = j.value("slideStaminaCost", cfg.slideStaminaCost);
        cfg.staminaRegenPerSec = j.value("staminaRegenPerSec", cfg.staminaRegenPerSec);
        cfg.staminaRegenDelaySec = j.value("staminaRegenDelaySec", cfg.staminaRegenDelaySec);
        cfg.capsuleRadius = j.value("capsuleRadius", cfg.capsuleRadius);
        cfg.standingHeight = j.value("standingHeight", cfg.standingHeight);
        cfg.crouchHeight = j.value("crouchHeight", cfg.crouchHeight);
        cfg.proneHeight = j.value("proneHeight", cfg.proneHeight);
        cfg.eyeHeightStanding = j.value("eyeHeightStanding", cfg.eyeHeightStanding);
        cfg.eyeHeightCrouching = j.value("eyeHeightCrouching", cfg.eyeHeightCrouching);
        cfg.eyeHeightProne = j.value("eyeHeightProne", cfg.eyeHeightProne);
        cfg.maxSlopeAngleDeg = j.value("maxSlopeAngleDeg", cfg.maxSlopeAngleDeg);
        cfg.footstepStrideMeters = j.value("footstepStrideMeters", cfg.footstepStrideMeters);

        cfg.wallRunMinSpeed = j.value("wallRunMinSpeed", cfg.wallRunMinSpeed);
        cfg.wallRunMaxDurationSec = j.value("wallRunMaxDurationSec", cfg.wallRunMaxDurationSec);
        cfg.wallRunGravityScale = j.value("wallRunGravityScale", cfg.wallRunGravityScale);
        cfg.wallRunBoostSpeed = j.value("wallRunBoostSpeed", cfg.wallRunBoostSpeed);
        cfg.wallRunProbeDistance = j.value("wallRunProbeDistance", cfg.wallRunProbeDistance);
        cfg.wallRunStaminaCost = j.value("wallRunStaminaCost", cfg.wallRunStaminaCost);
        cfg.wallJumpImpulse = j.value("wallJumpImpulse", cfg.wallJumpImpulse);
        cfg.wallJumpPushImpulse = j.value("wallJumpPushImpulse", cfg.wallJumpPushImpulse);
        cfg.wallJumpForwardImpulse = j.value("wallJumpForwardImpulse", cfg.wallJumpForwardImpulse);

        cfg.mantleReach = j.value("mantleReach", cfg.mantleReach);
        cfg.mantleMaxHeight = j.value("mantleMaxHeight", cfg.mantleMaxHeight);
        cfg.mantleMinHeight = j.value("mantleMinHeight", cfg.mantleMinHeight);
        cfg.mantleDurationSec = j.value("mantleDurationSec", cfg.mantleDurationSec);
        cfg.mantleCooldownSec = j.value("mantleCooldownSec", cfg.mantleCooldownSec);
        cfg.mantleForwardImpulse = j.value("mantleForwardImpulse", cfg.mantleForwardImpulse);
        cfg.mantleUpImpulse = j.value("mantleUpImpulse", cfg.mantleUpImpulse);
        cfg.mantleStaminaCost = j.value("mantleStaminaCost", cfg.mantleStaminaCost);

        cfg.proneSpeed = j.value("proneSpeed", cfg.proneSpeed);
        cfg.proneAccel = j.value("proneAccel", cfg.proneAccel);
        cfg.proneAccuracyMultiplier = j.value("proneAccuracyMultiplier", cfg.proneAccuracyMultiplier);
        cfg.slideHopSpeedBonus = j.value("slideHopSpeedBonus", cfg.slideHopSpeedBonus);
        cfg.slideHopMaxChains = j.value("slideHopMaxChains", cfg.slideHopMaxChains);
    } catch (const std::exception& e) {
        ENGINE_ERROR("Failed parsing {}: {}; using defaults.", path, e.what());
    }
    return cfg;
}

} // namespace gameplay::player
