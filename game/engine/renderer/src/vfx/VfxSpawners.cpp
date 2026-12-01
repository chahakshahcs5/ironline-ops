#include "engine/renderer/VfxRenderer.hpp"
#include "vfx/VfxHelpers.hpp"

#include "engine/renderer/ShaderManager.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <glm/gtc/matrix_transform.hpp>

namespace engine::renderer {

using detail::kPi;
using detail::PackAbgr;
using detail::GetCellUvBounds;
using detail::BuildAlignedMatrix;

void VfxRenderer::SpawnTracer(
    const glm::vec3& start,
    const glm::vec3& end,
    const glm::vec4& color,
    float speedMps,
    uint8_t weaponCategory) {
    const glm::vec3 delta = end - start;
    const float len = glm::length(delta);
    if (len < 0.25f) return;

    ActiveTracer tr;
    tr.start = start;
    tr.dir = delta / len;
    tr.weaponCategory = weaponCategory;
    if (weaponCategory == 2) { // Sniper: hot ice-blue supersonic vapor streak
        tr.color = glm::vec4(0.75f, 0.92f, 1.0f, 1.0f);
        tr.streakLen = std::min(len, 12.0f);
        tr.fadeOut = 0.24f;
    } else if (weaponCategory == 5) { // LMG: bright crimson-orange heavy tracer
        tr.color = glm::vec4(1.0f, 0.36f, 0.14f, 1.0f);
        tr.streakLen = std::min(len, 9.5f);
        tr.fadeOut = 0.15f;
    } else if (weaponCategory == 3) { // Shotgun: clustered short orange-amber sparks
        tr.color = glm::vec4(1.0f, 0.58f, 0.18f, 1.0f);
        tr.streakLen = std::min(len, 4.5f);
        tr.fadeOut = 0.09f;
    } else if (weaponCategory == 1 || weaponCategory == 4) { // SMG / Pistol: snappy compact gold streak
        tr.color = glm::mix(color, glm::vec4(1.0f, 0.88f, 0.45f, 1.0f), 0.5f);
        tr.streakLen = std::min(len, 6.0f);
        tr.fadeOut = 0.095f;
    } else {
        tr.color = color;
        tr.streakLen = std::min(len * 0.92f, 8.8f);
        tr.fadeOut = 0.12f;
    }
    tr.totalDist = len;
    tr.travelDist = std::min(len * 0.18f, 1.4f);
    tr.speed = std::max(75.0f, speedMps);
    tr.fadeTimer = tr.fadeOut;
    tr.rollRad = static_cast<float>((++m_seq * 41u) % 360u) * 0.0174533f;
    tr.spawnContrail = (len > 4.0f || weaponCategory == 2);
    m_tracers.push_back(tr);
}

void VfxRenderer::SpawnMuzzleFlash(
    const glm::vec3& position,
    const glm::vec3& direction,
    bool silenced,
    float scale,
    uint8_t weaponCategory,
    bool isLocalViewmodel) {
    const glm::vec3 dir = (glm::length(direction) > 1e-4f) ? glm::normalize(direction) : glm::vec3(0.0f, 0.0f, -1.0f);
    if (!silenced) {
        const float catScale = [&]() {
            switch (weaponCategory) {
            case 2: return 1.55f; // Sniper heavy brake blast
            case 3: return 1.65f; // Shotgun wide roar fireball
            case 5: return 1.35f; // LMG heavy flash
            case 1: return 0.72f; // SMG compact
            case 4: return 0.68f; // Pistol crisp flash
            default: return 1.0f;
            }
        }();
        ActiveMuzzleFlash fl;
        fl.pos = position;
        fl.dir = dir;
        fl.rollRad = static_cast<float>((++m_seq * 53u) % 360u) * 0.0174533f;
        fl.scale = std::clamp(scale * catScale, 0.55f, 2.4f);
        fl.maxLife = (weaponCategory == 2 || weaponCategory == 3) ? 0.095f : 0.080f;
        fl.life = fl.maxLife;
        fl.weaponCategory = weaponCategory;
        fl.silenced = false;
        fl.isLocalViewmodel = isLocalViewmodel;
        m_flashes.push_back(fl);

        // Hot unburnt powder sparks ejecting from muzzle
        const int sparkCount = (weaponCategory == 3) ? 14 : (weaponCategory == 2 ? 10 : (weaponCategory == 5 ? 9 : 6));
        const glm::vec3 refUp = (std::abs(dir.y) < 0.95f) ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0);
        const glm::vec3 right = glm::normalize(glm::cross(refUp, dir));
        const glm::vec3 up = glm::cross(dir, right);
        for (int i = 0; i < sparkCount; ++i) {
            const float a = static_cast<float>((++m_seq * 89u) % 360u) * 0.0174533f;
            ActiveParticle sp;
            sp.pos = position + dir * (isLocalViewmodel ? 0.16f : 0.06f);
            const float spreadCone = (weaponCategory == 3) ? 4.2f : 1.8f;
            sp.vel = dir * (16.0f + static_cast<float>(i % 5) * 3.5f) + (right * std::cos(a) + up * std::sin(a)) * spreadCone;
            sp.colorStart = glm::vec4(1.0f, 0.90f, 0.56f, 0.96f);
            sp.colorEnd = glm::vec4(1.0f, 0.35f, 0.08f, 0.0f);
            sp.maxLife = (weaponCategory == 3) ? 0.15f : 0.11f;
            sp.life = sp.maxLife;
            sp.sizeStart = isLocalViewmodel ? 0.014f : ((weaponCategory == 5 || weaponCategory == 2) ? 0.032f : 0.022f);
            sp.sizeEnd = 0.006f;
            sp.emissive = 3.2f;
            sp.gravity = 6.0f;
            sp.drag = 4.0f;
            sp.atlasCell = 2;
            sp.additive = true;
            sp.alignToVel = true;
            sp.velStretch = 2.6f;
            m_particles.push_back(sp);
        }
    }
    if (!isLocalViewmodel) {
        SpawnMuzzleSmoke(position, dir, weaponCategory);
    } else {
        // Subtle crisp barrel-tip smoke wisp far enough downrange not to fog the crosshair
        ActiveParticle sm;
        sm.pos = position + dir * 0.14f;
        sm.vel = dir * 2.2f + glm::vec3(0.0f, 0.42f, 0.0f);
        sm.colorStart = glm::vec4(0.76f, 0.78f, 0.82f, 0.24f);
        sm.colorEnd = glm::vec4(0.62f, 0.64f, 0.68f, 0.0f);
        sm.maxLife = 0.42f;
        sm.life = sm.maxLife;
        sm.sizeStart = 0.045f;
        sm.sizeEnd = 0.16f;
        sm.emissive = 0.0f;
        sm.gravity = -0.55f;
        sm.drag = 2.4f;
        sm.rotRad = static_cast<float>((m_seq * 31u) % 360u) * 0.0174533f;
        sm.rotSpeedRad = 1.6f;
        sm.atlasCell = 0;
        m_particles.push_back(sm);
    }
}

void VfxRenderer::SpawnMuzzleSmoke(const glm::vec3& position, const glm::vec3& direction, uint8_t weaponCategory) {
    const glm::vec3 dir = (glm::length(direction) > 1e-4f) ? glm::normalize(direction) : glm::vec3(0.0f, 0.0f, -1.0f);
    const int count = (weaponCategory == 3) ? 6 : (weaponCategory == 2 || weaponCategory == 5 ? 4 : 2);
    for (int i = 0; i < count; ++i) {
        const float jitter = static_cast<float>(((++m_seq * 67u) % 100u)) * 0.01f - 0.5f;
        ActiveParticle sm;
        sm.pos = position + dir * (0.06f + 0.08f * static_cast<float>(i));
        sm.vel = dir * ((weaponCategory == 3 ? 2.4f : 1.4f) + 0.4f * static_cast<float>(i)) + glm::vec3(jitter * 0.5f, 0.48f + 0.16f * i, -jitter * 0.5f);
        sm.colorStart = (weaponCategory == 3) ? glm::vec4(0.68f, 0.70f, 0.74f, 0.62f) : glm::vec4(0.80f, 0.82f, 0.86f, 0.42f);
        sm.colorEnd = glm::vec4(0.62f, 0.64f, 0.68f, 0.0f);
        sm.maxLife = (weaponCategory == 3) ? 0.82f : (0.50f + 0.10f * static_cast<float>(i));
        sm.life = sm.maxLife;
        sm.sizeStart = (weaponCategory == 3) ? 0.22f : 0.14f;
        sm.sizeEnd = (weaponCategory == 3) ? 0.85f : 0.52f;
        sm.emissive = 0.0f;
        sm.gravity = -0.60f;
        sm.drag = 2.2f;
        sm.rotRad = static_cast<float>((m_seq * 31u) % 360u) * 0.0174533f;
        sm.rotSpeedRad = jitter * 2.2f;
        sm.atlasCell = 0;
        m_particles.push_back(sm);
    }
}

void VfxRenderer::SpawnMeleeSlash(const glm::vec3& position, const glm::vec3& rightDir, const glm::vec3& forwardDir) {
    ActiveParticle arc;
    arc.pos = position + forwardDir * 0.78f;
    arc.vel = forwardDir * 2.5f;
    arc.colorStart = glm::vec4(0.84f, 0.94f, 1.0f, 0.95f);
    arc.colorEnd = glm::vec4(0.35f, 0.72f, 1.0f, 0.0f);
    arc.maxLife = 0.16f;
    arc.life = arc.maxLife;
    arc.sizeStart = 0.56f;
    arc.sizeEnd = 0.78f;
    arc.emissive = 3.2f;
    arc.gravity = 0.0f;
    arc.drag = 4.0f;
    arc.rotRad = 0.35f;
    arc.rotSpeedRad = 8.0f;
    arc.atlasCell = 11; // slash_arc.png
    arc.additive = true;
    m_particles.push_back(arc);

    for (int i = -3; i <= 3; ++i) {
        const float t = static_cast<float>(i) / 3.0f;
        ActiveParticle sl;
        sl.pos = position + forwardDir * 0.55f + rightDir * (t * 0.22f);
        sl.vel = forwardDir * 4.5f + rightDir * (1.8f);
        sl.colorStart = glm::vec4(0.76f, 0.90f, 1.0f, 0.88f);
        sl.colorEnd = glm::vec4(0.35f, 0.65f, 0.95f, 0.0f);
        sl.maxLife = 0.14f;
        sl.life = sl.maxLife;
        sl.sizeStart = 0.045f;
        sl.sizeEnd = 0.012f;
        sl.emissive = 3.2f;
        sl.gravity = 0.0f;
        sl.drag = 6.0f;
        sl.atlasCell = 2;
        sl.additive = true;
        sl.alignToVel = true;
        sl.velStretch = 3.4f;
        m_particles.push_back(sl);
    }
}

void VfxRenderer::DrawPhysicalBullet(
    Renderer& renderer,
    const glm::vec3& position,
    const glm::vec3& direction,
    uint8_t weaponCategory,
    float rollRad) const {
    if (!m_bulletModel.IsValid()) return;
    glm::vec3 sc(0.026f, 0.026f, 0.14f);
    glm::vec4 tint(1.0f, 0.78f, 0.34f, 1.0f);
    float emissive = 1.15f;
    if (weaponCategory == 2) { // Sniper .338/.50 long sleek round
        sc = glm::vec3(0.032f, 0.032f, 0.22f);
        tint = glm::vec4(0.88f, 0.94f, 1.0f, 1.0f);
        emissive = 1.45f;
    } else if (weaponCategory == 3) { // Shotgun buckshot pellet
        sc = glm::vec3(0.030f, 0.030f, 0.045f);
        tint = glm::vec4(1.0f, 0.55f, 0.22f, 1.0f);
        emissive = 1.25f;
    } else if (weaponCategory == 5) { // LMG heavy tracer round
        sc = glm::vec3(0.030f, 0.030f, 0.17f);
        tint = glm::vec4(1.0f, 0.42f, 0.16f, 1.0f);
        emissive = 1.40f;
    } else if (weaponCategory == 1 || weaponCategory == 4) { // SMG / Pistol brass round
        sc = glm::vec3(0.024f, 0.024f, 0.10f);
        tint = glm::vec4(1.0f, 0.84f, 0.42f, 1.0f);
    }
    glm::mat4 bm = BuildAlignedMatrix(position, direction, sc);
    bm = glm::rotate(bm, rollRad, glm::vec3(0.0f, 0.0f, 1.0f));
    renderer.DrawTintedModel(m_bulletModel, bm, tint, emissive, false);
}

void VfxRenderer::SpawnBloodMist(const glm::vec3& position, const glm::vec3& normal, bool headshot) {
    const glm::vec3 n = (glm::length(normal) > 1e-4f) ? glm::normalize(normal) : glm::vec3(0.0f, 1.0f, 0.0f);
    const int puffs = headshot ? 4 : 2;
    for (int i = 0; i < puffs; ++i) {
        const float a = static_cast<float>((++m_seq * 59u) % 360u) * 0.0174533f;
        ActiveParticle mist;
        mist.pos = position + n * (0.04f + 0.04f * static_cast<float>(i));
        mist.vel = n * (1.4f + 0.45f * static_cast<float>(i)) + glm::vec3(std::cos(a) * 0.55f, 0.35f, std::sin(a) * 0.55f);
        mist.colorStart = headshot ? glm::vec4(0.68f, 0.06f, 0.05f, 0.72f) : glm::vec4(0.54f, 0.07f, 0.06f, 0.56f);
        mist.colorEnd = glm::vec4(0.26f, 0.03f, 0.03f, 0.0f);
        mist.maxLife = headshot ? 0.42f : 0.32f;
        mist.life = mist.maxLife;
        mist.sizeStart = headshot ? 0.22f : 0.15f;
        mist.sizeEnd = headshot ? 0.62f : 0.44f;
        mist.emissive = 0.05f;
        mist.gravity = 1.6f;
        mist.drag = 3.2f;
        mist.rotRad = a;
        mist.rotSpeedRad = (i % 2 == 0 ? 1.4f : -1.4f);
        mist.atlasCell = 7;
        m_particles.push_back(mist);
    }

    // Fast directional blood droplet streaks
    const int drops = headshot ? 10 : 5;
    for (int i = 0; i < drops; ++i) {
        const float a = static_cast<float>(i) * 1.13f + static_cast<float>((++m_seq) % 13u) * 0.45f;
        ActiveParticle p;
        p.pos = position;
        p.vel = n * (2.6f + (i % 3) * 1.2f) + glm::vec3(std::cos(a) * 2.1f, 0.9f + (i % 2) * 0.9f, std::sin(a) * 2.1f);
        p.colorStart = glm::vec4(0.62f, 0.04f, 0.04f, 0.90f);
        p.colorEnd = glm::vec4(0.32f, 0.02f, 0.02f, 0.0f);
        p.maxLife = 0.26f;
        p.life = p.maxLife;
        p.sizeStart = 0.045f;
        p.sizeEnd = 0.020f;
        p.emissive = 0.04f;
        p.gravity = 12.5f;
        p.drag = 1.2f;
        p.atlasCell = 2;
        p.alignToVel = true;
        p.velStretch = 2.6f;
        m_particles.push_back(p);
    }
}

void VfxRenderer::SpawnSparks(
    const glm::vec3& position,
    const glm::vec3& normal,
    const glm::vec4& color,
    int count) {
    const glm::vec3 n = (glm::length(normal) > 1e-4f) ? glm::normalize(normal) : glm::vec3(0.0f, 1.0f, 0.0f);
    const glm::vec3 refUp = (std::abs(n.y) < 0.95f) ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0);
    const glm::vec3 tangent = glm::normalize(glm::cross(refUp, n));
    const glm::vec3 bitangent = glm::cross(n, tangent);

    // Hot contact flash sprite
    {
        ActiveParticle flash;
        flash.pos = position + n * 0.025f;
        flash.vel = n * 0.2f;
        flash.colorStart = glm::vec4(1.0f, 0.95f, 0.82f, 0.95f);
        flash.colorEnd = glm::vec4(color.r, color.g, color.b, 0.0f);
        flash.maxLife = 0.065f;
        flash.life = flash.maxLife;
        flash.sizeStart = 0.16f;
        flash.sizeEnd = 0.28f;
        flash.emissive = 4.5f;
        flash.gravity = 0.0f;
        flash.atlasCell = 1;
        flash.additive = true;
        flash.rotRad = static_cast<float>((++m_seq * 47u) % 360u) * 0.0174533f;
        m_particles.push_back(flash);
    }

    for (int i = 0; i < count; ++i) {
        const float a = static_cast<float>(i) * 1.47f + static_cast<float>((++m_seq) % 19u) * 0.37f;
        const float speed = 4.5f + static_cast<float>((m_seq * 29u) % 65u) * 0.12f;
        const float spread = 0.45f + static_cast<float>(i % 3) * 0.32f;
        ActiveParticle p;
        p.pos = position + n * 0.03f;
        p.vel = glm::normalize(n + (tangent * std::cos(a) + bitangent * std::sin(a)) * spread) * speed;
        p.colorStart = glm::vec4(1.0f, 0.96f, 0.84f, 1.0f);
        p.colorEnd = glm::vec4(color.r * 0.95f, color.g * 0.42f, color.b * 0.12f, 0.0f);
        p.maxLife = 0.24f + static_cast<float>((m_seq * 13u) % 10u) * 0.025f;
        p.life = p.maxLife;
        p.sizeStart = (count >= 7) ? 0.044f : 0.034f;
        p.sizeEnd = 0.012f;
        p.emissive = 4.5f;
        p.gravity = 15.0f;
        p.drag = 1.4f;
        p.restitution = 0.55f;
        p.atlasCell = 2;
        p.additive = true;
        p.alignToVel = true;
        p.velStretch = 3.2f;
        m_particles.push_back(p);
    }
}

void VfxRenderer::SpawnImpact(
    const glm::vec3& position,
    const glm::vec3& normal,
    const glm::vec3& incomingDir,
    ImpactSurface surface,
    float intensity) {
    const glm::vec3 n = (glm::length(normal) > 1e-4f) ? glm::normalize(normal) : glm::vec3(0.0f, 1.0f, 0.0f);
    const glm::vec3 inDir = (glm::length(incomingDir) > 1e-4f) ? glm::normalize(incomingDir) : -n;
    const glm::vec3 refl = glm::normalize(glm::reflect(inDir, n));
    const glm::vec3 refUp = (std::abs(n.y) < 0.95f) ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0);
    const glm::vec3 tangent = glm::normalize(glm::cross(refUp, n));
    const glm::vec3 bitangent = glm::cross(n, tangent);
    const float sc = std::clamp(intensity, 0.5f, 2.0f);

    if (surface == ImpactSurface::Flesh) {
        SpawnBloodMist(position, n, sc > 1.15f);
        return;
    }

    if (surface == ImpactSurface::Armor) {
        SpawnSparks(position, glm::mix(n, refl, 0.45f), glm::vec4(0.32f, 0.82f, 1.0f, 1.0f), 10);
        return;
    }

    // Surface bullet-hole / gouge decal
    if (m_decals.size() >= 128) {
        m_decals.erase(m_decals.begin());
    }
    ImpactDecal decal;
    decal.pos = position + n * 0.018f;
    decal.normal = n;
    decal.rollRad = static_cast<float>((++m_seq * 71u) % 360u) * 0.0174533f;
    decal.maxLife = 16.0f;
    decal.life = decal.maxLife;
    if (surface == ImpactSurface::Metal) {
        decal.atlasCell = 5;
        decal.size = 0.18f * sc;
        decal.tint = glm::vec4(1.0f, 0.96f, 0.92f, 0.95f);
    } else if (surface == ImpactSurface::Wood) {
        decal.atlasCell = 4;
        decal.size = 0.20f * sc;
        decal.tint = glm::vec4(0.58f, 0.44f, 0.30f, 0.90f);
    } else if (surface == ImpactSurface::Sand) {
        decal.atlasCell = 4;
        decal.size = 0.28f * sc;
        decal.tint = glm::vec4(0.62f, 0.52f, 0.38f, 0.78f);
    } else {
        decal.atlasCell = 4;
        decal.size = 0.24f * sc;
        decal.tint = glm::vec4(0.95f, 0.95f, 0.95f, 0.95f);
    }
    m_decals.push_back(decal);

    if (surface == ImpactSurface::Metal) {
        SpawnSparks(position, glm::mix(n, refl, 0.4f), glm::vec4(1.0f, 0.72f, 0.24f, 1.0f), 14);
        // Thin metallic vapor puff
        ActiveParticle puff;
        puff.pos = position + n * 0.06f;
        puff.vel = n * 0.85f + glm::vec3(0.0f, 0.45f, 0.0f);
        puff.colorStart = glm::vec4(0.75f, 0.78f, 0.82f, 0.44f);
        puff.colorEnd = glm::vec4(0.60f, 0.62f, 0.65f, 0.0f);
        puff.maxLife = 0.55f;
        puff.life = puff.maxLife;
        puff.sizeStart = 0.18f * sc;
        puff.sizeEnd = 0.58f * sc;
        puff.gravity = -0.4f;
        puff.drag = 2.6f;
        puff.rotRad = decal.rollRad;
        puff.rotSpeedRad = 1.1f;
        puff.atlasCell = 0;
        m_particles.push_back(puff);
        return;
    }

    // Concrete / Wood / Sand: brief friction spark + multi-puff dust cloud + 3D debris chips
    SpawnSparks(position, n, glm::vec4(1.0f, 0.76f, 0.32f, 1.0f), surface == ImpactSurface::Concrete ? 5 : 2);

    const glm::vec4 dustCol = (surface == ImpactSurface::Sand)
        ? glm::vec4(0.84f, 0.72f, 0.52f, 0.72f)
        : (surface == ImpactSurface::Wood
            ? glm::vec4(0.76f, 0.62f, 0.42f, 0.65f)
            : glm::vec4(0.82f, 0.80f, 0.77f, 0.72f));

    for (int j = 0; j < 4; ++j) {
        const float a = static_cast<float>((++m_seq * 43u) % 360u) * 0.0174533f;
        ActiveParticle puff;
        puff.pos = position + n * (0.06f + 0.07f * static_cast<float>(j));
        puff.vel = n * (1.45f + 0.60f * static_cast<float>(j))
            + (tangent * std::cos(a) + bitangent * std::sin(a)) * 0.65f
            + glm::vec3(0.0f, 0.42f, 0.0f);
        puff.colorStart = dustCol;
        puff.colorEnd = glm::vec4(dustCol.r, dustCol.g, dustCol.b, 0.0f);
        puff.maxLife = 0.65f + 0.16f * static_cast<float>(j);
        puff.life = puff.maxLife;
        puff.sizeStart = (0.24f + 0.08f * static_cast<float>(j)) * sc;
        puff.sizeEnd = (0.88f + 0.22f * static_cast<float>(j)) * sc;
        puff.emissive = 0.0f;
        puff.gravity = -0.25f;
        puff.drag = 2.6f;
        puff.rotRad = a;
        puff.rotSpeedRad = (j % 2 == 0 ? 1.5f : -1.5f);
        puff.atlasCell = 0;
        m_particles.push_back(puff);
    }

    const int chipCount = (surface == ImpactSurface::Sand) ? 4 : 5;
    for (int c = 0; c < chipCount; ++c) {
        const float a = static_cast<float>(c) * 1.25f + static_cast<float>((++m_seq) % 17u) * 0.4f;
        ActiveParticle chip;
        chip.pos = position + n * 0.04f;
        chip.vel = n * (3.2f + (c % 3) * 1.4f)
            + (tangent * std::cos(a) + bitangent * std::sin(a)) * 2.4f
            + glm::vec3(0.0f, 1.4f, 0.0f);
        chip.colorStart = (surface == ImpactSurface::Wood)
            ? glm::vec4(0.66f, 0.48f, 0.28f, 1.0f)
            : ((surface == ImpactSurface::Sand)
                ? glm::vec4(0.76f, 0.64f, 0.46f, 1.0f)
                : glm::vec4(0.46f, 0.46f, 0.45f, 1.0f));
        chip.colorEnd = chip.colorStart;
        chip.maxLife = 0.55f + (c % 3) * 0.14f;
        chip.life = chip.maxLife;
        chip.sizeStart = 0.032f * sc;
        chip.sizeEnd = 0.024f * sc;
        chip.emissive = 0.0f;
        chip.gravity = 16.5f;
        chip.drag = 0.4f;
        chip.restitution = 0.35f;
        chip.isDebris = true;
        chip.rotEuler = glm::vec3(a, a * 0.7f, a * 1.3f);
        chip.rotVel = glm::vec3(11.0f, -9.0f, 14.0f);
        m_particles.push_back(chip);
    }
}

void VfxRenderer::SpawnRicochet(const glm::vec3& position, const glm::vec3& reflectedDir) {
    const glm::vec3 dir = (glm::length(reflectedDir) > 1e-4f)
        ? glm::normalize(reflectedDir)
        : glm::vec3(0.0f, 1.0f, 0.0f);
    SpawnTracer(position, position + dir * 18.0f, glm::vec4(1.0f, 0.72f, 0.24f, 1.0f), 195.0f);
    SpawnSparks(position, dir, glm::vec4(1.0f, 0.85f, 0.35f, 1.0f), 12);
}

void VfxRenderer::UpdateWeather(WeatherPreset preset, const glm::vec3& cameraPos, float dt, bool isSnow) {
    if (!isSnow && preset != WeatherPreset::OvercastRain && preset != WeatherPreset::DesertSandstorm) {
        return;
    }
    const int spawnCount = isSnow ? 14 : ((preset == WeatherPreset::OvercastRain) ? 18 : 10);
    for (int i = 0; i < spawnCount; ++i) {
        const float rx = static_cast<float>(((++m_seq * 73u) % 240u)) * 0.10f - 12.0f;
        const float rz = static_cast<float>(((m_seq * 137u) % 240u)) * 0.10f - 12.0f;
        ActiveParticle w;
        if (isSnow) {
            w.pos = cameraPos + glm::vec3(rx, 8.0f + static_cast<float>(i % 4) * 0.6f, rz);
            w.vel = glm::vec3(-2.6f, -3.4f, 1.8f);
            w.colorStart = glm::vec4(0.92f, 0.96f, 1.0f, 0.72f);
            w.colorEnd = glm::vec4(0.86f, 0.92f, 1.0f, 0.0f);
            w.maxLife = 1.9f;
            w.life = w.maxLife;
            w.sizeStart = 0.14f;
            w.sizeEnd = 0.11f;
            w.emissive = 0.2f;
            w.gravity = 0.0f;
            w.drag = 0.15f;
            w.rotRad = static_cast<float>((m_seq * 37u) % 360u) * 0.0174533f;
            w.rotSpeedRad = 1.8f;
            w.atlasCell = 10; // snowflake.png
            w.isWeather = true;
        } else if (preset == WeatherPreset::OvercastRain) {
            w.pos = cameraPos + glm::vec3(rx, 8.8f, rz);
            w.vel = glm::vec3(-1.6f, -21.0f, 0.9f);
            w.colorStart = glm::vec4(0.72f, 0.82f, 0.95f, 0.38f);
            w.colorEnd = glm::vec4(0.72f, 0.82f, 0.95f, 0.0f);
            w.maxLife = 0.56f;
            w.life = w.maxLife;
            w.sizeStart = 0.014f;
            w.sizeEnd = 0.014f;
            w.emissive = 0.55f;
            w.gravity = 0.0f;
            w.drag = 0.0f;
            w.atlasCell = 2;
            w.additive = true;
            w.alignToVel = true;
            w.velStretch = 22.0f;
            w.isWeather = true;
        } else {
            w.pos = cameraPos + glm::vec3(rx, 0.2f + static_cast<float>(i % 5) * 0.95f, rz);
            w.vel = glm::vec3(11.5f, -0.25f, 4.2f);
            w.colorStart = glm::vec4(0.84f, 0.70f, 0.48f, 0.28f);
            w.colorEnd = glm::vec4(0.84f, 0.70f, 0.48f, 0.0f);
            w.maxLife = 0.85f;
            w.life = w.maxLife;
            w.sizeStart = 0.65f;
            w.sizeEnd = 1.45f;
            w.emissive = 0.0f;
            w.gravity = 0.0f;
            w.drag = 0.1f;
            w.rotRad = static_cast<float>((m_seq * 37u) % 360u) * 0.0174533f;
            w.rotSpeedRad = 0.9f;
            w.atlasCell = 0;
            w.isWeather = true;
        }
        (void)dt;
        m_particles.push_back(w);
    }
}

void VfxRenderer::SpawnShellCasing(const glm::vec3& position, const glm::vec3& rightDir, const glm::vec3& upDir) {
    ActiveParticle sh;
    sh.pos = position;
    const float jitter = static_cast<float>((++m_seq * 37u) % 100u) * 0.01f;
    sh.vel = rightDir * (2.3f + jitter * 1.1f) + upDir * (1.9f + jitter * 0.7f);
    sh.colorStart = glm::vec4(0.92f, 0.76f, 0.28f, 1.0f);
    sh.colorEnd = sh.colorStart;
    sh.maxLife = 1.25f;
    sh.life = sh.maxLife;
    sh.sizeStart = 0.044f;
    sh.sizeEnd = 0.044f;
    sh.emissive = 0.15f;
    sh.gravity = 15.0f;
    sh.drag = 0.35f;
    sh.restitution = 0.48f;
    sh.isShell = true;
    sh.rotEuler = glm::vec3(jitter * 3.1f, jitter * 6.2f, 0.4f);
    sh.rotVel = glm::vec3(18.0f + jitter * 8.0f, 14.0f, 22.0f);
    m_particles.push_back(sh);
}

void VfxRenderer::SpawnExplosion(const glm::vec3& position, float maxRadius, float durationSec) {
    ActiveExplosion ex;
    ex.pos = position;
    ex.color = glm::vec4(1.0f, 0.52f, 0.14f, 1.0f);
    ex.maxLife = std::max(0.25f, durationSec);
    ex.life = ex.maxLife;
    ex.maxRadius = std::max(3.5f, maxRadius);
    m_explosions.push_back(ex);

    // Multi-layered turbulent fireball billows
    for (int f = 0; f < 6; ++f) {
        const float a = static_cast<float>(f) * 1.0472f + static_cast<float>((++m_seq) % 11u) * 0.2f;
        const float rOff = (f == 0) ? 0.0f : 0.45f;
        ActiveParticle fb;
        fb.pos = position + glm::vec3(std::cos(a) * rOff, 0.35f + 0.18f * (f % 3), std::sin(a) * rOff);
        fb.vel = glm::vec3(std::cos(a) * 1.6f, 2.2f + (f % 3) * 0.8f, std::sin(a) * 1.6f);
        fb.colorStart = glm::vec4(1.0f, 0.92f, 0.65f, 0.95f);
        fb.colorEnd = glm::vec4(0.95f, 0.24f, 0.04f, 0.0f);
        fb.maxLife = 0.34f + 0.06f * static_cast<float>(f % 3);
        fb.life = fb.maxLife;
        fb.sizeStart = maxRadius * 0.24f;
        fb.sizeEnd = maxRadius * 0.66f;
        fb.emissive = 4.2f;
        fb.gravity = -1.8f;
        fb.drag = 2.4f;
        fb.rotRad = a;
        fb.rotSpeedRad = (f % 2 == 0 ? 1.8f : -1.8f);
        fb.atlasCell = 1;
        fb.additive = true;
        m_particles.push_back(fb);
    }

    // High-speed bouncing glowing embers/shrapnel
    for (int i = 0; i < 24; ++i) {
        const float theta = static_cast<float>(i) * 0.5236f + static_cast<float>((++m_seq) % 7u) * 0.15f;
        const float spd = 6.5f + static_cast<float>(i % 5) * 1.8f;
        const float up = 4.2f + static_cast<float>(i % 4) * 2.4f;
        ActiveParticle p;
        p.pos = position + glm::vec3(0.0f, 0.25f, 0.0f);
        p.vel = glm::vec3(std::cos(theta) * spd, up, std::sin(theta) * spd);
        p.colorStart = glm::vec4(1.0f, 0.94f, 0.65f, 1.0f);
        p.colorEnd = glm::vec4(1.0f, 0.32f, 0.06f, 0.0f);
        p.maxLife = 0.58f + static_cast<float>(i % 4) * 0.09f;
        p.life = p.maxLife;
        p.sizeStart = 0.075f;
        p.sizeEnd = 0.018f;
        p.emissive = 4.5f;
        p.gravity = 16.0f;
        p.drag = 1.1f;
        p.restitution = 0.48f;
        p.atlasCell = 2;
        p.additive = true;
        p.alignToVel = true;
        p.velStretch = 3.0f;
        m_particles.push_back(p);
    }

    // Thick billowing soot smoke column + tumbling blast debris
    for (int s = 0; s < 10; ++s) {
        const float a = static_cast<float>(s) * 0.6283f;
        ActiveParticle sm;
        sm.pos = position + glm::vec3(std::cos(a) * 0.75f, 0.45f + (s % 3) * 0.35f, std::sin(a) * 0.75f);
        sm.vel = glm::vec3(std::cos(a) * 1.6f, 2.4f + (s % 4) * 0.65f, std::sin(a) * 1.6f);
        sm.colorStart = glm::vec4(0.22f, 0.21f, 0.22f, 0.82f);
        sm.colorEnd = glm::vec4(0.16f, 0.16f, 0.18f, 0.0f);
        sm.maxLife = 1.65f + (s % 3) * 0.25f;
        sm.life = sm.maxLife;
        sm.sizeStart = maxRadius * 0.28f;
        sm.sizeEnd = maxRadius * 0.78f;
        sm.emissive = 0.0f;
        sm.gravity = -0.65f;
        sm.drag = 1.6f;
        sm.rotRad = a;
        sm.rotSpeedRad = (s % 2 == 0 ? 0.9f : -0.9f);
        sm.atlasCell = 0;
        m_particles.push_back(sm);

        if (s < 7) {
            ActiveParticle deb;
            deb.pos = position + glm::vec3(0.0f, 0.25f, 0.0f);
            deb.vel = glm::vec3(std::cos(a + 0.3f) * 7.2f, 5.8f + (s % 3) * 2.2f, std::sin(a + 0.3f) * 7.2f);
            deb.colorStart = glm::vec4(0.24f, 0.21f, 0.19f, 1.0f);
            deb.colorEnd = deb.colorStart;
            deb.maxLife = 1.15f;
            deb.life = deb.maxLife;
            deb.sizeStart = 0.13f;
            deb.sizeEnd = 0.11f;
            deb.emissive = 0.0f;
            deb.gravity = 18.0f;
            deb.drag = 0.3f;
            deb.restitution = 0.38f;
            deb.isDebris = true;
            deb.rotEuler = glm::vec3(a, a * 1.3f, a * 0.7f);
            deb.rotVel = glm::vec3(9.0f, -12.0f, 7.0f);
            m_particles.push_back(deb);
        }
    }

    // Blast scorch crater on ground
    if (m_decals.size() >= 72) {
        m_decals.erase(m_decals.begin());
    }
    m_decals.push_back(ImpactDecal{
        glm::vec3(position.x, 0.022f, position.z),
        glm::vec3(0.0f, 1.0f, 0.0f),
        glm::vec4(0.35f, 0.33f, 0.32f, 0.90f),
        std::clamp(maxRadius * 0.55f, 1.2f, 3.8f),
        static_cast<float>((++m_seq * 19u) % 360u) * 0.0174533f,
        18.0f,
        18.0f,
        0.0f,
        4});
}

void VfxRenderer::SpawnSmokePlume(
    const glm::vec3& position,
    float radius,
    float durationSec,
    const glm::vec4& tint,
    bool corrosive) {
    const float dur = std::max(1.2f, durationSec);
    for (int i = 0; i < 14; ++i) {
        const float a = static_cast<float>(i) * 0.897f + static_cast<float>((++m_seq) % 13u) * 0.3f;
        const float ring = (i % 3) * (radius * 0.32f);
        ActiveParticle p;
        p.pos = position + glm::vec3(std::cos(a) * ring, 0.55f + (i % 4) * 0.46f, std::sin(a) * ring);
        p.vel = glm::vec3(std::cos(a) * 0.32f, 0.32f + (i % 3) * 0.12f, std::sin(a) * 0.32f);
        p.colorStart = tint;
        p.colorEnd = glm::vec4(tint.r * 0.9f, tint.g * 0.9f, tint.b * 0.9f, 0.0f);
        p.maxLife = dur;
        p.life = dur;
        p.sizeStart = radius * 0.58f;
        p.sizeEnd = radius * 1.18f;
        p.emissive = corrosive ? 0.35f : 0.0f;
        p.gravity = -0.05f;
        p.drag = 0.6f;
        p.rotRad = a;
        p.rotSpeedRad = (i % 2 == 0 ? 0.35f : -0.35f);
        p.atlasCell = (corrosive && (i % 3 == 0)) ? 9 : 0; // corrosive_bubble.png
        m_particles.push_back(p);
    }
}

void VfxRenderer::SpawnEmpBurst(const glm::vec3& position, float maxRadius) {
    ActiveExplosion ex;
    ex.pos = position;
    ex.color = glm::vec4(0.28f, 0.86f, 1.0f, 1.0f);
    ex.maxLife = 0.42f;
    ex.life = ex.maxLife;
    ex.maxRadius = std::max(3.0f, maxRadius);
    m_explosions.push_back(ex);

    for (int i = 0; i < 8; ++i) {
        const float a = static_cast<float>(i) * 0.7854f;
        ActiveParticle arc;
        arc.pos = position + glm::vec3(std::cos(a) * 0.4f, 0.45f, std::sin(a) * 0.4f);
        arc.vel = glm::vec3(std::cos(a) * 3.6f, 1.4f + (i % 3) * 0.6f, std::sin(a) * 3.6f);
        arc.colorStart = glm::vec4(0.45f, 0.92f, 1.0f, 0.96f);
        arc.colorEnd = glm::vec4(0.18f, 0.52f, 1.0f, 0.0f);
        arc.maxLife = 0.40f;
        arc.life = arc.maxLife;
        arc.sizeStart = maxRadius * 0.22f;
        arc.sizeEnd = maxRadius * 0.44f;
        arc.emissive = 4.2f;
        arc.gravity = 0.0f;
        arc.drag = 2.8f;
        arc.rotRad = a;
        arc.rotSpeedRad = 3.2f;
        arc.atlasCell = 8; // emp_arc.png
        arc.additive = true;
        m_particles.push_back(arc);
    }
}

void VfxRenderer::SpawnFlashBurst(const glm::vec3& position) {
    ActiveExplosion ex;
    ex.pos = position;
    ex.color = glm::vec4(0.88f, 0.96f, 1.0f, 1.0f);
    ex.maxLife = 0.28f;
    ex.life = ex.maxLife;
    ex.maxRadius = 4.2f;
    m_explosions.push_back(ex);

    for (int i = 0; i < 14; ++i) {
        const float a = static_cast<float>(i) * 0.4488f;
        ActiveParticle p;
        p.pos = position;
        p.vel = glm::vec3(std::cos(a) * 7.5f, 2.2f + (i % 3) * 1.1f, std::sin(a) * 7.5f);
        p.colorStart = glm::vec4(0.95f, 0.98f, 1.0f, 1.0f);
        p.colorEnd = glm::vec4(0.65f, 0.85f, 1.0f, 0.0f);
        p.maxLife = 0.22f;
        p.life = p.maxLife;
        p.sizeStart = 0.065f;
        p.sizeEnd = 0.015f;
        p.emissive = 5.0f;
        p.gravity = 8.0f;
        p.drag = 2.5f;
        p.atlasCell = 2;
        p.additive = true;
        p.alignToVel = true;
        p.velStretch = 3.2f;
        m_particles.push_back(p);
    }
}

void VfxRenderer::SpawnFirePool(const glm::vec3& position, float radius, float durationSec) {
    const float dur = std::max(0.5f, durationSec);
    m_fireLightPos = position + glm::vec3(0.0f, 0.65f, 0.0f);
    m_fireLightTimer = std::max(m_fireLightTimer, std::min(dur, 1.5f));
    for (int i = 0; i < 14; ++i) {
        const float a = static_cast<float>(i) * 0.785f + static_cast<float>((++m_seq) % 9u) * 0.25f;
        const float r = (0.12f + (i % 4) * 0.22f) * radius;
        ActiveParticle p;
        p.pos = position + glm::vec3(std::cos(a) * r, 0.22f, std::sin(a) * r);
        p.vel = glm::vec3(std::cos(a) * 0.16f, 0.85f + (i % 3) * 0.35f, std::sin(a) * 0.16f);
        p.colorStart = glm::vec4(1.0f, 0.78f, 0.26f, 0.90f);
        p.colorEnd = glm::vec4(0.95f, 0.22f, 0.04f, 0.0f);
        p.maxLife = std::min(dur, 0.78f);
        p.life = p.maxLife;
        p.sizeStart = 0.62f;
        p.sizeEnd = 1.05f;
        p.emissive = 3.6f;
        p.gravity = -0.85f;
        p.drag = 1.2f;
        p.rotRad = a;
        p.rotSpeedRad = (i % 2 == 0 ? 1.1f : -1.1f);
        p.atlasCell = 1;
        p.additive = true;
        m_particles.push_back(p);
    }
}


} // namespace engine::renderer
