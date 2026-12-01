#pragma once

#include "engine/renderer/Mesh.hpp"
#include "engine/renderer/Renderer.hpp"

#include <bgfx/bgfx.h>
#include <functional>
#include <glm/glm.hpp>
#include <vector>

namespace engine::renderer {

enum class ImpactSurface : uint8_t {
    Concrete = 0,
    Metal = 1,
    Wood = 2,
    Sand = 3,
    Flesh = 4,
    Armor = 5
};

/// Game-agnostic shader-driven 3D VFX system:
/// - Batched alpha-sorted volumetric smoke, dust, blood mist, and surface bullet-hole decals
/// - Batched additive tracers, bouncing sparks, multi-petal muzzle flashes, fireballs, and shockwaves
/// - Real 3D spitzer bullet projectiles, tumbling brass shell casings, and blasted debris chunks
class VfxRenderer {
public:
    using RaycastFn = std::function<bool(
        const glm::vec3& origin,
        const glm::vec3& dir,
        float maxDist,
        glm::vec3& outPoint,
        glm::vec3& outNormal)>;

    bool Init();
    void Shutdown();
    void Clear();

    void SpawnTracer(const glm::vec3& start, const glm::vec3& end, const glm::vec4& color, float speedMps = 210.0f, uint8_t weaponCategory = 0);
    void SpawnMuzzleFlash(const glm::vec3& position, const glm::vec3& direction, bool silenced = false, float scale = 1.0f, uint8_t weaponCategory = 0, bool isLocalViewmodel = false);
    void RenderViewmodelFlashes(Renderer& renderer) const;
    void SpawnMuzzleSmoke(const glm::vec3& position, const glm::vec3& direction, uint8_t weaponCategory = 0);
    void SpawnMeleeSlash(const glm::vec3& position, const glm::vec3& rightDir, const glm::vec3& forwardDir);
    void DrawPhysicalBullet(Renderer& renderer, const glm::vec3& position, const glm::vec3& direction, uint8_t weaponCategory, float rollRad) const;
    void SpawnSparks(const glm::vec3& position, const glm::vec3& normal, const glm::vec4& color, int count = 6);
    void SpawnImpact(
        const glm::vec3& position,
        const glm::vec3& normal,
        const glm::vec3& incomingDir,
        ImpactSurface surface,
        float intensity = 1.0f);
    void SpawnBloodMist(const glm::vec3& position, const glm::vec3& normal, bool headshot = false);
    void SpawnRicochet(const glm::vec3& position, const glm::vec3& reflectedDir);
    void SpawnShellCasing(const glm::vec3& position, const glm::vec3& rightDir, const glm::vec3& upDir);
    void SpawnExplosion(const glm::vec3& position, float maxRadius, float durationSec = 0.55f);
    void SpawnSmokePlume(
        const glm::vec3& position,
        float radius = 4.2f,
        float durationSec = 10.0f,
        const glm::vec4& tint = glm::vec4(0.78f, 0.81f, 0.85f, 0.72f),
        bool corrosive = false);
    void SpawnEmpBurst(const glm::vec3& position, float maxRadius = 5.5f);
    void SpawnFlashBurst(const glm::vec3& position);
    void SpawnFirePool(const glm::vec3& position, float radius = 3.5f, float durationSec = 7.0f);
    void UpdateWeather(WeatherPreset preset, const glm::vec3& cameraPos, float dt, bool isSnow = false);

    void Update(float dt, const RaycastFn& raycast = {});
    void Render(Renderer& renderer) const;
    void DrawColoredBox(Renderer& renderer, const glm::mat4& transform, const glm::vec4& color, float emissive = 0.0f) const;
    void DrawObjectiveBeacon(
        Renderer& renderer,
        const glm::vec3& position,
        float radius,
        const glm::vec4& color,
        float timeSec) const;

    struct DynamicPointLight {
        bool active = false;
        glm::vec3 position{0.0f};
        glm::vec3 color{1.0f, 0.7f, 0.3f};
        float intensity = 0.0f;
        float radius = 0.0f;
    };
    [[nodiscard]] DynamicPointLight ComputeDominantLight() const;

private:
    struct VfxVertex {
        float x, y, z;
        float u, v, hdrBoost, param;
        uint32_t abgr;
    };

    struct ActiveTracer {
        glm::vec3 start{0.0f};
        glm::vec3 dir{0.0f, 0.0f, 1.0f};
        glm::vec4 color{1.0f, 0.85f, 0.35f, 1.0f};
        float totalDist = 0.0f;
        float travelDist = 0.0f;
        float speed = 220.0f;
        float streakLen = 5.0f;
        float fadeOut = 0.055f;
        float fadeTimer = 0.055f;
        float rollRad = 0.0f;
        uint8_t weaponCategory = 0;
        bool spawnContrail = true;
        float contrailAccum = 0.0f;
        bool justSpawned = true;
    };

    struct ActiveMuzzleFlash {
        glm::vec3 pos{0.0f};
        glm::vec3 dir{0.0f, 0.0f, 1.0f};
        float rollRad = 0.0f;
        float scale = 1.0f;
        float life = 0.055f;
        float maxLife = 0.055f;
        uint8_t weaponCategory = 0;
        bool silenced = false;
        bool isLocalViewmodel = false;
        bool justSpawned = true;
    };

    struct ActiveParticle {
        glm::vec3 pos{0.0f};
        glm::vec3 vel{0.0f};
        glm::vec4 colorStart{1.0f};
        glm::vec4 colorEnd{1.0f};
        float life = 0.0f;
        float maxLife = 0.4f;
        float sizeStart = 0.1f;
        float sizeEnd = 0.3f;
        float emissive = 1.0f;
        float gravity = 13.5f;
        float drag = 0.5f;
        float restitution = 0.45f;
        float rotRad = 0.0f;
        float rotSpeedRad = 0.0f;
        uint8_t atlasCell = 0; // 0..7 in 4x2 atlas
        bool additive = false;
        bool alignToVel = false;
        float velStretch = 2.8f;
        bool isDebris = false;
        bool isShell = false;
        bool isWeather = false;
        glm::vec3 rotEuler{0.0f};
        glm::vec3 rotVel{0.0f};
    };

    struct FloorShell {
        glm::vec3 pos{0.0f};
        float yawRad = 0.0f;
        float life = 12.0f;
    };

    struct ActiveExplosion {
        glm::vec3 pos{0.0f};
        glm::vec4 color{1.0f, 0.55f, 0.14f, 1.0f};
        float life = 0.0f;
        float maxLife = 0.55f;
        float maxRadius = 6.0f;
        bool justSpawned = true;
    };

    struct ImpactDecal {
        glm::vec3 pos{0.0f};
        glm::vec3 normal{0.0f, 1.0f, 0.0f};
        glm::vec4 tint{1.0f};
        float size = 0.14f;
        float rollRad = 0.0f;
        float life = 14.0f;
        float maxLife = 14.0f;
        float age = 0.0f;
        uint8_t atlasCell = 4; // 4 = concrete crater, 5 = metal gouge, 7 = blood splatter
    };

    bool CreateAuthoredAtlas();
    void CreateProceduralAtlas();
    static void AppendMuzzleFlashQuads(
        const ActiveMuzzleFlash& fl,
        const glm::vec3& camRight,
        const glm::vec3& camUp,
        std::vector<VfxVertex>& dstVerts,
        std::vector<uint16_t>& dstIdx);
    void SubmitQuadBatch(
        bgfx::ViewId viewId,
        const Renderer& renderer,
        const std::vector<VfxVertex>& verts,
        const std::vector<uint16_t>& indices,
        bool additive) const;

    GpuModel m_unitBoxModel;
    GpuModel m_bulletModel;
    GpuModel m_shellModel;
    GpuModel m_debrisModel;

    bgfx::ProgramHandle m_vfxProgram = BGFX_INVALID_HANDLE;
    bgfx::TextureHandle m_vfxAtlasTex = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle u_vfxAtlas = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle u_vfxParams = BGFX_INVALID_HANDLE;
    bgfx::VertexLayout m_vfxLayout;

    std::vector<ActiveTracer> m_tracers;
    std::vector<ActiveMuzzleFlash> m_flashes;
    std::vector<ActiveParticle> m_particles;
    std::vector<ActiveExplosion> m_explosions;
    std::vector<ImpactDecal> m_decals;
    std::vector<FloorShell> m_floorShells;
    glm::vec3 m_fireLightPos{0.0f};
    float m_fireLightTimer = 0.0f;
    uint32_t m_seq = 1;

    struct SortedAlphaIdx {
        size_t idx = 0;
        float distSq = 0.0f;
    };
    mutable std::vector<VfxVertex> m_alphaVerts;
    mutable std::vector<uint16_t> m_alphaIdx;
    mutable std::vector<VfxVertex> m_addVerts;
    mutable std::vector<uint16_t> m_addIdx;
    mutable std::vector<SortedAlphaIdx> m_sortedAlpha;
};

} // namespace engine::renderer
