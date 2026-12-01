#pragma once

#include "engine/input/InputState.hpp"
#include "engine/renderer/Camera.hpp"
#include "engine/renderer/Mesh.hpp"
#include "engine/renderer/Renderer.hpp"
#include "gameplay/weapons/WeaponConfig.hpp"

#include <array>
#include <string>
#include <unordered_map>
#include <unordered_set>

namespace gameplay::player {

/// Manages first-person & third-person weapon viewmodel meshes, 3D attachments,
/// and procedural motion (bob, sway, ADS, recoil, reload dip).
class FirstPersonViewmodel {
public:
    void Init();
    void InitEssential(
        const std::string& initialWeaponPath,
        const std::string& initialOpticPath = "",
        const std::string& initialBarrelPath = "");
    void Shutdown();

    void TriggerRecoilKick();
    void TriggerEquipAnim();
    void TriggerMeleeSwing();
    void TriggerInspectAnim();
    void TriggerLandingDip(float impactSpeed);
    void SetCamoTint(const glm::vec4& tint) { m_camoTint = tint; }
    void SetCamoTexture(const std::string& path) { m_camoTexturePath = path; }
    void SetCookedGrenadeState(bool cooking, float cookProgress) {
        m_cookingGrenade = cooking;
        m_cookProgress = cookProgress;
    }
    void Update(
        float dt,
        bool isAds,
        bool isReloading,
        float reloadProgress,
        bool isSprinting,
        float planarSpeed,
        bool isGrounded,
        const std::string& activeWeaponKey,
        const engine::input::InputState& input,
        float leanAlpha = 0.0f,
        bool holdingBreath = false);

    void Render(
        engine::renderer::Renderer& renderer,
        const engine::renderer::Camera& camera,
        gameplay::weapons::WeaponCategory category,
        const std::string& weaponModelPath = "",
        const std::string& opticModelPath = "",
        const std::string& barrelModelPath = "",
        bool previewPass = false,
        const std::string& cookedThrowablePath = "",
        const std::string& magModelPath = "",
        const std::string& gripModelPath = "",
        const std::string& laserModelPath = "",
        bool isAkimbo = false) const;

    /// Renders the exact first-person gameplay pose into the armory preview target.
    void RenderGameViewPreview(
        engine::renderer::Renderer& renderer,
        gameplay::weapons::WeaponCategory category,
        const std::string& weaponModelPath = "",
        const std::string& opticModelPath = "",
        const std::string& barrelModelPath = "",
        const std::string& magModelPath = "",
        const std::string& gripModelPath = "",
        const std::string& laserModelPath = "",
        bool isAkimbo = false) const;

    void RenderWeaponPreview(
        engine::renderer::Renderer& renderer,
        gameplay::weapons::WeaponCategory category,
        const std::string& weaponModelPath,
        const std::string& opticModelPath,
        const std::string& barrelModelPath,
        float spinRad,
        const std::string& magModelPath = "",
        const std::string& gripModelPath = "",
        const std::string& laserModelPath = "",
        bool isAkimbo = false,
        float pitchRad = 0.0f,
        float zoomScale = 1.0f) const;

    [[nodiscard]] const engine::renderer::GpuModel* ModelForWeapon(
        gameplay::weapons::WeaponCategory category,
        const std::string& weaponModelPath = "") const;

    [[nodiscard]] glm::vec3 ComputeMuzzleWorldPos(
        const engine::renderer::Camera& camera,
        gameplay::weapons::WeaponCategory category,
        const std::string& weaponModelPath = "",
        bool hasSuppressor = false) const;

    [[nodiscard]] glm::vec3 ComputeEjectWorldPos(
        const engine::renderer::Camera& camera,
        gameplay::weapons::WeaponCategory category) const;

    [[nodiscard]] float AdsBlend() const { return m_adsBlend; }

private:
    [[nodiscard]] glm::mat4 ComputeWeaponFrame(
        gameplay::weapons::WeaponCategory category,
        const engine::renderer::GpuModel* model = nullptr,
        bool hasOpticMesh = false,
        bool hasIntegratedOptic = false) const;

    const engine::renderer::GpuModel* FindOrFallback(
        gameplay::weapons::WeaponCategory category,
        const std::string& path) const;

    mutable std::array<engine::renderer::GpuModel, 9> m_models;
    mutable std::unordered_map<std::string, engine::renderer::GpuModel> m_extraModels;
    mutable std::unordered_set<std::string> m_failedPaths;
    engine::renderer::GpuModel m_fpSleeveModel;
    engine::renderer::GpuModel m_fpGloveModel;
    engine::renderer::GpuModel m_fpKnuckleModel;
    engine::renderer::GpuModel m_fpFingerModel;
    engine::renderer::GpuModel m_fpCuffModel;
    engine::renderer::GpuModel m_fpWatchFaceModel;
    engine::renderer::GpuModel m_fpBoltModel;
    engine::renderer::GpuModel m_fpMagModel;
    engine::renderer::GpuModel m_fpSightPostModel;
    engine::renderer::GpuModel m_fpSightDotModel;
    float m_bobPhase = 0.0f;
    float m_swayX = 0.0f;
    float m_swayY = 0.0f;
    float m_strafeRoll = 0.0f;
    float m_recoilKick = 0.0f;
    float m_adsBlend = 0.0f;
    float m_reloadDip = 0.0f;
    float m_reloadPhase = 0.0f;
    float m_sprintBlend = 0.0f;
    float m_equipBlend = 0.0f;
    float m_meleeSwing = 0.0f;
    float m_inspectTimer = 0.0f;
    float m_leanTilt = 0.0f;
    float m_landDip = 0.0f;
    float m_idleBreathPhase = 0.0f;
    bool m_holdingBreath = false;
    glm::vec4 m_camoTint{1.0f};
    std::string m_camoTexturePath;
    bool m_cookingGrenade = false;
    float m_cookProgress = 0.0f;
    std::string m_lastWeaponKey;
};

} // namespace gameplay::player
