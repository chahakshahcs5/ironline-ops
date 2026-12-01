#include "gameplay/player/FirstPersonViewmodel.hpp"
#include "viewmodel/ViewmodelHelpers.hpp"

#include "engine/assets/GltfLoader.hpp"

#include <algorithm>
#include <cmath>
#include <glm/gtc/matrix_transform.hpp>

namespace gameplay::player {

using detail::AlignBarrelToNegZRad;
using detail::PoseForCategory;
using detail::CameraBasis;

namespace {
engine::assets::ModelData MakeSmoothCylinderModel(const char* name, const glm::vec4& color, float metallic, float roughness, float radiusTop = 0.5f, float radiusBot = 0.5f) {
    engine::assets::ModelData model;
    model.sourcePath = name;
    engine::assets::MaterialData mat;
    mat.name = name;
    mat.baseColorFactor = color;
    mat.metallicFactor = metallic;
    mat.roughnessFactor = roughness;
    model.materials.push_back(mat);

    engine::assets::PrimitiveData prim;
    prim.materialIndex = 0;
    constexpr int kSegs = 14;
    // Aligned along Z [-0.5, +0.5] so length scaling maps directly along forearm depth
    for (int i = 0; i <= kSegs; ++i) {
        const float u = static_cast<float>(i) / static_cast<float>(kSegs);
        const float ang = u * 6.2831853f;
        const float cx = std::cos(ang);
        const float cy = std::sin(ang);
        const glm::vec3 n = glm::normalize(glm::vec3(cx, cy, 0.0f));
        prim.vertices.push_back(engine::assets::VertexPNUV{{cx * radiusTop, cy * radiusTop, -0.5f}, n, {u, 0.0f}});
        prim.vertices.push_back(engine::assets::VertexPNUV{{cx * radiusBot, cy * radiusBot,  0.5f}, n, {u, 1.0f}});
    }
    for (int i = 0; i < kSegs; ++i) {
        const uint32_t b = static_cast<uint32_t>(i * 2);
        // Outward CCW winding matching RHS +X/+Y/+Z
        prim.indices.push_back(b + 0);
        prim.indices.push_back(b + 2);
        prim.indices.push_back(b + 1);
        prim.indices.push_back(b + 2);
        prim.indices.push_back(b + 3);
        prim.indices.push_back(b + 1);
    }
    // End caps (outward facing -Z front / +Z back)
    const uint32_t frontCenter = static_cast<uint32_t>(prim.vertices.size());
    prim.vertices.push_back(engine::assets::VertexPNUV{{0.0f, 0.0f, -0.5f}, {0.0f, 0.0f, -1.0f}, {0.5f, 0.5f}});
    const uint32_t backCenter = static_cast<uint32_t>(prim.vertices.size());
    prim.vertices.push_back(engine::assets::VertexPNUV{{0.0f, 0.0f, 0.5f}, {0.0f, 0.0f, 1.0f}, {0.5f, 0.5f}});
    for (int i = 0; i < kSegs; ++i) {
        const uint32_t b = static_cast<uint32_t>(i * 2);
        prim.indices.push_back(frontCenter);
        prim.indices.push_back(b + 2);
        prim.indices.push_back(b + 0);
        prim.indices.push_back(backCenter);
        prim.indices.push_back(b + 1);
        prim.indices.push_back(b + 3);
    }

    engine::assets::MeshInstanceData inst;
    inst.name = name;
    inst.primitives.push_back(std::move(prim));
    model.instances.push_back(std::move(inst));
    model.aabbMin = glm::vec3(-0.5f);
    model.aabbMax = glm::vec3(0.5f);
    model.totalVertices = model.instances[0].primitives[0].vertices.size();
    model.totalIndices = model.instances[0].primitives[0].indices.size();
    return model;
}


} // namespace

void FirstPersonViewmodel::Init() {
    InitEssential("", "", "");
}

void FirstPersonViewmodel::InitEssential(
    const std::string& initialWeaponPath,
    const std::string& initialOpticPath,
    const std::string& initialBarrelPath) {
    Shutdown();

    auto preloadPath = [&](const std::string& path) {
        if (path.empty() || m_extraModels.contains(path) || m_failedPaths.contains(path)) {
            return;
        }
        if (auto cpu = engine::assets::GltfLoader::LoadFromVfs(path)) {
            engine::renderer::GpuModel gpu;
            gpu.Upload(*cpu);
            if (gpu.IsValid()) {
                m_extraModels[path] = std::move(gpu);
                return;
            }
        }
        m_failedPaths.insert(path);
    };

    // Only upload active primary + fast-switch slots (pistol/knife/frag) at boot;
    // every other weapon & attachment loads lazily on first equip/preview.
    preloadPath(initialWeaponPath);
    preloadPath(initialOpticPath);
    preloadPath(initialBarrelPath);
    preloadPath("models/weapons/service_pistol/service_pistol.glb");
    preloadPath("models/weapons/fish_knife/fish_knife.gltf");
    preloadPath("models/weapons/grenade_frag.glb");

    // Load crisp PBR tactical arm, carbon-knuckle glove, finger, and chronograph GLBs (falling back cleanly if absent)
    auto loadArmOrFallback = [&](const char* glbPath, engine::renderer::GpuModel& dst, const engine::assets::ModelData& fallback) {
        if (auto cpu = engine::assets::GltfLoader::LoadFromVfs(glbPath)) {
            // Vendor arm GLBs use wildly different unit scales. Normalize them to
            // a unit bounding box so the authored viewmodel sizes are consistent.
            const glm::vec3 ext = cpu->aabbMax - cpu->aabbMin;
            const float maxDim = std::max({ext.x, ext.y, ext.z, 0.0001f});
            if (maxDim > 1.001f || maxDim < 0.999f) {
                const float inv = 1.0f / maxDim;
                for (auto& inst : cpu->instances) {
                    inst.worldTransform = glm::scale(glm::mat4(1.0f), glm::vec3(inv)) * inst.worldTransform;
                }
                cpu->aabbMin *= inv;
                cpu->aabbMax *= inv;
            }
            dst.Upload(*cpu);
        }
        if (!dst.IsValid()) {
            dst.Upload(fallback);
        }
    };
    loadArmOrFallback("models/weapons/fp_sleeve_tac.glb", m_fpSleeveModel,
        MakeSmoothCylinderModel("fp_sleeve", glm::vec4(0.055f, 0.068f, 0.052f, 1.0f), 0.02f, 0.90f, 0.42f, 0.52f));
    loadArmOrFallback("models/weapons/fp_glove_tac.glb", m_fpGloveModel,
        MakeSmoothCylinderModel("fp_glove", glm::vec4(0.038f, 0.040f, 0.044f, 1.0f), 0.08f, 0.82f, 0.44f, 0.48f));
    m_fpKnuckleModel.Upload(MakeSmoothCylinderModel("fp_knuckle", glm::vec4(0.085f, 0.090f, 0.096f, 1.0f), 0.38f, 0.42f, 0.46f, 0.46f));
    loadArmOrFallback("models/weapons/fp_finger_tac.glb", m_fpFingerModel,
        MakeSmoothCylinderModel("fp_finger", glm::vec4(0.042f, 0.044f, 0.048f, 1.0f), 0.06f, 0.78f, 0.34f, 0.44f));
    m_fpCuffModel.Upload(MakeSmoothCylinderModel("fp_cuff", glm::vec4(0.068f, 0.062f, 0.048f, 1.0f), 0.14f, 0.68f, 0.48f, 0.48f));
    loadArmOrFallback("models/weapons/fp_watch_tac.glb", m_fpWatchFaceModel,
        MakeSmoothCylinderModel("fp_watch", glm::vec4(0.025f, 0.22f, 0.17f, 1.0f), 0.25f, 0.22f, 0.48f, 0.48f));
    m_fpBoltModel.Upload(MakeSmoothCylinderModel("fp_bolt", glm::vec4(0.62f, 0.66f, 0.72f, 1.0f), 0.86f, 0.24f, 0.46f, 0.46f));
    m_fpMagModel.Upload(MakeSmoothCylinderModel("fp_mag", glm::vec4(0.16f, 0.17f, 0.20f, 1.0f), 0.65f, 0.42f, 0.48f, 0.48f));
    m_fpSightPostModel.Upload(MakeSmoothCylinderModel("fp_sight_post", glm::vec4(0.11f, 0.12f, 0.14f, 1.0f), 0.72f, 0.34f, 0.46f, 0.50f));
    m_fpSightDotModel.Upload(MakeSmoothCylinderModel("fp_sight_dot", glm::vec4(0.16f, 1.0f, 0.48f, 1.0f), 0.05f, 0.18f, 0.48f, 0.48f));
}

void FirstPersonViewmodel::Shutdown() {
    for (auto& vm : m_models) {
        vm.Destroy();
    }
    for (auto& [path, vm] : m_extraModels) {
        vm.Destroy();
    }
    m_extraModels.clear();
    m_failedPaths.clear();
    m_fpSleeveModel.Destroy();
    m_fpGloveModel.Destroy();
    m_fpKnuckleModel.Destroy();
    m_fpFingerModel.Destroy();
    m_fpCuffModel.Destroy();
    m_fpWatchFaceModel.Destroy();
    m_fpBoltModel.Destroy();
    m_fpMagModel.Destroy();
    m_fpSightPostModel.Destroy();
    m_fpSightDotModel.Destroy();
}

const engine::renderer::GpuModel* FirstPersonViewmodel::FindOrFallback(
    gameplay::weapons::WeaponCategory category,
    const std::string& path) const {
    static constexpr const char* kPrimaryLookup[9] = {
        "models/weapons/assaultrifle-1.glb",
        "models/weapons/submachinegun-1.glb",
        "models/weapons/bolt_action_rifle_7_62/bolt_action_rifle_7_62.gltf",
        "models/weapons/shotgun-1.glb",
        "models/weapons/service_pistol/service_pistol.gltf",
        "models/weapons/assaultrifle-3.glb",
        "models/weapons/fish_knife/fish_knife.gltf",
        "models/weapons/stick_grenade/stick_grenade.gltf",
        "models/weapons/firearms/launcher_at4.glb",
    };
    static constexpr const char* kFallbackLookup[9] = {
        "models/weapons/fallbacks/fp_rifle.glb",
        "models/weapons/fallbacks/fp_smg.glb",
        "models/weapons/fallbacks/fp_sniper.glb",
        "models/weapons/fallbacks/fp_shotgun.glb",
        "models/weapons/fallbacks/fp_pistol.glb",
        "models/weapons/fallbacks/fp_lmg.glb",
        "models/weapons/fallbacks/fp_knife.glb",
        "models/weapons/fallbacks/fp_grenade.glb",
        "models/weapons/fallbacks/fp_lmg.glb",
    };

    if (!path.empty()) {
        if (const auto it = m_extraModels.find(path); it != m_extraModels.end() && it->second.IsValid()) {
            return &it->second;
        }
        for (std::size_t i = 0; i < 9; ++i) {
            if (path == kPrimaryLookup[i] && m_models[i].IsValid()) {
                return &m_models[i];
            }
        }
        if (!m_failedPaths.contains(path)) {
            if (auto cpu = engine::assets::GltfLoader::LoadFromVfs(path)) {
                engine::renderer::GpuModel gpu;
                gpu.Upload(*cpu);
                if (gpu.IsValid()) {
                    const auto [it, _] = m_extraModels.emplace(path, std::move(gpu));
                    return &it->second;
                }
            }
            m_failedPaths.insert(path);
        }
    }

    const std::size_t idx = std::min<std::size_t>(static_cast<std::size_t>(category), 8);
    if (!m_models[idx].IsValid() && !m_failedPaths.contains(kPrimaryLookup[idx])) {
        if (auto vmCpu = engine::assets::GltfLoader::LoadFromVfs(kPrimaryLookup[idx])) {
            m_models[idx].Upload(*vmCpu);
        } else if (auto fbCpu = engine::assets::GltfLoader::LoadFromVfs(kFallbackLookup[idx])) {
            m_models[idx].Upload(*fbCpu);
        }
        if (!m_models[idx].IsValid()) {
            m_failedPaths.insert(kPrimaryLookup[idx]);
        }
    }
    if (m_models[idx].IsValid()) {
        return &m_models[idx];
    }
    return nullptr;
}

const engine::renderer::GpuModel* FirstPersonViewmodel::ModelForWeapon(
    gameplay::weapons::WeaponCategory category,
    const std::string& weaponModelPath) const {
    return FindOrFallback(category, weaponModelPath);
}


} // namespace gameplay::player
