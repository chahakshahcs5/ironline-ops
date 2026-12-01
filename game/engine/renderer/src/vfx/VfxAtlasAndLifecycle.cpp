#include "engine/renderer/VfxRenderer.hpp"
#include "vfx/VfxHelpers.hpp"

#include "engine/assets/ImageLoader.hpp"
#include "engine/assets/ModelData.hpp"
#include "engine/renderer/ShaderManager.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <glm/gtc/matrix_transform.hpp>

namespace engine::renderer {

using detail::kPi;
using detail::PackAbgr;
using detail::GetCellUvBounds;
using detail::BuildAlignedMatrix;

namespace {

constexpr float kTwoPi = 6.28318530f;

float Hash2(int x, int y, uint32_t seed) {
    uint32_t h = static_cast<uint32_t>(x * 374761393 + y * 668265263) ^ (seed * 1274126177u);
    h = (h ^ (h >> 13)) * 1274126177u;
    h ^= (h >> 16);
    return static_cast<float>(h & 0xFFFFu) / 65535.0f;
}

float ValueNoise(float x, float y, uint32_t seed) {
    const int ix = static_cast<int>(std::floor(x));
    const int iy = static_cast<int>(std::floor(y));
    const float fx = x - static_cast<float>(ix);
    const float fy = y - static_cast<float>(iy);
    const float ux = fx * fx * (3.0f - 2.0f * fx);
    const float uy = fy * fy * (3.0f - 2.0f * fy);
    const float a = Hash2(ix, iy, seed);
    const float b = Hash2(ix + 1, iy, seed);
    const float c = Hash2(ix, iy + 1, seed);
    const float d = Hash2(ix + 1, iy + 1, seed);
    return glm::mix(glm::mix(a, b, ux), glm::mix(c, d, ux), uy);
}

float FbmNoise(float x, float y, uint32_t seed, int octaves = 4) {
    float val = 0.0f;
    float amp = 0.5f;
    float freq = 1.0f;
    for (int o = 0; o < octaves; ++o) {
        val += amp * ValueNoise(x * freq, y * freq, seed + static_cast<uint32_t>(o * 19));
        freq *= 2.05f;
        amp *= 0.5f;
    }
    return val;
}

engine::assets::ModelData BuildUnitBoxModel() {
    engine::assets::ModelData model;
    model.sourcePath = "procedural:unit_box";
    engine::assets::MaterialData mat;
    mat.name = "unit_box_mat";
    mat.baseColorFactor = glm::vec4(1.0f);
    mat.metallicFactor = 0.08f;
    mat.roughnessFactor = 0.45f;
    model.materials.push_back(mat);

    struct FaceDef { glm::vec3 n, u, v; };
    const FaceDef faces[6] = {
        {{0, 0, 1}, {1, 0, 0}, {0, 1, 0}},
        {{0, 0, -1}, {-1, 0, 0}, {0, 1, 0}},
        {{1, 0, 0}, {0, 0, -1}, {0, 1, 0}},
        {{-1, 0, 0}, {0, 0, 1}, {0, 1, 0}},
        {{0, 1, 0}, {1, 0, 0}, {0, 0, -1}},
        {{0, -1, 0}, {1, 0, 0}, {0, 0, 1}},
    };

    engine::assets::PrimitiveData prim;
    prim.materialIndex = 0;
    for (int f = 0; f < 6; ++f) {
        const uint32_t base = static_cast<uint32_t>(prim.vertices.size());
        const auto& fd = faces[f];
        const glm::vec3 c = fd.n * 0.5f;
        const glm::vec3 p[4] = {
            c - fd.u * 0.5f - fd.v * 0.5f,
            c + fd.u * 0.5f - fd.v * 0.5f,
            c + fd.u * 0.5f + fd.v * 0.5f,
            c - fd.u * 0.5f + fd.v * 0.5f,
        };
        const glm::vec2 uv[4] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
        for (int k = 0; k < 4; ++k) {
            prim.vertices.push_back(engine::assets::VertexPNUV{p[k], fd.n, uv[k]});
        }
        prim.indices.push_back(base + 0);
        prim.indices.push_back(base + 1);
        prim.indices.push_back(base + 2);
        prim.indices.push_back(base + 0);
        prim.indices.push_back(base + 2);
        prim.indices.push_back(base + 3);
    }

    engine::assets::MeshInstanceData inst;
    inst.name = "unit_box";
    inst.worldTransform = glm::mat4(1.0f);
    inst.primitives.push_back(std::move(prim));
    model.instances.push_back(std::move(inst));
    model.aabbMin = glm::vec3(-0.5f);
    model.aabbMax = glm::vec3(0.5f);
    model.totalVertices = 24;
    model.totalIndices = 36;
    return model;
}

/// Builds a lathe-turned 3D mesh along the +Z axis (from z = -0.5 to z = +0.5).
engine::assets::ModelData BuildLatheModel(
    const char* name,
    const std::vector<std::pair<float, float>>& profileZRadius,
    const glm::vec4& baseColor,
    float metallic,
    float roughness,
    int slices = 12) {
    engine::assets::ModelData model;
    model.sourcePath = name;
    engine::assets::MaterialData mat;
    mat.name = name;
    mat.baseColorFactor = baseColor;
    mat.metallicFactor = metallic;
    mat.roughnessFactor = roughness;
    model.materials.push_back(mat);

    engine::assets::PrimitiveData prim;
    prim.materialIndex = 0;
    const int rings = static_cast<int>(profileZRadius.size());
    for (int r = 0; r < rings; ++r) {
        const float z = profileZRadius[r].first;
        const float rad = profileZRadius[r].second;
        const float prevZ = (r > 0) ? profileZRadius[r - 1].first : z;
        const float prevR = (r > 0) ? profileZRadius[r - 1].second : rad;
        const float nextZ = (r + 1 < rings) ? profileZRadius[r + 1].first : z;
        const float nextR = (r + 1 < rings) ? profileZRadius[r + 1].second : rad;
        const float dz = nextZ - prevZ;
        const float dr = nextR - prevR;
        const float v = static_cast<float>(r) / static_cast<float>(std::max(1, rings - 1));

        for (int s = 0; s <= slices; ++s) {
            const float u = static_cast<float>(s) / static_cast<float>(slices);
            const float ang = u * kTwoPi;
            const float ca = std::cos(ang);
            const float sa = std::sin(ang);
            glm::vec3 pos(ca * rad, sa * rad, z);
            glm::vec3 nrm = (rad < 1e-4f)
                ? glm::vec3(0.0f, 0.0f, (r == 0) ? -1.0f : 1.0f)
                : glm::normalize(glm::vec3(ca * dz, sa * dz, -dr));
            prim.vertices.push_back(engine::assets::VertexPNUV{pos, nrm, {u, v}});
        }
    }
    for (int r = 0; r < rings - 1; ++r) {
        for (int s = 0; s < slices; ++s) {
            const uint32_t a = static_cast<uint32_t>(r * (slices + 1) + s);
            const uint32_t b = a + static_cast<uint32_t>(slices + 1);
            prim.indices.push_back(a);
            prim.indices.push_back(b);
            prim.indices.push_back(a + 1);
            prim.indices.push_back(a + 1);
            prim.indices.push_back(b);
            prim.indices.push_back(b + 1);
        }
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

engine::assets::ModelData BuildDebrisChunkModel() {
    engine::assets::ModelData model;
    model.sourcePath = "procedural:debris";
    engine::assets::MaterialData mat;
    mat.name = "debris_mat";
    mat.baseColorFactor = glm::vec4(1.0f);
    mat.metallicFactor = 0.06f;
    mat.roughnessFactor = 0.85f;
    model.materials.push_back(mat);

    const glm::vec3 rawVerts[6] = {
        { 0.0f,  0.52f,  0.05f},
        { 0.48f,  0.04f,  0.34f},
        {-0.44f,  0.08f,  0.38f},
        {-0.38f, -0.06f, -0.45f},
        { 0.44f,  0.02f, -0.36f},
        { 0.04f, -0.48f, -0.04f},
    };
    const uint32_t tris[8][3] = {
        {0, 2, 1}, {0, 3, 2}, {0, 4, 3}, {0, 1, 4},
        {5, 1, 2}, {5, 2, 3}, {5, 3, 4}, {5, 4, 1},
    };
    engine::assets::PrimitiveData prim;
    prim.materialIndex = 0;
    for (int t = 0; t < 8; ++t) {
        const glm::vec3 a = rawVerts[tris[t][0]];
        const glm::vec3 b = rawVerts[tris[t][1]];
        const glm::vec3 c = rawVerts[tris[t][2]];
        const glm::vec3 n = glm::normalize(glm::cross(b - a, c - a));
        const uint32_t base = static_cast<uint32_t>(prim.vertices.size());
        prim.vertices.push_back({a, n, {0.0f, 0.0f}});
        prim.vertices.push_back({b, n, {1.0f, 0.0f}});
        prim.vertices.push_back({c, n, {0.5f, 1.0f}});
        prim.indices.push_back(base);
        prim.indices.push_back(base + 1);
        prim.indices.push_back(base + 2);
    }

    engine::assets::MeshInstanceData inst;
    inst.name = "debris";
    inst.primitives.push_back(std::move(prim));
    model.instances.push_back(std::move(inst));
    model.aabbMin = glm::vec3(-0.5f);
    model.aabbMax = glm::vec3(0.5f);
    model.totalVertices = model.instances[0].primitives[0].vertices.size();
    model.totalIndices = model.instances[0].primitives[0].indices.size();
    return model;
}

} // namespace

bool VfxRenderer::CreateAuthoredAtlas() {
    static constexpr const char* kSprites[12] = {
        "textures/vfx/smoke.png", "textures/vfx/fire.png",
        "textures/vfx/tracer.png", "textures/vfx/muzzle.png",
        "textures/vfx/scorch.png", "textures/vfx/metal_gouge.png",
        "textures/vfx/shockwave.png", "textures/vfx/blood_mist.png",
        "textures/vfx/emp_arc.png", "textures/vfx/corrosive_bubble.png",
        "textures/vfx/snowflake.png", "textures/vfx/slash_arc.png"
    };

    std::array<engine::assets::DecodedImage, 12> images;
    for (uint32_t i = 0; i < 12; ++i) {
        if (!engine::assets::LoadImageFromVfs(kSprites[i], images[i])) {
            return false;
        }
    }

    constexpr uint32_t kAtlasW = 1024;
    constexpr uint32_t kAtlasH = 768;
    constexpr uint32_t kCell = 256;
    std::vector<uint8_t> rgba(static_cast<size_t>(kAtlasW) * kAtlasH * 4u, 0);

    const auto sample = [](const engine::assets::DecodedImage& img, float fx, float fy, uint32_t channel) -> uint8_t {
        const float sx = std::clamp(fx, 0.0f, 1.0f) * static_cast<float>(std::max(1u, img.width - 1u));
        const float sy = std::clamp(fy, 0.0f, 1.0f) * static_cast<float>(std::max(1u, img.height - 1u));
        const uint32_t x0 = static_cast<uint32_t>(sx);
        const uint32_t y0 = static_cast<uint32_t>(sy);
        const uint32_t x1 = std::min(img.width - 1u, x0 + 1u);
        const uint32_t y1 = std::min(img.height - 1u, y0 + 1u);
        const float tx = sx - static_cast<float>(x0);
        const float ty = sy - static_cast<float>(y0);
        const auto at = [&](uint32_t x, uint32_t y) -> float {
            return static_cast<float>(img.rgba8[(static_cast<size_t>(y) * img.width + x) * 4u + channel]);
        };
        return static_cast<uint8_t>(std::clamp(
            glm::mix(glm::mix(at(x0, y0), at(x1, y0), tx),
                     glm::mix(at(x0, y1), at(x1, y1), tx), ty), 0.0f, 255.0f));
    };

    // Each 256x256 atlas cell holds four 128x128 flipbook frames - the same
    // authored sprite rotated and slightly contracted over its lifetime.
    constexpr uint32_t kFrame = 128;
    for (uint32_t cell = 0; cell < 12; ++cell) {
        const uint32_t cellX = (cell % 4u) * kCell;
        const uint32_t cellY = (cell / 4u) * kCell;
        const auto& img = images[cell];
        for (uint32_t frame = 0; frame < 4u; ++frame) {
            const uint32_t originX = cellX + (frame % 2u) * kFrame;
            const uint32_t originY = cellY + (frame / 2u) * kFrame;
            const float angle = static_cast<float>(frame) * 1.5707963f;
            const float ca = std::cos(angle);
            const float sa = std::sin(angle);
            const float contract = 1.0f - static_cast<float>(frame) * 0.08f;
            for (uint32_t py = 0; py < kFrame; ++py) {
                const float v = (static_cast<float>(py) + 0.5f) / static_cast<float>(kFrame);
                const float ny = v * 2.0f - 1.0f;
                for (uint32_t px = 0; px < kFrame; ++px) {
                    const float u = (static_cast<float>(px) + 0.5f) / static_cast<float>(kFrame);
                    const float nx = u * 2.0f - 1.0f;
                    const float rx = (nx * ca + ny * sa) / contract;
                    const float ry = (-nx * sa + ny * ca) / contract;
                    const float srcU = rx * 0.5f + 0.5f;
                    const float srcV = 1.0f - (ry * 0.5f + 0.5f); // PNG is top-down
                    const size_t dst = (static_cast<size_t>(originY + py) * kAtlasW + originX + px) * 4u;
                    rgba[dst + 0] = sample(img, srcU, srcV, 0);
                    rgba[dst + 1] = sample(img, srcU, srcV, 1);
                    rgba[dst + 2] = sample(img, srcU, srcV, 2);
                    rgba[dst + 3] = sample(img, srcU, srcV, 3);
                }
            }
        }
    }

    m_vfxAtlasTex = bgfx::createTexture2D(
        kAtlasW, kAtlasH, false, 1, bgfx::TextureFormat::RGBA8,
        BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP,
        bgfx::copy(rgba.data(), static_cast<uint32_t>(rgba.size())));
    return bgfx::isValid(m_vfxAtlasTex);
}

void VfxRenderer::CreateProceduralAtlas() {
    constexpr uint32_t kAtlasW = 1024;
    constexpr uint32_t kAtlasH = 768;
    constexpr uint32_t kCell = 256;
    std::vector<uint8_t> rgba(kAtlasW * kAtlasH * 4, 0);

    for (int cell = 0; cell < 12; ++cell) {
        const uint32_t cellX = static_cast<uint32_t>(cell % 4) * kCell;
        const uint32_t cellY = static_cast<uint32_t>(cell / 4) * kCell;
        for (uint32_t py = 0; py < kCell; ++py) {
            const float v = (static_cast<float>(py) + 0.5f) / static_cast<float>(kCell);
            const float ny = v * 2.0f - 1.0f;
            for (uint32_t px = 0; px < kCell; ++px) {
                const float u = (static_cast<float>(px) + 0.5f) / static_cast<float>(kCell);
                const float nx = u * 2.0f - 1.0f;
                const float r = std::sqrt(nx * nx + ny * ny);
                const float ang = std::atan2(ny, nx);

                glm::vec4 col(1.0f, 1.0f, 1.0f, 0.0f);

                if (cell == 0) {
                    // Cell 0: Volumetric Smoke / Dust Cloud
                    const float n1 = FbmNoise(u * 5.2f + 1.3f, v * 5.2f + 2.7f, 101u, 4);
                    const float n2 = FbmNoise(u * 10.4f + n1 * 1.4f, v * 10.4f - n1 * 1.2f, 211u, 3);
                    const float radial = std::pow(std::clamp(1.0f - r * 1.04f, 0.0f, 1.0f), 1.55f);
                    const float mask = std::clamp((radial * (0.58f + 0.85f * n1) - 0.06f) * 1.35f, 0.0f, 1.0f);
                    const float shade = std::clamp(0.76f + 0.16f * (-ny) + 0.14f * (n2 - 0.5f), 0.55f, 1.0f);
                    col = glm::vec4(shade, shade, shade, mask);
                } else if (cell == 1) {
                    // Cell 1: Turbulent Fireball / Plasma Billow
                    const float warp = FbmNoise(u * 6.0f, v * 6.0f, 307u, 4);
                    const float flame = FbmNoise(u * 11.0f + warp * 2.1f, v * 11.0f + warp * 1.7f, 409u, 4);
                    const float core = std::exp(-r * r * 3.8f);
                    const float edge = std::clamp(1.0f - r * 1.05f, 0.0f, 1.0f);
                    const float density = std::clamp(core * 0.95f + edge * flame * 1.15f - 0.12f, 0.0f, 1.0f);
                    const float heat = std::clamp(core * 0.85f + flame * 0.35f, 0.0f, 1.0f);
                    col = glm::vec4(1.0f, 0.45f + 0.52f * heat, 0.12f + 0.78f * heat * heat, density);
                } else if (cell == 2) {
                    // Cell 2: Tapered Ballistic Tracer / Spark Ribbon (tail u=0 -> tip u=1)
                    const float along = std::pow(std::clamp(u, 0.0f, 1.0f), 0.72f)
                        * std::clamp((1.0f - u) / 0.10f, 0.0f, 1.0f);
                    const float acrossCore = std::exp(-ny * ny * 26.0f);
                    const float acrossHalo = std::exp(-ny * ny * 5.2f) * 0.55f;
                    const float intensity = along * std::min(1.0f, acrossCore + acrossHalo);
                    const float hotTip = std::clamp(u * 0.65f + acrossCore * 0.55f, 0.0f, 1.0f);
                    col = glm::vec4(1.0f, 0.72f + 0.26f * hotTip, 0.30f + 0.65f * hotTip * hotTip, intensity);
                } else if (cell == 3) {
                    // Cell 3: Muzzle Flash Compensator Jet (nozzle u=0.05 -> tip u=0.96)
                    const float dU = std::clamp((u - 0.04f) / 0.92f, 0.0f, 1.0f);
                    const float jetWidth = 0.20f + 0.55f * dU * (1.0f - 0.38f * dU);
                    const float yn = std::abs(ny) / std::max(0.06f, jetWidth);
                    const float n = FbmNoise(u * 14.0f, v * 10.0f, 503u, 3);
                    const float jet = std::exp(-yn * yn * 2.2f) * std::sin(dU * kPi) * (0.65f + 0.55f * n);
                    // Lateral compensator port vents near u=0.22
                    const float sideU = (u - 0.22f) * 7.5f;
                    const float sideJet = std::exp(-sideU * sideU) * std::exp(-std::abs(ny) * 2.4f) * 0.55f;
                    const float alpha = std::clamp(jet + sideJet, 0.0f, 1.0f);
                    const float core = std::clamp(std::exp(-yn * yn * 6.0f) * (1.0f - dU * 0.55f), 0.0f, 1.0f);
                    col = glm::vec4(1.0f, 0.68f + 0.30f * core, 0.24f + 0.70f * core, alpha);
                } else if (cell == 4) {
                    // Cell 4: Concrete / Masonry Bullet Hole Crater Decal
                    const float angNoise = FbmNoise(std::cos(ang) * 3.5f + 4.0f, std::sin(ang) * 3.5f + 4.0f, 601u, 3);
                    const float crackWave = std::pow(std::abs(std::sin(ang * 3.0f + angNoise * 2.8f)), 18.0f);
                    const float rPerturb = r / (0.82f + 0.36f * angNoise);
                    const float hole = 1.0f - std::clamp((rPerturb - 0.18f) / 0.14f, 0.0f, 1.0f);
                    const float rim = std::exp(-std::pow((rPerturb - 0.30f) / 0.10f, 2.0f));
                    const float cracks = crackWave * std::clamp(1.0f - r / 0.85f, 0.0f, 1.0f) * std::clamp((r - 0.16f) / 0.08f, 0.0f, 1.0f);
                    const float dustHalo = std::exp(-r * r * 3.6f) * 0.45f * (0.65f + 0.5f * angNoise);
                    const float alpha = std::clamp(hole * 0.96f + rim * 0.68f + cracks * 0.75f + dustHalo, 0.0f, 1.0f);
                    const float lum = std::clamp(0.05f * hole + 0.52f * rim + 0.12f * cracks + 0.62f * dustHalo, 0.03f, 0.72f);
                    col = glm::vec4(lum, lum * 0.98f, lum * 0.95f, alpha);
                } else if (cell == 5) {
                    // Cell 5: Metal Gouge & Heat Scorch Decal
                    const float n = FbmNoise(u * 9.0f, v * 9.0f, 709u, 3);
                    const float core = 1.0f - std::clamp((r - 0.14f) / 0.12f, 0.0f, 1.0f);
                    const float shearedRim = std::exp(-std::pow((r - 0.25f) / 0.06f, 2.0f)) * (0.6f + 0.6f * n);
                    const float scorch = std::exp(-r * r * 5.5f) * 0.72f;
                    const float alpha = std::clamp(core * 0.94f + shearedRim * 0.82f + scorch, 0.0f, 1.0f);
                    const glm::vec3 cCore(0.06f, 0.06f, 0.07f);
                    const glm::vec3 cRim(0.84f, 0.86f, 0.90f);
                    const glm::vec3 cScorch(0.16f, 0.14f, 0.13f);
                    glm::vec3 rgb = glm::mix(cScorch, cRim, std::clamp(shearedRim, 0.0f, 1.0f));
                    rgb = glm::mix(rgb, cCore, std::clamp(core, 0.0f, 1.0f));
                    col = glm::vec4(rgb, alpha);
                } else if (cell == 6) {
                    // Cell 6: Blast Shockwave Pressure Ring
                    const float n = FbmNoise(std::cos(ang) * 4.5f + 5.0f, std::sin(ang) * 4.5f + 5.0f, 811u, 3);
                    const float ring = std::exp(-std::pow((r - 0.76f) / 0.095f, 2.0f));
                    const float wake = std::exp(-std::pow((r - 0.60f) / 0.14f, 2.0f)) * 0.45f * (0.5f + 0.7f * n);
                    const float alpha = std::clamp((ring + wake) * std::clamp((1.0f - r) / 0.08f, 0.0f, 1.0f), 0.0f, 1.0f);
                    col = glm::vec4(1.0f, 0.88f, 0.72f, alpha);
                } else if (cell == 7) {
                    // Cell 7: Blood Aerosol Mist & Micro-Droplet Spray
                    const float n1 = FbmNoise(u * 8.0f, v * 8.0f, 919u, 4);
                    const float n2 = FbmNoise(u * 22.0f + 7.1f, v * 22.0f + 3.4f, 947u, 2);
                    const float mist = std::exp(-r * r * 4.6f) * (0.45f + 0.65f * n1);
                    const float droplets = (n2 > 0.68f ? (n2 - 0.68f) * 3.1f : 0.0f) * std::clamp(1.0f - r * 1.05f, 0.0f, 1.0f);
                    const float alpha = std::clamp(mist * 0.72f + droplets, 0.0f, 1.0f);
                    const float dark = 0.42f + 0.48f * n1;
                    col = glm::vec4(0.68f * dark, 0.05f * dark, 0.04f * dark, alpha);
                } else if (cell == 8) {
                    // Cell 8: EMP Electric Discharge Ring
                    const float bolt = std::pow(std::abs(std::sin(ang * 5.0f + FbmNoise(u * 12.0f, v * 12.0f, 991u, 3) * 4.0f)), 10.0f);
                    const float ring = std::exp(-std::pow((r - 0.65f) / 0.14f, 2.0f));
                    col = glm::vec4(0.35f, 0.85f, 1.0f, std::clamp(ring + bolt * 0.65f, 0.0f, 1.0f));
                } else {
                    // Cells 9..11 fallback soft puff/arc
                    const float soft = std::exp(-r * r * 4.0f);
                    col = glm::vec4(0.88f, 0.96f, 1.0f, soft);
                }

                const size_t dst = (static_cast<size_t>(cellY + py) * kAtlasW + (cellX + px)) * 4;
                rgba[dst + 0] = static_cast<uint8_t>(std::clamp(col.r, 0.0f, 1.0f) * 255.0f + 0.5f);
                rgba[dst + 1] = static_cast<uint8_t>(std::clamp(col.g, 0.0f, 1.0f) * 255.0f + 0.5f);
                rgba[dst + 2] = static_cast<uint8_t>(std::clamp(col.b, 0.0f, 1.0f) * 255.0f + 0.5f);
                rgba[dst + 3] = static_cast<uint8_t>(std::clamp(col.a, 0.0f, 1.0f) * 255.0f + 0.5f);
            }
        }
    }

    m_vfxAtlasTex = bgfx::createTexture2D(
        kAtlasW, kAtlasH, false, 1, bgfx::TextureFormat::RGBA8,
        BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP,
        bgfx::copy(rgba.data(), static_cast<uint32_t>(rgba.size())));
}

bool VfxRenderer::Init() {
    m_unitBoxModel.Upload(BuildUnitBoxModel());

    // Lathe-turned 3D copper-jacketed spitzer bullet (boattail -> bearing cylinder -> ogive tip along +Z)
    m_bulletModel.Upload(BuildLatheModel(
        "procedural:spitzer_bullet",
        {
            {-0.50f, 0.0f},
            {-0.48f, 0.32f},
            {-0.32f, 0.50f},
            { 0.06f, 0.50f},
            { 0.28f, 0.36f},
            { 0.44f, 0.14f},
            { 0.50f, 0.0f},
        },
        glm::vec4(0.90f, 0.58f, 0.26f, 1.0f),
        0.88f, 0.22f, 10));

    // Lathe-turned 3D brass cartridge shell casing with extractor rim and bottleneck
    m_shellModel.Upload(BuildLatheModel(
        "procedural:brass_shell",
        {
            {-0.50f, 0.0f},
            {-0.49f, 0.50f},
            {-0.44f, 0.50f},
            {-0.42f, 0.38f},
            {-0.38f, 0.48f},
            { 0.24f, 0.45f},
            { 0.36f, 0.34f},
            { 0.49f, 0.34f},
            { 0.50f, 0.28f},
            { 0.42f, 0.0f},
        },
        glm::vec4(0.90f, 0.74f, 0.28f, 1.0f),
        0.92f, 0.24f, 10));

    m_debrisModel.Upload(BuildDebrisChunkModel());

    m_vfxLayout.begin()
        .add(bgfx::Attrib::Position, 3, bgfx::AttribType::Float)
        .add(bgfx::Attrib::TexCoord0, 4, bgfx::AttribType::Float)
        .add(bgfx::Attrib::Color0, 4, bgfx::AttribType::Uint8, true)
        .end();

    m_vfxProgram = ShaderManager::LoadProgram("vs_vfx", "fs_vfx");
    u_vfxAtlas = bgfx::createUniform("s_vfxAtlas", bgfx::UniformType::Sampler);
    u_vfxParams = bgfx::createUniform("u_vfxParams", bgfx::UniformType::Vec4);
    if (!CreateAuthoredAtlas()) {
        CreateProceduralAtlas();
    }

    return m_unitBoxModel.IsValid() && bgfx::isValid(m_vfxProgram) && bgfx::isValid(m_vfxAtlasTex);
}

void VfxRenderer::Shutdown() {
    Clear();
    m_unitBoxModel.Destroy();
    m_bulletModel.Destroy();
    m_shellModel.Destroy();
    m_debrisModel.Destroy();

    if (bgfx::isValid(m_vfxAtlasTex)) {
        bgfx::destroy(m_vfxAtlasTex);
        m_vfxAtlasTex = BGFX_INVALID_HANDLE;
    }
    if (bgfx::isValid(u_vfxAtlas)) {
        bgfx::destroy(u_vfxAtlas);
        u_vfxAtlas = BGFX_INVALID_HANDLE;
    }
    if (bgfx::isValid(u_vfxParams)) {
        bgfx::destroy(u_vfxParams);
        u_vfxParams = BGFX_INVALID_HANDLE;
    }
    if (bgfx::isValid(m_vfxProgram)) {
        bgfx::destroy(m_vfxProgram);
        m_vfxProgram = BGFX_INVALID_HANDLE;
    }
}

void VfxRenderer::Clear() {
    m_tracers.clear();
    m_flashes.clear();
    m_particles.clear();
    m_explosions.clear();
    m_decals.clear();
    m_floorShells.clear();
    m_fireLightTimer = 0.0f;
}


} // namespace engine::renderer
