#pragma once

#include "engine/renderer/Camera.hpp"
#include "engine/renderer/Mesh.hpp"
#include "gameplay/weapons/WeaponConfig.hpp"

#include <algorithm>
#include <string>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

namespace gameplay::player::detail {

inline float AlignBarrelToNegZRad(
    const engine::renderer::GpuModel& model,
    gameplay::weapons::WeaponCategory category,
    const std::string& path = "") {
    if (path.find("models/weapons/") != std::string::npos &&
        path.find("models/weapons/fallbacks/") == std::string::npos &&
        path.find("stick_grenade") == std::string::npos &&
        path.find("grenade_") == std::string::npos) {
        // All Poly Haven and tactical weapon/scope/muzzle GLBs face +X.
        return glm::radians(90.0f);
    }
    const glm::vec3 sz = model.AabbMax() - model.AabbMin();
    if (sz.x > sz.z * 1.15f) {
        return glm::radians(90.0f);
    }
    if (sz.z > sz.x * 1.35f &&
        category != gameplay::weapons::WeaponCategory::Melee &&
        category != gameplay::weapons::WeaponCategory::Grenade) {
        return glm::radians(180.0f);
    }
    return 0.0f;
}

inline bool HasIntegratedOptic(const std::string& path) {
    return path.find("bolt_action_rifle") != std::string::npos ||
           path.find("wpn_mk18") != std::string::npos ||
           path.find("wpn_m16") != std::string::npos ||
           path.find("wpn_sako85") != std::string::npos ||
           path.find("std_hunting_rifle") != std::string::npos ||
           path.find("std_needle_pistol") != std::string::npos ||
           path.find("std_watz2000") != std::string::npos ||
           path.find("tac_m4") != std::string::npos ||
           path.find("tac_m32a1") != std::string::npos;
}

inline bool HasModeledWeaponFurniture(const std::string& path) {
    return path.find("models/weapons/pack/") != std::string::npos ||
           path.find("models/weapons/standalone/") != std::string::npos ||
           path.find("models/weapons/tactical/") != std::string::npos;
}

struct ViewmodelCategoryPose {
    float targetLen;
    glm::vec3 hipOffset;
    glm::vec3 adsOffset;
    glm::vec3 rightGrip;
    glm::vec3 leftGrip;
};


inline const ViewmodelCategoryPose& PoseForCategory(gameplay::weapons::WeaponCategory category) {
    // Positioned cleanly inside the 56-deg camera frustum (y_bottom = z * 0.5317)
    // so receiver, optic, barrel, gloved fingers, and tactical forearms are always visible.
    static constexpr ViewmodelCategoryPose kPoses[9] = {
        // 0: AssaultRifle
        {0.62f, {0.175f, -0.128f, -0.52f}, {0.0f, -0.068f, -0.32f}, {0.012f, -0.042f, 0.080f}, {-0.014f, -0.028f, -0.148f}},
        // 1: SMG
        {0.46f, {0.168f, -0.122f, -0.49f}, {0.0f, -0.064f, -0.29f}, {0.011f, -0.040f, 0.062f}, {-0.012f, -0.026f, -0.125f}},
        // 2: SniperRifle
        {0.76f, {0.185f, -0.132f, -0.55f}, {0.0f, -0.072f, -0.34f}, {0.013f, -0.044f, 0.100f}, {-0.016f, -0.030f, -0.168f}},
        // 3: Shotgun
        {0.64f, {0.178f, -0.128f, -0.52f}, {0.0f, -0.068f, -0.32f}, {0.012f, -0.042f, 0.080f}, {-0.014f, -0.028f, -0.145f}},
        // 4: Pistol
        {0.28f, {0.145f, -0.096f, -0.42f}, {0.0f, -0.046f, -0.28f}, {0.008f, -0.036f, 0.048f}, {-0.010f, -0.042f, 0.052f}},
        // 5: LMG
        {0.68f, {0.182f, -0.132f, -0.54f}, {0.0f, -0.070f, -0.34f}, {0.013f, -0.044f, 0.090f}, {-0.016f, -0.032f, -0.155f}},
        // 6: Melee
        {0.32f, {0.155f, -0.088f, -0.36f}, {0.09f, -0.082f, -0.31f}, {0.008f, -0.034f, 0.058f}, {0.0f, 0.0f, 0.0f}},
        // 7: Grenade
        {0.20f, {0.145f, -0.084f, -0.35f}, {0.10f, -0.076f, -0.30f}, {0.008f, -0.034f, 0.036f}, {0.0f, 0.0f, 0.0f}},
        // 8: Launcher
        {0.72f, {0.190f, -0.116f, -0.50f}, {0.0f, -0.072f, -0.34f}, {0.013f, -0.044f, 0.088f}, {-0.016f, -0.032f, -0.150f}},
    };
    const std::size_t idx = std::min<std::size_t>(static_cast<std::size_t>(category), 8);
    return kPoses[idx];
}


inline glm::mat4 CameraBasis(const engine::renderer::Camera& camera) {
    glm::mat4 camBasis(1.0f);
    camBasis[0] = glm::vec4(camera.Right(), 0.0f);
    camBasis[1] = glm::vec4(camera.Up(), 0.0f);
    camBasis[2] = glm::vec4(-camera.Forward(), 0.0f);
    camBasis[3] = glm::vec4(camera.Position(), 1.0f);
    return camBasis;
}

} // namespace gameplay::player::detail
