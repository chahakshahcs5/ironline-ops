#include "gameplay/player/PlayerCameraRig.hpp"
#include "gameplay/player/CharacterController.hpp"
#include "engine/physics/PhysicsLayers.hpp"
#include "engine/physics/PhysicsWorld.hpp"

#include <algorithm>
#include <cmath>

namespace gameplay::player {

void PlayerCameraRig::ToggleFpsTps() {
    m_perspective = (m_perspective == CameraPerspective::FirstPerson)
        ? CameraPerspective::ThirdPerson
        : CameraPerspective::FirstPerson;
}

void PlayerCameraRig::SetScopeLimits(float minZoomX, float maxZoomX) {
    const float newMin = std::clamp(minZoomX, 1.0f, 12.0f);
    const float newMax = std::clamp(maxZoomX, newMin, 12.0f);
    const bool limitsChanged =
        (std::abs(newMin - m_minZoomX) > 0.05f) ||
        (std::abs(newMax - m_maxZoomX) > 0.05f);
    m_minZoomX = newMin;
    m_maxZoomX = newMax;
    if (limitsChanged && newMax >= 6.0f && m_currentZoomX <= 1.05f) {
        m_currentZoomX = 4.0f;
    } else if (m_currentZoomX < m_minZoomX || m_currentZoomX > m_maxZoomX) {
        m_currentZoomX = (m_maxZoomX >= 6.0f) ? 4.0f : m_minZoomX;
    }
}

void PlayerCameraRig::StepZoom(int delta) {
    static constexpr float kSteps[5] = {1.0f, 2.0f, 4.0f, 8.0f, 12.0f};
    int curIdx = 0;
    float bestDiff = 999.0f;
    for (int i = 0; i < 5; ++i) {
        const float d = std::abs(kSteps[i] - m_currentZoomX);
        if (d < bestDiff) {
            bestDiff = d;
            curIdx = i;
        }
    }
    int nextIdx = std::clamp(curIdx + (delta > 0 ? 1 : -1), 0, 4);
    float nextZoom = std::clamp(kSteps[nextIdx], m_minZoomX, m_maxZoomX);
    if (std::abs(nextZoom - m_currentZoomX) < 0.05f && delta != 0) {
        // Wrap around when cycling with Z key
        nextZoom = (delta > 0) ? m_minZoomX : m_maxZoomX;
    }
    m_currentZoomX = nextZoom;
}

void PlayerCameraRig::AddRecoilImpulse(float pitchKickDeg, float yawKickDeg) {
    m_recoilPitchDeg += pitchKickDeg;
    m_recoilYawDeg += yawKickDeg;
}

void PlayerCameraRig::AddCameraShake(float trauma) {
    m_shakeTrauma = std::clamp(m_shakeTrauma + trauma, 0.0f, 1.0f);
}

void PlayerCameraRig::Update(
    const CharacterController& character,
    const engine::physics::PhysicsWorld* world,
    bool isAds,
    float dt,
    bool holdBreathRequested,
    float leanInput) {
    const float safeDt = std::max(0.0f, dt);

    // Smooth Q/E tactical corner lean [-1, +1]
    const float desiredLean = std::clamp(leanInput, -1.0f, 1.0f);
    m_leanAlpha += (desiredLean - m_leanAlpha) * std::min(1.0f, safeDt * 14.0f);

    // Smooth eye height (standing <-> crouch/slide)
    const float targetEyeH = character.CurrentEyeHeight();
    m_smoothedEyeHeight += (targetEyeH - m_smoothedEyeHeight) * std::min(1.0f, safeDt * m_config.eyeHeightBlendSpeed);

    // ADS blend
    const float targetAds = isAds ? 1.0f : 0.0f;
    m_adsAlpha += (targetAds - m_adsAlpha) * std::min(1.0f, safeDt * m_config.fovBlendSpeed);

    // Hold-breath stamina for precision long-range sniping
    if (isAds && m_maxZoomX >= 2.0f && holdBreathRequested && m_breathStamina > 0.02f) {
        m_isHoldingBreath = true;
        m_breathStamina = std::max(0.0f, m_breathStamina - safeDt * 0.28f);
    } else {
        m_isHoldingBreath = false;
        m_breathStamina = std::min(1.0f, m_breathStamina + safeDt * 0.22f);
    }

    // FOV blend with variable zoom magnification
    float targetFov = m_config.baseFovDeg;
    if (character.IsSprinting() && !isAds) {
        targetFov += m_config.sprintFovAddDeg;
    }
    float desiredAdsFov = m_config.adsFovDeg;
    if (m_maxZoomX > 1.05f && m_currentZoomX > 1.05f) {
        desiredAdsFov = std::clamp(m_config.baseFovDeg / m_currentZoomX, 6.2f, m_config.adsFovDeg);
    }
    targetFov = glm::mix(targetFov, desiredAdsFov, m_adsAlpha);
    m_currentFov += (targetFov - m_currentFov) * std::min(1.0f, safeDt * m_config.fovBlendSpeed);

    // Recoil spring decay
    const float recoilDecay = std::exp(-m_config.recoilRecoverySpeed * safeDt);
    m_recoilPitchDeg *= recoilDecay;
    m_recoilYawDeg *= recoilDecay;

    // Gentle optical sway under high magnification unless holding breath
    m_scopeSwayPhase += safeDt * 1.45f;
    const float swayScale = (isAds && m_currentZoomX >= 3.0f && !m_isHoldingBreath)
        ? std::min(0.45f, (m_currentZoomX - 2.0f) * 0.045f)
        : 0.0f;
    const float scopeSwayPitch = std::sin(m_scopeSwayPhase * 1.3f) * swayScale;
    const float scopeSwayYaw = std::cos(m_scopeSwayPhase * 0.9f) * swayScale * 0.85f;

    // Camera shake trauma decay
    m_shakeTrauma = std::max(0.0f, m_shakeTrauma - m_config.shakeDecayRate * safeDt);
    m_shakePhase += safeDt * 38.0f;
    const float shakeAmp = m_shakeTrauma * m_shakeTrauma * 1.4f;
    const float shakePitch = std::sin(m_shakePhase) * shakeAmp;
    const float shakeYaw = std::cos(m_shakePhase * 1.37f) * shakeAmp * 0.7f;

    const float finalYaw = character.YawDeg() + m_recoilYawDeg + shakeYaw + scopeSwayYaw;
    const float finalPitch = std::clamp(character.PitchDeg() + m_recoilPitchDeg + shakePitch + scopeSwayPitch, -89.0f, 89.0f);

    // Clamp lateral lean displacement before walls so the camera never clips out of bounds
    float leanDist = 0.34f * m_leanAlpha;
    const glm::vec3 baseHeadPos = character.Position() + glm::vec3(0.0f, m_smoothedEyeHeight, 0.0f);
    if (world && std::abs(leanDist) > 0.01f) {
        const glm::vec3 leanDir = character.PlanarRight() * (leanDist >= 0.0f ? 1.0f : -1.0f);
        const auto wallHit = world->Raycast(
            baseHeadPos,
            leanDir,
            std::abs(leanDist) + 0.16f,
            (1u << engine::physics::Layers::StaticWorld) | (1u << engine::physics::Layers::DynamicProp));
        if (wallHit.hit) {
            const float maxSafe = std::max(0.0f, wallHit.distance - 0.16f);
            leanDist = std::clamp(leanDist, -maxSafe, maxSafe);
        }
    }
    const float clampedLeanAlpha = std::clamp(leanDist / 0.34f, -1.0f, 1.0f);
    m_leanAlpha = clampedLeanAlpha;

    m_camera.SetPerspective(m_currentFov, 0.05f, 500.0f);
    m_camera.SetOrientation(finalYaw, finalPitch);
    m_camera.SetRollDeg(clampedLeanAlpha * 8.5f);

    const glm::vec3 baseEye = baseHeadPos
        + character.PlanarRight() * leanDist
        - glm::vec3(0.0f, std::abs(clampedLeanAlpha) * 0.05f, 0.0f);
    m_eyeWorldPos = baseEye;

    if (m_perspective == CameraPerspective::FirstPerson) {
        m_camera.SetPosition(baseEye);
        m_convergedAimDir = m_camera.Forward();
        return;
    }

    // Third-person follow camera with wall collision pullback
    const glm::vec3 camFwd = m_camera.Forward();
    const glm::vec3 camRight = m_camera.Right();
    const glm::vec3 pivot = baseEye + camRight * m_config.tpsRightOffset + glm::vec3(0.0f, m_config.tpsUpOffset, 0.0f);
    const float desiredDist = glm::mix(m_config.tpsDistance, m_config.tpsAdsDistance, m_adsAlpha);

    float resolvedDist = desiredDist;
    if (world) {
        const auto hit = world->Raycast(
            baseEye,
            glm::normalize((pivot - camFwd * desiredDist) - baseEye),
            desiredDist + m_config.tpsRightOffset,
            (1u << engine::physics::Layers::StaticWorld) | (1u << engine::physics::Layers::DynamicProp));
        if (hit.hit) {
            resolvedDist = std::max(0.45f, hit.distance - m_config.tpsCollisionPadding);
        }
    }

    m_currentTpsDist += (resolvedDist - m_currentTpsDist) * std::min(1.0f, safeDt * 18.0f);
    m_camera.SetPosition(pivot - camFwd * m_currentTpsDist);

    // Converge TPS aim from shoulder/eye height directly to crosshair world impact point
    glm::vec3 aimTarget = m_camera.Position() + camFwd * 120.0f;
    if (world) {
        const uint32_t mask =
            (1u << engine::physics::Layers::StaticWorld) |
            (1u << engine::physics::Layers::DynamicProp) |
            (1u << engine::physics::Layers::PlayerHitbox);
        const auto camHit = world->Raycast(m_camera.Position() + camFwd * 1.1f, camFwd, 180.0f, mask);
        if (camHit.hit && camHit.distance > 1.2f) {
            aimTarget = camHit.point;
        }
    }
    const glm::vec3 aimVec = aimTarget - m_eyeWorldPos;
    const float aimLen = glm::length(aimVec);
    m_convergedAimDir = (aimLen > 0.25f) ? (aimVec / aimLen) : camFwd;
}

} // namespace gameplay::player
