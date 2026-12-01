#include "gameplay/player/CharacterController.hpp"
#include "engine/physics/PhysicsLayers.hpp"
#include "engine/physics/PhysicsWorld.hpp"

#include <algorithm>
#include <cmath>

namespace gameplay::player {

bool CharacterController::Init(
    engine::physics::PhysicsWorld& world,
    const glm::vec3& spawnPos,
    const CharacterMovementConfig& config) {
    m_config = config;
    m_stamina = config.staminaMax;

    engine::physics::CharacterBody::Settings bs;
    bs.spawnPosition = spawnPos;
    bs.radius = config.capsuleRadius;
    bs.standingHeight = config.standingHeight;
    bs.crouchHeight = config.crouchHeight;
    bs.maxSlopeAngleDeg = config.maxSlopeAngleDeg;

    m_wasGrounded = false;
    m_isSprinting = false;
    bs.proneHeight = config.proneHeight;
    m_slideTimer = 0.0f;
    m_slideCooldownTimer = 0.0f;
    m_footstepAccumMeters = 0.0f;
    m_wallRunTimer = 0.0f;
    m_wallRunSide = 0;
    m_mantleTimer = 0.0f;
    m_mantleCooldownTimer = 0.0f;
    m_slideHopChain = 0;
    m_slideHopWindowTimer = 0.0f;
    m_wasSlideHeld = false;

    return m_body.Init(world, bs);
}

void CharacterController::Shutdown() {
    m_body.Shutdown();
}

glm::vec3 CharacterController::ViewForward() const {
    const float yawRad = glm::radians(m_yawDeg);
    const float pitchRad = glm::radians(m_pitchDeg);
    const float cp = std::cos(pitchRad);
    return glm::normalize(glm::vec3(
        std::cos(yawRad) * cp,
        std::sin(pitchRad),
        std::sin(yawRad) * cp));
}

glm::vec3 CharacterController::PlanarForward() const {
    const float yawRad = glm::radians(m_yawDeg);
    return glm::normalize(glm::vec3(std::cos(yawRad), 0.0f, std::sin(yawRad)));
}

glm::vec3 CharacterController::PlanarRight() const {
    return glm::normalize(glm::cross(PlanarForward(), glm::vec3(0.0f, 1.0f, 0.0f)));
}

float CharacterController::PlanarSpeed() const {
    const glm::vec3 v = m_body.Velocity();
    return std::sqrt(v.x * v.x + v.z * v.z);
}

float CharacterController::CurrentEyeHeight() const {
    if (m_body.IsProne()) return m_config.eyeHeightProne;
    return m_body.IsCrouching() ? m_config.eyeHeightCrouching : m_config.eyeHeightStanding;
}

CharacterSimEvents CharacterController::Step(
    engine::physics::PhysicsWorld& world,
    const engine::input::PlayerInputCmd& cmd,
    float fixedDt) {
    CharacterSimEvents events;

    // Look integration
    m_yawDeg += cmd.lookYawDelta;
    m_pitchDeg = std::clamp(m_pitchDeg + cmd.lookPitchDelta, -89.0f, 89.0f);

    if (m_slideCooldownTimer > 0.0f) {
        m_slideCooldownTimer = std::max(0.0f, m_slideCooldownTimer - fixedDt);
    }
    if (m_mantleCooldownTimer > 0.0f) {
        m_mantleCooldownTimer = std::max(0.0f, m_mantleCooldownTimer - fixedDt);
    }
    if (m_slideHopWindowTimer > 0.0f) {
        m_slideHopWindowTimer = std::max(0.0f, m_slideHopWindowTimer - fixedDt);
        if (m_slideHopWindowTimer <= 0.0f) {
            m_slideHopChain = 0;
        }
    }

    const bool groundedBefore = m_body.IsGrounded();
    const glm::vec3 feet = m_body.Position();
    glm::vec3 vel = m_body.Velocity();
    const float planarSpeedBefore = std::sqrt(vel.x * vel.x + vel.z * vel.z);

    // ---- Prone stance toggle (third capsule, cannot be entered mid-air) ----
    if (cmd.pronePressed && groundedBefore && m_wallRunTimer <= 0.0f && m_mantleTimer <= 0.0f) {
        const bool wantsProne = !m_body.IsProne();
        if (m_body.SetProne(world, wantsProne)) {
            if (wantsProne) events.proneEntered = true;
            else events.proneExited = true;
        }
    }

    // Desired planar direction
    glm::vec3 wishDir = PlanarForward() * cmd.moveForward + PlanarRight() * cmd.moveRight;
    const float wishLen = glm::length(wishDir);
    if (wishLen > 1e-4f) {
        wishDir /= std::max(1.0f, wishLen);
    } else {
        wishDir = glm::vec3(0.0f);
    }

    uint32_t wallMask =
        (1u << engine::physics::Layers::StaticWorld) |
        (1u << engine::physics::Layers::DynamicProp);

    // ---- Contextual mantle / vault: forward into a low, clear ledge ----
    if (m_mantleTimer <= 0.0f && m_mantleCooldownTimer <= 0.0f &&
        !m_body.IsProne() && cmd.moveForward > 0.35f && wishLen > 0.1f &&
        (groundedBefore || planarSpeedBefore > 1.0f) &&
        m_stamina >= m_config.mantleStaminaCost) {
        const glm::vec3 chest = feet + glm::vec3(0.0f, 1.05f, 0.0f);
        const auto ledge = world.Raycast(chest, wishDir, m_config.mantleReach, wallMask);
        if (ledge.hit && std::abs(ledge.normal.y) < 0.42f) {
            const float rise = ledge.point.y - feet.y;
            if (rise >= m_config.mantleMinHeight && rise <= m_config.mantleMaxHeight) {
                // Require headroom above the ledge so we never mantle into a ceiling.
                const glm::vec3 aboveLedge = ledge.point + wishDir * 0.45f + glm::vec3(0.0f, 0.2f, 0.0f);
                const auto ceiling = world.Raycast(aboveLedge, glm::vec3(0.0f, 1.0f, 0.0f),
                    m_config.standingHeight * 0.9f, wallMask);
                if (!ceiling.hit || ceiling.distance > m_config.standingHeight * 0.55f) {
                    m_mantleTimer = m_config.mantleDurationSec;
                    m_mantleCooldownTimer = m_config.mantleCooldownSec;
                    m_stamina -= m_config.mantleStaminaCost;
                    m_staminaRegenCooldown = m_config.staminaRegenDelaySec;
                    m_slideDirection = wishDir;
                    vel.x = wishDir.x * m_config.mantleForwardImpulse;
                    vel.z = wishDir.z * m_config.mantleForwardImpulse;
                    vel.y = m_config.mantleUpImpulse;
                    events.mantled = true;
                }
            }
        }
    }
    if (m_mantleTimer > 0.0f) {
        m_mantleTimer = std::max(0.0f, m_mantleTimer - fixedDt);
    }

    // ---- Wall run: latch onto a side wall while airborne and moving forward ----
    const bool canWallRun = !groundedBefore && !m_body.IsProne() && !m_body.IsCrouching() &&
        m_wallRunTimer <= 0.0f && cmd.moveForward > 0.1f &&
        planarSpeedBefore >= m_config.wallRunMinSpeed &&
        m_stamina >= m_config.wallRunStaminaCost;
    if (canWallRun) {
        const glm::vec3 chest = feet + glm::vec3(0.0f, m_config.standingHeight * 0.58f, 0.0f);
        const auto leftHit = world.Raycast(chest, -PlanarRight(), m_config.wallRunProbeDistance, wallMask);
        const auto rightHit = world.Raycast(chest, PlanarRight(), m_config.wallRunProbeDistance, wallMask);
        const engine::physics::RaycastHit* chosen = nullptr;
        int8_t side = 0;
        if (leftHit.hit && std::abs(leftHit.normal.y) < 0.45f) {
            chosen = &leftHit;
            side = -1;
        }
        if (rightHit.hit && std::abs(rightHit.normal.y) < 0.45f &&
            (!chosen || rightHit.distance < leftHit.distance)) {
            chosen = &rightHit;
            side = 1;
        }
        if (chosen) {
            m_wallRunTimer = m_config.wallRunMaxDurationSec;
            m_wallRunSide = side;
            m_wallRunNormal = chosen->normal;
            m_stamina -= m_config.wallRunStaminaCost;
            m_staminaRegenCooldown = m_config.staminaRegenDelaySec;
            events.wallRunStarted = true;
        }
    }

    bool wallRunning = false;
    if (m_wallRunTimer > 0.0f) {
        m_wallRunTimer = std::max(0.0f, m_wallRunTimer - fixedDt);
        if (groundedBefore || cmd.moveForward <= 0.05f || m_body.IsProne()) {
            m_wallRunTimer = 0.0f;
        }
        if (m_wallRunTimer > 0.0f) {
            wallRunning = true;
        } else if (m_wallRunSide != 0) {
            events.wallRunEnded = true;
            m_wallRunSide = 0;
        }
    }

    // ---- Slide trigger: sprinting + crouch pressed while grounded ----
    if (m_slideTimer <= 0.0f && m_slideCooldownTimer <= 0.0f && groundedBefore &&
        m_isSprinting && cmd.crouchHeld && !m_body.IsProne() &&
        planarSpeedBefore > m_config.walkSpeed * 1.1f &&
        m_stamina >= m_config.slideStaminaCost) {
        m_slideTimer = m_config.slideDurationSec;
        m_slideCooldownTimer = m_config.slideCooldownSec;
        m_stamina -= m_config.slideStaminaCost;
        m_staminaRegenCooldown = m_config.staminaRegenDelaySec;
        m_slideDirection = (wishLen > 0.1f) ? glm::normalize(wishDir) : PlanarForward();
        vel.x = m_slideDirection.x * m_config.slideInitialSpeed;
        vel.z = m_slideDirection.z * m_config.slideInitialSpeed;
        events.startedSlide = true;
    }

    // Crouch / slide capsule resize (prone is handled separately and wins)
    m_body.SetCrouching(world, (cmd.crouchHeld || m_slideTimer > 0.0f) && !m_body.IsProne());

    // Sprint eligibility (firing/reloading/throwing cancels tactical sprint)
    const bool movingForward = cmd.moveForward > 0.25f;
    m_isSprinting =
        groundedBefore &&
        !m_body.IsCrouching() && !m_body.IsProne() &&
        !cmd.adsHeld && !cmd.sprintBlocked && cmd.sprintHeld &&
        movingForward && m_stamina > 1.0f &&
        m_slideTimer <= 0.0f && m_wallRunTimer <= 0.0f && m_mantleTimer <= 0.0f;

    if (m_isSprinting) {
        m_stamina = std::max(0.0f, m_stamina - m_config.sprintStaminaDrainPerSec * fixedDt);
        m_staminaRegenCooldown = m_config.staminaRegenDelaySec;
    }

    // ---- Planar velocity update ----
    glm::vec3 planarVel(vel.x, 0.0f, vel.z);
    if (m_mantleTimer > 0.0f) {
        const glm::vec3 dir = wishLen > 0.1f ? wishDir : PlanarForward();
        planarVel = dir * m_config.mantleForwardImpulse;
    } else if (wallRunning) {
        // Project the wish direction onto the wall plane and keep momentum.
        glm::vec3 alongWall = wishDir - m_wallRunNormal * glm::dot(wishDir, m_wallRunNormal);
        if (glm::length(alongWall) < 0.1f) {
            alongWall = PlanarForward() - m_wallRunNormal * glm::dot(PlanarForward(), m_wallRunNormal);
        }
        if (glm::length(alongWall) > 1e-4f) {
            alongWall = glm::normalize(alongWall);
        }
        const float sustained = std::max(m_config.wallRunBoostSpeed * m_speedMultiplier, planarSpeedBefore);
        planarVel = alongWall * sustained;
    } else if (m_slideTimer > 0.0f) {
        m_slideTimer = std::max(0.0f, m_slideTimer - fixedDt);
        const float t = m_slideTimer / std::max(0.01f, m_config.slideDurationSec);
        const float targetSlideSpeed = glm::mix(m_config.crouchSpeed, m_config.slideInitialSpeed, t) * m_speedMultiplier;
        planarVel = m_slideDirection * targetSlideSpeed;
    } else {
        float maxSpeed = m_config.walkSpeed;
        float accel = groundedBefore
            ? (wishLen > 0.01f ? m_config.groundAccel : m_config.groundDecel)
            : m_config.airAccel;
        if (m_body.IsProne()) {
            maxSpeed = m_config.proneSpeed;
            accel = m_config.proneAccel;
        } else if (m_body.IsCrouching()) {
            maxSpeed = m_config.crouchSpeed;
        } else if (m_isSprinting) {
            maxSpeed = m_config.sprintSpeed;
        }
        maxSpeed *= m_speedMultiplier;
        if (cmd.adsHeld) {
            maxSpeed *= m_config.adsSpeedMultiplier;
        }

        const glm::vec3 targetPlanar = wishDir * maxSpeed;
        if (groundedBefore || wishLen > 0.01f) {
            const glm::vec3 delta = targetPlanar - planarVel;
            const float deltaLen = glm::length(delta);
            const float maxStep = accel * fixedDt;
            if (deltaLen <= maxStep) {
                planarVel = targetPlanar;
            } else if (deltaLen > 1e-5f) {
                planarVel += (delta / deltaLen) * maxStep;
            }
        }
    }
    vel.x = planarVel.x;
    vel.z = planarVel.z;

    // ---- Jump variants ----
    bool jumpConsumed = false;
    if (wallRunning && cmd.jumpPressed) {
        m_wallRunTimer = 0.0f;
        m_wallRunSide = 0;
        vel = -m_wallRunNormal * m_config.wallJumpPushImpulse;
        vel += PlanarForward() * m_config.wallJumpForwardImpulse;
        vel.y = m_config.wallJumpImpulse;
        planarVel = glm::vec3(vel.x, 0.0f, vel.z);
        events.wallJumped = true;
        events.jumped = true;
        jumpConsumed = true;
    } else if (m_slideTimer > 0.0f && cmd.jumpPressed && groundedBefore) {
        m_slideHopChain = std::min(m_slideHopChain + 1, static_cast<uint32_t>(m_config.slideHopMaxChains));
        const float boost = m_config.slideInitialSpeed *
            std::pow(m_config.slideHopSpeedBonus, static_cast<float>(m_slideHopChain));
        vel.x = m_slideDirection.x * boost;
        vel.z = m_slideDirection.z * boost;
        vel.y = m_config.jumpVelocity;
        planarVel = glm::vec3(vel.x, 0.0f, vel.z);
        m_slideTimer = 0.0f;
        m_slideHopWindowTimer = 1.3f;
        events.slideHopped = true;
        events.slideHopChain = m_slideHopChain;
        events.jumped = true;
        jumpConsumed = true;
    } else if (!jumpConsumed && groundedBefore && !m_body.IsProne() &&
               m_mantleTimer <= 0.0f &&
               (cmd.jumpPressed || cmd.jumpHeld) &&
               m_stamina >= m_config.jumpStaminaCost) {
        vel.y = m_config.jumpVelocity;
        m_stamina -= m_config.jumpStaminaCost;
        m_staminaRegenCooldown = m_config.staminaRegenDelaySec;
        m_slideTimer = 0.0f;
        events.jumped = true;
        jumpConsumed = true;
    }

    // ---- Gravity (suspended while mantling, reduced while wall running) ----
    if (m_mantleTimer > 0.0f) {
        vel.y = std::max(vel.y, 0.0f);
    } else if (wallRunning) {
        vel.y -= m_config.gravity * m_config.wallRunGravityScale * fixedDt;
        vel.y = std::max(vel.y, -2.4f);
    } else if (!groundedBefore) {
        vel.y -= m_config.gravity * fixedDt;
    } else if (vel.y < 0.0f && !jumpConsumed) {
        vel.y = -0.5f; // gentle stick force on flat ground
    }

    // Stamina regeneration
    if (m_staminaRegenCooldown > 0.0f) {
        m_staminaRegenCooldown = std::max(0.0f, m_staminaRegenCooldown - fixedDt);
    } else if (!m_isSprinting && !wallRunning) {
        m_stamina = std::min(m_config.staminaMax, m_stamina + m_config.staminaRegenPerSec * fixedDt);
    }

    const float preUpdateVelY = vel.y;
    m_body.SetVelocity(vel);
    m_body.Update(world, fixedDt, -m_config.gravity);

    const bool groundedAfter = m_body.IsGrounded();
    if (!m_wasGrounded && groundedAfter) {
        events.landed = true;
        events.landingImpactSpeed = std::abs(preUpdateVelY);
        m_footstepAccumMeters = 0.0f;
        m_slideHopChain = 0;
    }
    m_wasGrounded = groundedAfter;

    // Footstep cadence (distance-based, independent of visual animation frames)
    const float currentPlanarSpeed = PlanarSpeed();
    if (groundedAfter && m_slideTimer <= 0.0f && currentPlanarSpeed > 0.6f) {
        m_footstepAccumMeters += currentPlanarSpeed * fixedDt;
        float stride = m_body.IsCrouching()
            ? (m_config.footstepStrideMeters * 1.25f)
            : m_config.footstepStrideMeters;
        if (m_body.IsProne()) stride *= 1.5f;
        if (m_footstepAccumMeters >= stride) {
            m_footstepAccumMeters -= stride;
            events.footstepTriggered = true;
        }
    } else {
        m_footstepAccumMeters = 0.0f;
    }

    return events;
}

} // namespace gameplay::player
