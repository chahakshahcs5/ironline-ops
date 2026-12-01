#include "gameplay/player/FirstPersonViewmodel.hpp"
#include "viewmodel/ViewmodelHelpers.hpp"

#include <algorithm>
#include <cmath>
#include <glm/gtc/matrix_transform.hpp>

namespace gameplay::player {

using detail::AlignBarrelToNegZRad;
using detail::PoseForCategory;
using detail::CameraBasis;

void FirstPersonViewmodel::TriggerRecoilKick() {
    m_recoilKick = std::min(1.0f, m_recoilKick + 0.65f);
}

void FirstPersonViewmodel::TriggerEquipAnim() {
    m_equipBlend = 1.0f;
}

void FirstPersonViewmodel::TriggerMeleeSwing() {
    m_meleeSwing = 1.0f;
}

void FirstPersonViewmodel::TriggerInspectAnim() {
    m_inspectTimer = (m_inspectTimer > 0.1f) ? 0.0f : 2.6f;
}

void FirstPersonViewmodel::TriggerLandingDip(float impactSpeed) {
    const float mag = std::clamp(impactSpeed / 9.0f, 0.15f, 1.0f);
    m_landDip = std::max(m_landDip, mag);
}

void FirstPersonViewmodel::Update(
    float dt,
    bool isAds,
    bool isReloading,
    float reloadProgress,
    bool isSprinting,
    float planarSpeed,
    bool isGrounded,
    const std::string& activeWeaponKey,
    const engine::input::InputState& input,
    float leanAlpha,
    bool holdingBreath) {
    m_holdingBreath = holdingBreath;
    m_idleBreathPhase += dt * (isAds ? 1.8f : 2.4f);
    if (!activeWeaponKey.empty() && activeWeaponKey != m_lastWeaponKey) {
        if (!m_lastWeaponKey.empty()) {
            m_equipBlend = 1.0f;
            m_inspectTimer = 0.0f;
        }
        m_lastWeaponKey = activeWeaponKey;
    }

    if (isAds || isReloading || isSprinting || m_recoilKick > 0.25f) {
        m_inspectTimer = std::max(0.0f, m_inspectTimer - dt * 5.0f);
    } else if (m_inspectTimer > 0.0f) {
        m_inspectTimer = std::max(0.0f, m_inspectTimer - dt);
    }
    m_leanTilt += (leanAlpha - m_leanTilt) * std::min(1.0f, dt * 12.0f);

    const float adsRate = std::min(1.0f, dt * 13.0f);
    m_adsBlend += ((isAds ? 1.0f : 0.0f) - m_adsBlend) * adsRate;

    const float sprintRate = std::min(1.0f, dt * 9.5f);
    m_sprintBlend += (((isSprinting && !isAds && !isReloading) ? 1.0f : 0.0f) - m_sprintBlend) * sprintRate;

    const float reloadRate = std::min(1.0f, dt * 10.0f);
    m_reloadDip += ((isReloading ? 1.0f : 0.0f) - m_reloadDip) * reloadRate;
    m_reloadPhase = isReloading ? std::clamp(reloadProgress, 0.0f, 1.0f) : 0.0f;

    m_recoilKick = std::max(0.0f, m_recoilKick - dt * 8.2f);
    m_equipBlend = std::max(0.0f, m_equipBlend - dt * 3.6f);
    m_meleeSwing = std::max(0.0f, m_meleeSwing - dt * 4.5f);
    m_landDip = std::max(0.0f, m_landDip - dt * 4.8f);

    if (isGrounded && planarSpeed > 0.25f) {
        m_bobPhase += dt * (5.8f + planarSpeed * 0.95f);
    }

    const float targetSwayX = input.IsMouseCaptured()
        ? std::clamp(-input.MouseDeltaX() * 0.0012f, -0.026f, 0.026f)
        : 0.0f;
    const float targetSwayY = input.IsMouseCaptured()
        ? std::clamp(input.MouseDeltaY() * 0.0012f, -0.022f, 0.022f)
        : 0.0f;
    const float swayLerp = std::min(1.0f, dt * 14.0f);
    m_swayX += (targetSwayX - m_swayX) * swayLerp;
    m_swayY += (targetSwayY - m_swayY) * swayLerp;

    float strafeInput = 0.0f;
    if (input.IsKeyDown(SDL_SCANCODE_D)) strafeInput += 1.0f;
    if (input.IsKeyDown(SDL_SCANCODE_A)) strafeInput -= 1.0f;
    const float targetStrafeRoll = strafeInput * (isAds ? -1.4f : -3.8f);
    m_strafeRoll += (targetStrafeRoll - m_strafeRoll) * std::min(1.0f, dt * 11.0f);
}

glm::mat4 FirstPersonViewmodel::ComputeWeaponFrame(
    gameplay::weapons::WeaponCategory category,
    const engine::renderer::GpuModel* model,
    bool hasOpticMesh,
    bool hasIntegratedOptic) const {
    const auto& pose = PoseForCategory(category);
    glm::vec3 resolvedAdsOffset = pose.adsOffset;
    if (model && model->IsValid() &&
        category != gameplay::weapons::WeaponCategory::Melee &&
        category != gameplay::weapons::WeaponCategory::Grenade) {
        const glm::vec3 bSize = model->AabbMax() - model->AabbMin();
        const float maxDim = std::max({bSize.x, bSize.y, bSize.z, 0.01f});
        const float normScale = pose.targetLen / maxDim;
        const float worldLen = ((bSize.x > bSize.z * 1.15f) ? bSize.x : bSize.z) * normScale;
        const float worldHeight = bSize.y * normScale;
        // Keep rear stock/receiver ahead of near plane even under recoil,
        // and place the top rail + open optic sightline directly centered at eye height (y = 0) when in ADS.
        resolvedAdsOffset.z = std::min(resolvedAdsOffset.z, -(worldLen * 0.50f + 0.23f));
        const float sightAxisHeight = hasOpticMesh ? 0.032f : (hasIntegratedOptic ? -0.013f : 0.012f);
        resolvedAdsOffset.y = -(worldHeight * 0.50f + sightAxisHeight);
    }
    const float bobWeight = 1.0f - 0.78f * m_adsBlend + 0.45f * m_sprintBlend;
    const float breathScale = m_holdingBreath ? 0.12f : (1.0f - 0.55f * m_adsBlend);
    const float breathX = std::sin(m_idleBreathPhase * 0.7f) * 0.0022f * breathScale;
    const float breathY = std::sin(m_idleBreathPhase * 1.4f) * 0.0028f * breathScale;
    const float bobX = std::sin(m_bobPhase) * 0.011f * bobWeight + breathX;
    const float bobY = std::abs(std::cos(m_bobPhase)) * -0.009f * bobWeight + breathY - std::sin(m_landDip * 3.14159265f) * 0.042f;

    // Procedural tactical animations: equip draw, sprint low-ready cant, 3-stage reload, melee slash, inspect [I]
    const float reloadWave = std::sin(m_reloadPhase * 3.14159265f);
    const float magInsertBump = std::exp(-std::pow((m_reloadPhase - 0.58f) * 11.0f, 2.0f));
    const float boltRackSnap = std::exp(-std::pow((m_reloadPhase - 0.84f) * 14.0f, 2.0f));
    const float slashArc = std::sin(m_meleeSwing * 3.14159265f);
    const float inspectT = (m_inspectTimer > 0.0f) ? (1.0f - m_inspectTimer / 2.6f) : 0.0f;
    const float inspectEnv = std::sin(inspectT * 3.14159265f);
    const glm::vec3 sprintShift(-0.075f * m_sprintBlend, -0.055f * m_sprintBlend, 0.045f * m_sprintBlend);
    const glm::vec3 equipShift(0.0f, -0.26f * m_equipBlend, 0.12f * m_equipBlend);
    const glm::vec3 reloadShift(
        -0.045f * m_reloadDip - 0.025f * boltRackSnap,
        -0.14f * m_reloadDip - 0.06f * reloadWave + 0.045f * magInsertBump,
        0.04f * reloadWave + 0.032f * boltRackSnap);
    const glm::vec3 slashShift(-0.14f * slashArc, -0.03f * slashArc, -0.16f * slashArc);
    const glm::vec3 inspectShift(-0.07f * inspectEnv, 0.035f * inspectEnv, -0.04f * inspectEnv);

    const glm::vec3 vmOffset = glm::vec3(
        glm::mix(pose.hipOffset.x, resolvedAdsOffset.x, m_adsBlend) + m_swayX + bobX,
        glm::mix(pose.hipOffset.y, resolvedAdsOffset.y, m_adsBlend) + m_swayY + bobY,
        glm::mix(pose.hipOffset.z, resolvedAdsOffset.z, m_adsBlend) + 0.065f * m_recoilKick)
        + sprintShift + equipShift + reloadShift + slashShift + inspectShift;

    glm::mat4 weaponFrame = glm::translate(glm::mat4(1.0f), vmOffset);
    weaponFrame = glm::rotate(
        weaponFrame,
        glm::radians(m_recoilKick * 6.5f - m_reloadDip * 20.0f - 28.0f * m_equipBlend - 12.0f * m_sprintBlend - 34.0f * slashArc + 14.0f * inspectEnv),
        glm::vec3(1.0f, 0.0f, 0.0f));
    weaponFrame = glm::rotate(
        weaponFrame,
        glm::radians(5.2f * (1.0f - m_adsBlend) - m_swayX * 150.0f + 26.0f * m_sprintBlend + 48.0f * slashArc - 42.0f * inspectEnv),
        glm::vec3(0.0f, 1.0f, 0.0f));
    weaponFrame = glm::rotate(
        weaponFrame,
        glm::radians(24.0f * m_reloadDip + 16.0f * m_sprintBlend + 4.5f * m_recoilKick + 32.0f * slashArc + 28.0f * std::sin(inspectT * 6.28318f) + m_leanTilt * 8.0f + m_strafeRoll),
        glm::vec3(0.0f, 0.0f, 1.0f));
    if (category == gameplay::weapons::WeaponCategory::Melee) {
        weaponFrame = glm::rotate(weaponFrame, glm::radians(-26.0f), glm::vec3(1.0f, 0.0f, 0.0f));
    }
    return weaponFrame;
}

glm::vec3 FirstPersonViewmodel::ComputeMuzzleWorldPos(
    const engine::renderer::Camera& camera,
    gameplay::weapons::WeaponCategory category,
    const std::string& weaponModelPath,
    bool hasSuppressor) const {
    const auto& pose = PoseForCategory(category);
    const engine::renderer::GpuModel* model = FindOrFallback(category, weaponModelPath);
    float muzzleZ = -pose.targetLen * 0.50f;
    float muzzleY = 0.025f;
    if (model && model->IsValid()) {
        const glm::vec3 bSize = model->AabbMax() - model->AabbMin();
        const float maxDim = std::max({bSize.x, bSize.y, bSize.z, 0.01f});
        const float normScale = pose.targetLen / maxDim;
        const float worldLen = ((bSize.x > bSize.z * 1.15f) ? bSize.x : bSize.z) * normScale;
        const float worldHeight = bSize.y * normScale;
        muzzleZ = -(worldLen * 0.50f + (hasSuppressor ? 0.14f : 0.02f));
        muzzleY = worldHeight * 0.10f;
    }
    const glm::mat4 m = CameraBasis(camera) * ComputeWeaponFrame(category, model, false, detail::HasIntegratedOptic(weaponModelPath));
    return glm::vec3(m * glm::vec4(0.0f, muzzleY, muzzleZ, 1.0f));
}

glm::vec3 FirstPersonViewmodel::ComputeEjectWorldPos(
    const engine::renderer::Camera& camera,
    gameplay::weapons::WeaponCategory category) const {
    const glm::mat4 m = CameraBasis(camera) * ComputeWeaponFrame(category);
    return glm::vec3(m * glm::vec4(0.045f, 0.028f, -0.02f, 1.0f));
}


} // namespace gameplay::player
