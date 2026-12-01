#pragma once

#include "engine/renderer/Camera.hpp"
#include <algorithm>
#include <glm/glm.hpp>

namespace engine::physics {
class PhysicsWorld;
}

namespace gameplay::player {

class CharacterController;

enum class CameraPerspective : uint8_t {
    FirstPerson = 0,
    ThirdPerson = 1,
    Spectator = 2
};

struct CameraRigConfig {
    float baseFovDeg = 75.0f;
    float sprintFovAddDeg = 6.0f;
    float adsFovDeg = 52.0f;
    float fovBlendSpeed = 12.0f;
    float eyeHeightBlendSpeed = 14.0f;

    // Third-person over-shoulder tactical camera framing
    float tpsRightOffset = 0.44f;
    float tpsUpOffset = 0.22f;
    float tpsDistance = 2.55f;
    float tpsAdsDistance = 1.48f;
    float tpsCollisionPadding = 0.22f;

    float recoilRecoverySpeed = 12.0f;
    float shakeDecayRate = 4.5f;
};

/// Perspective-aware FPS/TPS camera rig reading from CharacterController
/// without duplicating movement or collision logic.
class PlayerCameraRig {
public:
    void SetConfig(const CameraRigConfig& cfg) { m_config = cfg; }
    void SetBaseFovDeg(float fovDeg) { m_config.baseFovDeg = std::clamp(fovDeg, 60.0f, 110.0f); }
    [[nodiscard]] float BaseFovDeg() const { return m_config.baseFovDeg; }
    void SetAdsFovDeg(float fovDeg) { m_config.adsFovDeg = std::clamp(fovDeg, 6.0f, 85.0f); }
    [[nodiscard]] float AdsFovDeg() const { return m_config.adsFovDeg; }
    void SetPerspective(CameraPerspective mode) { m_perspective = mode; }
    void ToggleFpsTps();

    void SetScopeLimits(float minZoomX, float maxZoomX);
    void StepZoom(int delta);
    void ToggleThermal() { m_thermalEnabled = !m_thermalEnabled; }
    void SetThermalEnabled(bool enabled) { m_thermalEnabled = enabled; }
    [[nodiscard]] float CurrentZoomX() const { return m_currentZoomX; }
    [[nodiscard]] float MaxZoomX() const { return m_maxZoomX; }
    [[nodiscard]] bool IsThermalEnabled() const { return m_thermalEnabled; }
    [[nodiscard]] bool IsHoldingBreath() const { return m_isHoldingBreath; }
    [[nodiscard]] float BreathStamina() const { return m_breathStamina; }
    [[nodiscard]] float ZoomSensitivityMultiplier() const {
        return std::clamp(m_currentFov / std::max(1.0f, m_config.baseFovDeg), 0.10f, 1.15f);
    }

    void AddRecoilImpulse(float pitchKickDeg, float yawKickDeg);
    void AddCameraShake(float trauma);

    void Update(
        const CharacterController& character,
        const engine::physics::PhysicsWorld* world,
        bool isAds,
        float dt,
        bool holdBreathRequested = false,
        float leanInput = 0.0f);

    [[nodiscard]] const engine::renderer::Camera& RenderCamera() const { return m_camera; }
    [[nodiscard]] CameraPerspective Perspective() const { return m_perspective; }
    [[nodiscard]] float AdsAlpha() const { return m_adsAlpha; }
    [[nodiscard]] float LeanAlpha() const { return m_leanAlpha; }
    [[nodiscard]] glm::vec3 MuzzleRayOrigin() const { return m_eyeWorldPos; }
    [[nodiscard]] glm::vec3 MuzzleRayDirection() const { return m_convergedAimDir; }

private:
    CameraRigConfig m_config{};
    CameraPerspective m_perspective = CameraPerspective::FirstPerson;
    engine::renderer::Camera m_camera;

    float m_smoothedEyeHeight = 1.62f;
    float m_currentFov = 75.0f;
    float m_adsAlpha = 0.0f;
    float m_currentTpsDist = 2.9f;

    float m_minZoomX = 1.0f;
    float m_maxZoomX = 1.0f;
    float m_currentZoomX = 1.0f;
    float m_leanAlpha = 0.0f;
    float m_scopeSwayPhase = 0.0f;
    float m_breathStamina = 1.0f;
    bool m_isHoldingBreath = false;
    bool m_thermalEnabled = false;

    float m_recoilPitchDeg = 0.0f;
    float m_recoilYawDeg = 0.0f;
    float m_shakeTrauma = 0.0f;
    float m_shakePhase = 0.0f;

    glm::vec3 m_eyeWorldPos{0.0f};
    glm::vec3 m_convergedAimDir{0.0f, 0.0f, -1.0f};
};

} // namespace gameplay::player
