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

void VfxRenderer::Update(float dt, const RaycastFn& raycast) {
    for (auto it = m_tracers.begin(); it != m_tracers.end();) {
        if (it->justSpawned) {
            it->justSpawned = false;
            ++it;
            continue;
        }
        if (it->travelDist < it->totalDist) {
            const float prevDist = it->travelDist;
            it->travelDist = std::min(it->totalDist, it->travelDist + it->speed * dt);
            it->rollRad += 26.0f * dt;
            if (it->spawnContrail) {
                it->contrailAccum += (it->travelDist - prevDist);
                if (it->contrailAccum >= 2.2f && m_particles.size() < 320) {
                    it->contrailAccum = 0.0f;
                    ActiveParticle wisp;
                    wisp.pos = it->start + it->dir * it->travelDist;
                    wisp.vel = glm::vec3(0.0f, 0.18f, 0.0f);
                    wisp.colorStart = glm::vec4(0.84f, 0.86f, 0.90f, 0.16f);
                    wisp.colorEnd = glm::vec4(0.72f, 0.74f, 0.78f, 0.0f);
                    wisp.maxLife = 0.45f;
                    wisp.life = wisp.maxLife;
                    wisp.sizeStart = 0.06f;
                    wisp.sizeEnd = 0.24f;
                    wisp.gravity = -0.15f;
                    wisp.drag = 2.0f;
                    wisp.rotRad = it->rollRad;
                    wisp.rotSpeedRad = 0.8f;
                    wisp.atlasCell = 0;
                    m_particles.push_back(wisp);
                }
            }
            ++it;
        } else {
            it->fadeTimer -= dt;
            if (it->fadeTimer <= 0.0f) it = m_tracers.erase(it);
            else ++it;
        }
    }

    for (auto it = m_flashes.begin(); it != m_flashes.end();) {
        if (it->justSpawned) {
            it->justSpawned = false;
            ++it;
            continue;
        }
        it->life -= dt;
        if (it->life <= 0.0f) it = m_flashes.erase(it);
        else ++it;
    }

    for (auto it = m_particles.begin(); it != m_particles.end();) {
        it->life -= dt;
        if (it->life <= 0.0f) {
            it = m_particles.erase(it);
            continue;
        }

        it->vel.y -= it->gravity * dt;
        if (it->drag > 0.0f) {
            it->vel *= std::exp(-it->drag * dt);
        }
        it->rotRad += it->rotSpeedRad * dt;
        it->rotEuler += it->rotVel * dt;

        const glm::vec3 step = it->vel * dt;
        const float stepLen = glm::length(step);
        bool collided = false;
        glm::vec3 hitPt(0.0f);
        glm::vec3 hitNrm(0.0f, 1.0f, 0.0f);

        const bool canCollide = !it->isWeather && (it->isShell || it->isDebris || it->alignToVel) && stepLen > 1e-4f;
        if (canCollide && raycast) {
            if (raycast(it->pos, step / stepLen, stepLen, hitPt, hitNrm)) {
                collided = true;
            }
        }

        if (collided) {
            it->pos = hitPt + hitNrm * 0.018f;
            const float vn = glm::dot(it->vel, hitNrm);
            if (vn < 0.0f) {
                it->vel = (it->vel - (1.0f + it->restitution) * vn * hitNrm) * 0.78f;
                it->rotVel *= 0.65f;
            }
            if (it->isShell && std::abs(it->vel.y) < 0.85f && hitNrm.y > 0.7f) {
                if (m_floorShells.size() >= 64) {
                    m_floorShells.erase(m_floorShells.begin());
                }
                m_floorShells.push_back(FloorShell{it->pos, it->rotEuler.y, 12.0f});
                it = m_particles.erase(it);
                continue;
            }
        } else {
            it->pos += step;
            if (canCollide && it->pos.y < 0.02f && it->vel.y < 0.0f) {
                it->pos.y = 0.02f;
                if (it->isShell && std::abs(it->vel.y) < 0.85f) {
                    if (m_floorShells.size() >= 64) {
                        m_floorShells.erase(m_floorShells.begin());
                    }
                    m_floorShells.push_back(FloorShell{it->pos, it->rotEuler.y, 12.0f});
                    it = m_particles.erase(it);
                    continue;
                }
                it->vel.y *= -it->restitution;
                it->vel.x *= 0.74f;
                it->vel.z *= 0.74f;
                it->rotVel *= 0.65f;
            }
        }
        ++it;
    }

    for (auto it = m_explosions.begin(); it != m_explosions.end();) {
        if (it->justSpawned) {
            it->justSpawned = false;
            ++it;
            continue;
        }
        it->life -= dt;
        if (it->life <= 0.0f) it = m_explosions.erase(it);
        else ++it;
    }
    for (auto it = m_decals.begin(); it != m_decals.end();) {
        it->life -= dt;
        it->age += dt;
        if (it->life <= 0.0f) it = m_decals.erase(it);
        else ++it;
    }
    for (auto it = m_floorShells.begin(); it != m_floorShells.end();) {
        it->life -= dt;
        if (it->life <= 0.0f) it = m_floorShells.erase(it);
        else ++it;
    }
    m_fireLightTimer = std::max(0.0f, m_fireLightTimer - dt);
}

void VfxRenderer::SubmitQuadBatch(
    bgfx::ViewId viewId,
    const Renderer& renderer,
    const std::vector<VfxVertex>& verts,
    const std::vector<uint16_t>& indices,
    bool additive) const {
    if (verts.empty() || indices.empty() || !bgfx::isValid(m_vfxProgram) || !bgfx::isValid(m_vfxAtlasTex)) {
        return;
    }
    const uint32_t vCount = static_cast<uint32_t>(verts.size());
    const uint32_t iCount = static_cast<uint32_t>(indices.size());
    if (bgfx::getAvailTransientVertexBuffer(vCount, m_vfxLayout) < vCount ||
        bgfx::getAvailTransientIndexBuffer(iCount, false) < iCount) {
        return;
    }

    bgfx::TransientVertexBuffer tvb{};
    bgfx::TransientIndexBuffer tib{};
    bgfx::allocTransientVertexBuffer(&tvb, vCount, m_vfxLayout);
    bgfx::allocTransientIndexBuffer(&tib, iCount, false);
    std::memcpy(tvb.data, verts.data(), vCount * sizeof(VfxVertex));
    std::memcpy(tib.data, indices.data(), iCount * sizeof(uint16_t));

    const float vfxParams[4]{additive ? 1.0f : 0.0f, 1.0f, 0.0f, 0.0f};
    renderer.BindVfxSceneUniforms();
    bgfx::setUniform(u_vfxParams, vfxParams);
    bgfx::setTexture(0, u_vfxAtlas, m_vfxAtlasTex);
    bgfx::setVertexBuffer(0, &tvb);
    bgfx::setIndexBuffer(&tib);

    const uint64_t blend = additive
        ? BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_SRC_ALPHA, BGFX_STATE_BLEND_ONE)
        : BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_SRC_ALPHA, BGFX_STATE_BLEND_INV_SRC_ALPHA);
    bgfx::setState(
        BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A |
        BGFX_STATE_DEPTH_TEST_LEQUAL | blend | BGFX_STATE_MSAA);
    bgfx::submit(viewId, m_vfxProgram);
}

void VfxRenderer::Render(Renderer& renderer) const {
    const glm::vec3 camPos = renderer.CurrentCameraPos();
    const glm::vec3 camRight = renderer.CurrentCameraRight();
    const glm::vec3 camUp = renderer.CurrentCameraUp();
    constexpr bgfx::ViewId kSceneView = 1;

    // 1. Solid 3D PBR physical meshes: spent floor shells, airborne shells, debris chunks, and flying spitzer bullets
    const GpuModel& shellMesh = m_shellModel.IsValid() ? m_shellModel : m_unitBoxModel;
    if (shellMesh.IsValid()) {
        for (const auto& sh : m_floorShells) {
            const float fade = std::clamp(sh.life / 2.0f, 0.0f, 1.0f);
            glm::mat4 m = glm::translate(glm::mat4(1.0f), sh.pos);
            m = glm::rotate(m, sh.yawRad, glm::vec3(0.0f, 1.0f, 0.0f));
            m = glm::scale(m, glm::vec3(0.011f, 0.011f, 0.044f) * fade);
            renderer.DrawTintedModel(shellMesh, m, glm::vec4(0.90f, 0.74f, 0.28f, 1.0f), 0.05f, false);
        }
    }

    for (const auto& pt : m_particles) {
        if (pt.isShell && shellMesh.IsValid()) {
            glm::mat4 m = glm::translate(glm::mat4(1.0f), pt.pos);
            m = glm::rotate(m, pt.rotEuler.y, glm::vec3(0.0f, 1.0f, 0.0f));
            m = glm::rotate(m, pt.rotEuler.x, glm::vec3(1.0f, 0.0f, 0.0f));
            m = glm::rotate(m, pt.rotEuler.z, glm::vec3(0.0f, 0.0f, 1.0f));
            m = glm::scale(m, glm::vec3(0.012f, 0.012f, 0.046f));
            renderer.DrawTintedModel(shellMesh, m, pt.colorStart, 0.1f, false);
        } else if (pt.isDebris && m_debrisModel.IsValid()) {
            const float t = std::clamp(pt.life / std::max(0.001f, pt.maxLife), 0.0f, 1.0f);
            const float sz = glm::mix(pt.sizeEnd, pt.sizeStart, t) * std::min(1.0f, t * 4.0f);
            glm::mat4 m = glm::translate(glm::mat4(1.0f), pt.pos);
            m = glm::rotate(m, pt.rotEuler.y, glm::vec3(0.0f, 1.0f, 0.0f));
            m = glm::rotate(m, pt.rotEuler.x, glm::vec3(1.0f, 0.0f, 0.0f));
            m = glm::rotate(m, pt.rotEuler.z, glm::vec3(0.0f, 0.0f, 1.0f));
            m = glm::scale(m, glm::vec3(sz));
            renderer.DrawTintedModel(m_debrisModel, m, pt.colorStart, 0.0f, true);
        }
    }

    if (m_bulletModel.IsValid()) {
        for (const auto& tr : m_tracers) {
            if (tr.travelDist >= tr.totalDist) continue;
            const glm::vec3 headPos = tr.start + tr.dir * tr.travelDist;
            glm::mat4 bm = BuildAlignedMatrix(headPos, tr.dir, glm::vec3(0.024f, 0.024f, 0.135f));
            bm = glm::rotate(bm, tr.rollRad, glm::vec3(0.0f, 0.0f, 1.0f));
            renderer.DrawTintedModel(m_bulletModel, bm, glm::vec4(1.0f, 0.74f, 0.32f, 1.0f), 1.05f, false);
        }
    }

    if (!bgfx::isValid(m_vfxProgram) || !bgfx::isValid(m_vfxAtlasTex)) {
        return;
    }

    m_alphaVerts.clear();
    m_alphaIdx.clear();
    m_addVerts.clear();
    m_addIdx.clear();
    if (m_alphaVerts.capacity() < 4096) m_alphaVerts.reserve(4096);
    if (m_alphaIdx.capacity() < 6144) m_alphaIdx.reserve(6144);
    if (m_addVerts.capacity() < 2048) m_addVerts.reserve(2048);
    if (m_addIdx.capacity() < 3072) m_addIdx.reserve(3072);
    auto& alphaVerts = m_alphaVerts;
    auto& alphaIdx = m_alphaIdx;
    auto& addVerts = m_addVerts;
    auto& addIdx = m_addIdx;

    auto pushQuad = [&](
        std::vector<VfxVertex>& verts,
        std::vector<uint16_t>& idx,
        const glm::vec3& p0,
        const glm::vec3& p1,
        const glm::vec3& p2,
        const glm::vec3& p3,
        uint8_t cell,
        const glm::vec4& col,
        float hdrBoost) {
        if (verts.size() + 4 >= 65000) return;
        float u0, v0, u1, v1;
        GetCellUvBounds(cell, u0, v0, u1, v1);
        const uint32_t abgr = PackAbgr(col);
        const uint16_t base = static_cast<uint16_t>(verts.size());
        verts.push_back({p0.x, p0.y, p0.z, u0, v0, hdrBoost, 0.0f, abgr});
        verts.push_back({p1.x, p1.y, p1.z, u1, v0, hdrBoost, 0.0f, abgr});
        verts.push_back({p2.x, p2.y, p2.z, u1, v1, hdrBoost, 0.0f, abgr});
        verts.push_back({p3.x, p3.y, p3.z, u0, v1, hdrBoost, 0.0f, abgr});
        idx.push_back(base + 0); idx.push_back(base + 1); idx.push_back(base + 2);
        idx.push_back(base + 0); idx.push_back(base + 2); idx.push_back(base + 3);
    };

    auto pushBillboard = [&](
        std::vector<VfxVertex>& verts,
        std::vector<uint16_t>& idx,
        const glm::vec3& center,
        float halfSize,
        float rotRad,
        uint8_t cell,
        const glm::vec4& col,
        float hdrBoost) {
        const float c = std::cos(rotRad);
        const float s = std::sin(rotRad);
        const glm::vec3 r = (camRight * c + camUp * s) * halfSize;
        const glm::vec3 u = (camUp * c - camRight * s) * halfSize;
        pushQuad(verts, idx, center - r - u, center + r - u, center + r + u, center - r + u, cell, col, hdrBoost);
    };

    auto pushRibbon = [&](
        std::vector<VfxVertex>& verts,
        std::vector<uint16_t>& idx,
        const glm::vec3& tailPos,
        const glm::vec3& headPos,
        float halfWidth,
        uint8_t cell,
        const glm::vec4& col,
        float hdrBoost) {
        const glm::vec3 seg = headPos - tailPos;
        const float segLen = glm::length(seg);
        if (segLen < 1e-4f) return;
        const glm::vec3 dir = seg / segLen;
        const glm::vec3 mid = (tailPos + headPos) * 0.5f;
        glm::vec3 toCam = camPos - mid;
        if (glm::length(toCam) < 1e-4f) toCam = camUp;
        glm::vec3 side = glm::cross(dir, glm::normalize(toCam));
        const float sLen = glm::length(side);
        if (sLen < 1e-4f) side = camRight;
        else side /= sLen;
        side *= halfWidth;
        pushQuad(verts, idx, tailPos - side, headPos - side, headPos + side, tailPos + side, cell, col, hdrBoost);
    };

    // 2. Surface impact decals (alpha-blended) + fresh cooling ember glow (additive)
    for (const auto& dc : m_decals) {
        const float fade = std::clamp(dc.life / 2.5f, 0.0f, 1.0f);
        const glm::vec3 n = glm::normalize(dc.normal);
        const glm::vec3 refUp = (std::abs(n.y) < 0.99f) ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0);
        const glm::vec3 tBase = glm::normalize(glm::cross(refUp, n));
        const glm::vec3 bBase = glm::cross(n, tBase);
        const float c = std::cos(dc.rollRad);
        const float s = std::sin(dc.rollRad);
        const float hs = dc.size * 0.5f;
        const glm::vec3 u = (tBase * c + bBase * s) * hs;
        const glm::vec3 v = (bBase * c - tBase * s) * hs;
        glm::vec4 col = dc.tint;
        col.a *= fade;
        pushQuad(alphaVerts, alphaIdx, dc.pos - u - v, dc.pos + u - v, dc.pos + u + v, dc.pos - u + v, dc.atlasCell, col, 0.0f);

        if (dc.age < 0.35f) {
            const float heat = 1.0f - (dc.age / 0.35f);
            pushQuad(
                addVerts, addIdx,
                dc.pos - u * 0.35f - v * 0.35f + n * 0.004f,
                dc.pos + u * 0.35f - v * 0.35f + n * 0.004f,
                dc.pos + u * 0.35f + v * 0.35f + n * 0.004f,
                dc.pos - u * 0.35f + v * 0.35f + n * 0.004f,
                1,
                glm::vec4(1.0f, 0.42f, 0.10f, heat * 0.75f),
                2.8f * heat);
        }
    }

    // 3. Sort alpha-blended particles back-to-front using persistent buffer (zero allocs)
    m_sortedAlpha.clear();
    auto& alphaParticles = m_sortedAlpha;

    for (size_t i = 0; i < m_particles.size(); ++i) {
        const auto& pt = m_particles[i];
        if (pt.isShell || pt.isDebris) continue;
        if (pt.additive) {
            const float lifeFrac = std::clamp(pt.life / std::max(0.001f, pt.maxLife), 0.0f, 1.0f);
            const float ageFrac = 1.0f - lifeFrac;
            const glm::vec4 col = glm::mix(pt.colorStart, pt.colorEnd, ageFrac);
            const float sz = glm::mix(pt.sizeStart, pt.sizeEnd, ageFrac);
            if (pt.alignToVel && glm::length(pt.vel) > 0.2f) {
                const glm::vec3 vDir = glm::normalize(pt.vel);
                const float speedFactor = std::clamp(glm::length(pt.vel) * 0.08f, 0.45f, 3.2f);
                const float len = pt.isWeather ? (sz * pt.velStretch) : (sz * pt.velStretch * speedFactor);
                pushRibbon(addVerts, addIdx, pt.pos - vDir * len, pt.pos + vDir * (sz * 0.5f), sz * 0.55f, pt.atlasCell, col, pt.emissive * lifeFrac);
            } else {
                pushBillboard(addVerts, addIdx, pt.pos, sz * 0.5f, pt.rotRad, pt.atlasCell, col, pt.emissive * lifeFrac);
            }
        } else {
            const glm::vec3 d = pt.pos - camPos;
            alphaParticles.push_back({i, glm::dot(d, d)});
        }
    }

    std::sort(alphaParticles.begin(), alphaParticles.end(), [](const SortedAlphaIdx& a, const SortedAlphaIdx& b) {
        return a.distSq > b.distSq;
    });

    for (const auto& sIdx : alphaParticles) {
        const auto& pt = m_particles[sIdx.idx];
        const float lifeFrac = std::clamp(pt.life / std::max(0.001f, pt.maxLife), 0.0f, 1.0f);
        const float ageFrac = 1.0f - lifeFrac;
        glm::vec4 col = glm::mix(pt.colorStart, pt.colorEnd, ageFrac);
        // Smooth fade-in over first 10% of lifetime so puffs don't pop
        col.a *= std::clamp(ageFrac / 0.10f, 0.0f, 1.0f);
        const float sz = glm::mix(pt.sizeStart, pt.sizeEnd, std::sqrt(ageFrac));
        if (pt.alignToVel && glm::length(pt.vel) > 0.25f) {
            const glm::vec3 vDir = glm::normalize(pt.vel);
            pushRibbon(alphaVerts, alphaIdx, pt.pos - vDir * (sz * pt.velStretch), pt.pos + vDir * (sz * 0.4f), sz * 0.5f, pt.atlasCell, col, pt.emissive);
        } else {
            pushBillboard(alphaVerts, alphaIdx, pt.pos, sz * 0.5f, pt.rotRad, pt.atlasCell, col, pt.emissive);
        }
    }

    // 4. Supersonic ballistic tracers (additive tapered glow ribbon + white-hot needle core)
    for (const auto& tr : m_tracers) {
        const float headDist = std::min(tr.travelDist, tr.totalDist);
        const float tailDist = std::max(0.0f, headDist - tr.streakLen);
        const float segLen = headDist - tailDist;
        if (segLen < 0.08f) continue;

        const float fade = std::clamp(tr.fadeTimer / std::max(0.001f, tr.fadeOut), 0.0f, 1.0f);
        const glm::vec3 tailPos = tr.start + tr.dir * tailDist;
        const glm::vec3 headPos = tr.start + tr.dir * headDist;

        glm::vec4 outerCol = tr.color;
        outerCol.a *= 0.94f * fade;
        pushRibbon(addVerts, addIdx, tailPos, headPos, 0.068f * fade, 2, outerCol, 6.2f * fade);

        const glm::vec3 coreTail = tr.start + tr.dir * std::max(tailDist, headDist - segLen * 0.76f);
        pushRibbon(addVerts, addIdx, coreTail, headPos, 0.028f * fade, 2, glm::vec4(1.0f, 0.98f, 0.92f, 0.98f * fade), 8.5f * fade);
    }

    // 5. Weapon-class distinct muzzle flashes (world actors on View 1)
    for (const auto& fl : m_flashes) {
        if (!fl.isLocalViewmodel) {
            AppendMuzzleFlashQuads(fl, camRight, camUp, addVerts, addIdx);
        }
    }

    // 6. Explosion core plasma flash + expanding ground shockwave pressure ring
    for (const auto& ex : m_explosions) {
        const float progress = 1.0f - std::clamp(ex.life / std::max(0.001f, ex.maxLife), 0.0f, 1.0f);
        const float fade = 1.0f - progress;

        if (progress < 0.35f) {
            const float flashT = 1.0f - (progress / 0.35f);
            pushBillboard(
                addVerts, addIdx,
                ex.pos + glm::vec3(0.0f, 0.45f, 0.0f),
                ex.maxRadius * (0.38f + 0.32f * (1.0f - flashT)),
                progress * 1.5f,
                1,
                glm::vec4(1.0f, 0.92f, 0.68f, flashT * 0.95f),
                5.8f * flashT);
        }

        const float ringR = ex.maxRadius * (0.18f + 1.05f * std::sqrt(progress));
        const glm::vec3 c = ex.pos + glm::vec3(0.0f, 0.08f, 0.0f);
        pushQuad(
            addVerts, addIdx,
            c + glm::vec3(-ringR, 0.0f, -ringR),
            c + glm::vec3( ringR, 0.0f, -ringR),
            c + glm::vec3( ringR, 0.0f,  ringR),
            c + glm::vec3(-ringR, 0.0f,  ringR),
            6,
            glm::vec4(ex.color.r, 0.78f, 0.44f, 0.85f * fade * fade),
            3.2f * fade);
    }

    // Submit alpha-sorted batch first, then additive glow batch on top
    SubmitQuadBatch(kSceneView, renderer, alphaVerts, alphaIdx, false);
    SubmitQuadBatch(kSceneView, renderer, addVerts, addIdx, true);
}

void VfxRenderer::AppendMuzzleFlashQuads(
    const ActiveMuzzleFlash& fl,
    const glm::vec3& camRight,
    const glm::vec3& camUp,
    std::vector<VfxVertex>& dstVerts,
    std::vector<uint16_t>& dstIdx) {
    auto pushQ = [&](
        const glm::vec3& p0, const glm::vec3& p1,
        const glm::vec3& p2, const glm::vec3& p3,
        uint8_t cell, const glm::vec4& col, float hdrBoost) {
        if (dstVerts.size() + 4 >= 65000) return;
        float u0, v0, u1, v1;
        GetCellUvBounds(cell, u0, v0, u1, v1);
        const uint32_t abgr = PackAbgr(col);
        const uint16_t base = static_cast<uint16_t>(dstVerts.size());
        dstVerts.push_back({p0.x, p0.y, p0.z, u0, v0, hdrBoost, 0.0f, abgr});
        dstVerts.push_back({p1.x, p1.y, p1.z, u1, v0, hdrBoost, 0.0f, abgr});
        dstVerts.push_back({p2.x, p2.y, p2.z, u1, v1, hdrBoost, 0.0f, abgr});
        dstVerts.push_back({p3.x, p3.y, p3.z, u0, v1, hdrBoost, 0.0f, abgr});
        dstIdx.push_back(base + 0); dstIdx.push_back(base + 1); dstIdx.push_back(base + 2);
        dstIdx.push_back(base + 0); dstIdx.push_back(base + 2); dstIdx.push_back(base + 3);
    };

    const float t = std::clamp(fl.life / std::max(0.001f, fl.maxLife), 0.0f, 1.0f);
    const float s = fl.isLocalViewmodel
        ? fl.scale * (0.042f + 0.068f * t)
        : fl.scale * (0.14f + 0.20f * t);
    const glm::vec3 dir = fl.dir;
    const glm::vec3 refUp = (std::abs(dir.y) < 0.99f) ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0);
    const glm::vec3 right = glm::normalize(glm::cross(refUp, dir));
    const glm::vec3 up = glm::cross(dir, right);
    const glm::vec4 flashCol = (fl.weaponCategory == 1)
        ? glm::vec4(1.0f, 0.84f, 0.44f, 0.92f * t)
        : ((fl.weaponCategory == 3 || fl.weaponCategory == 5)
            ? glm::vec4(1.0f, 0.56f, 0.18f, 0.95f * t)
            : glm::vec4(1.0f, 0.78f, 0.34f, 0.92f * t));
    const float jetBoost = (fl.isLocalViewmodel ? 3.2f : 5.4f) * t;
    const float coreBoost = (fl.isLocalViewmodel ? 2.6f : 4.8f) * t;

    for (int p = 0; p < 2; ++p) {
        const float ang = fl.rollRad + static_cast<float>(p) * (kPi * 0.5f);
        const glm::vec3 axis = (right * std::cos(ang) + up * std::sin(ang)) * (s * 0.55f);
        const glm::vec3 tip = fl.pos + dir * (s * ((fl.weaponCategory == 3) ? 1.85f : 1.55f));
        pushQ(fl.pos - axis, tip - axis, tip + axis, fl.pos + axis, 3, flashCol, jetBoost);
    }
    if (fl.weaponCategory == 2) {
        for (int side = -1; side <= 1; side += 2) {
            const glm::vec3 sideDir = glm::normalize(right * static_cast<float>(side) - dir * 0.25f);
            const glm::vec3 tip = fl.pos + sideDir * (s * 1.45f);
            const glm::vec3 w = up * (s * 0.40f);
            pushQ(fl.pos - w, tip - w, tip + w, fl.pos + w, 3, glm::vec4(0.95f, 0.92f, 0.85f, 0.92f * t), jetBoost);
        }
    }
    const float c = std::cos(fl.rollRad);
    const float sn = std::sin(fl.rollRad);
    const glm::vec3 br = (camRight * c + camUp * sn) * (s * 0.52f);
    const glm::vec3 bu = (camUp * c - camRight * sn) * (s * 0.52f);
    const glm::vec3 ctr = fl.pos + dir * (s * 0.20f);
    pushQ(ctr - br - bu, ctr + br - bu, ctr + br + bu, ctr - br + bu, 1, flashCol, coreBoost);
}

void VfxRenderer::RenderViewmodelFlashes(Renderer& renderer) const {
    if (!bgfx::isValid(m_vfxProgram) || !bgfx::isValid(m_vfxAtlasTex)) {
        return;
    }
    std::vector<VfxVertex> vmVerts;
    std::vector<uint16_t> vmIdx;
    const glm::vec3 camRight = renderer.CurrentCameraRight();
    const glm::vec3 camUp = renderer.CurrentCameraUp();
    for (const auto& fl : m_flashes) {
        if (fl.isLocalViewmodel) {
            AppendMuzzleFlashQuads(fl, camRight, camUp, vmVerts, vmIdx);
        }
    }
    if (!vmVerts.empty()) {
        SubmitQuadBatch(2, renderer, vmVerts, vmIdx, true);
    }
}

void VfxRenderer::DrawColoredBox(
    Renderer& renderer,
    const glm::mat4& transform,
    const glm::vec4& color,
    float emissive) const {
    if (!m_unitBoxModel.IsValid()) return;
    renderer.DrawTintedModel(m_unitBoxModel, transform, color, emissive);
}

void VfxRenderer::DrawObjectiveBeacon(
    Renderer& renderer,
    const glm::vec3& position,
    float radius,
    const glm::vec4& color,
    float timeSec) const {
    if (!m_unitBoxModel.IsValid()) return;
    const float pulse = 0.5f + 0.5f * std::sin(timeSec * 3.8f);
    const float r = std::max(0.4f, radius);
    for (int i = 0; i < 4; ++i) {
        const float a = static_cast<float>(i) * 1.570796f + timeSec * 0.35f;
        const glm::vec3 segPos = position + glm::vec3(std::cos(a) * r, 0.06f, std::sin(a) * r);
        glm::mat4 m = glm::translate(glm::mat4(1.0f), segPos);
        m = glm::rotate(m, -a, glm::vec3(0.0f, 1.0f, 0.0f));
        m = glm::scale(m, glm::vec3(0.08f, 0.10f, r * 0.82f));
        renderer.DrawTintedModel(m_unitBoxModel, m, color, 0.85f + 0.6f * pulse, false);
    }
    glm::mat4 pillar = glm::translate(glm::mat4(1.0f), position + glm::vec3(0.0f, 1.4f, 0.0f));
    pillar = glm::rotate(pillar, timeSec * 1.4f, glm::vec3(0.0f, 1.0f, 0.0f));
    pillar = glm::scale(pillar, glm::vec3(0.09f, 2.8f, 0.09f));
    renderer.DrawTintedModel(m_unitBoxModel, pillar, color, 1.4f + 0.8f * pulse, false);
}

VfxRenderer::DynamicPointLight VfxRenderer::ComputeDominantLight() const {
    DynamicPointLight best{};
    float bestScore = 0.0f;

    for (const auto& ex : m_explosions) {
        const float fade = std::clamp(ex.life / std::max(0.001f, ex.maxLife), 0.0f, 1.0f);
        const float intensity = 4.6f * fade;
        if (intensity > bestScore) {
            bestScore = intensity;
            best.active = true;
            best.position = ex.pos + glm::vec3(0.0f, 0.65f, 0.0f);
            best.color = glm::vec3(ex.color);
            best.intensity = intensity;
            best.radius = std::max(12.0f, ex.maxRadius * 2.4f);
        }
    }
    for (const auto& fl : m_flashes) {
        const float fade = std::clamp(fl.life / std::max(0.001f, fl.maxLife), 0.0f, 1.0f);
        const float intensity = 2.8f * fade;
        if (intensity > bestScore) {
            bestScore = intensity;
            best.active = true;
            best.position = fl.pos;
            best.color = glm::vec3(1.0f, 0.78f, 0.38f);
            best.intensity = intensity;
            best.radius = 10.0f;
        }
    }
    if (m_fireLightTimer > 0.01f && 1.85f > bestScore) {
        best.active = true;
        best.position = m_fireLightPos;
        best.color = glm::vec3(1.0f, 0.48f, 0.14f);
        best.intensity = 1.85f * std::clamp(m_fireLightTimer, 0.0f, 1.0f);
        best.radius = 11.0f;
    }
    return best;
}

} // namespace engine::renderer
