#include "engine/renderer/Renderer.hpp"
#include "engine/renderer/ShaderManager.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

namespace engine::renderer {

void Renderer::SetFlashlight(
    bool enabled,
    const glm::vec3& position,
    const glm::vec3& direction,
    float intensity,
    float cosOuterCone) {
    m_flashlightEnabled = enabled;
    m_flashlightPos = position;
    const float len = glm::length(direction);
    m_flashlightDir = (len > 1e-4f) ? (direction / len) : glm::vec3(0.0f, 0.0f, -1.0f);
    m_flashlightIntensity = intensity;
    m_flashlightCosOuter = cosOuterCone;
}

void Renderer::SetDynamicLight(
    bool enabled,
    const glm::vec3& position,
    const glm::vec3& color,
    float intensity,
    float radius) {
    m_dynLightEnabled = enabled;
    m_dynLightPos = position;
    m_dynLightColor = color;
    m_dynLightIntensity = intensity;
    m_dynLightRadius = radius;
}

void Renderer::ClearDynamicLights() {
    m_extraDynLights.clear();
}

void Renderer::AddDynamicLight(
    const glm::vec3& position,
    const glm::vec3& color,
    float intensity,
    float radius) {
    if (intensity <= 0.001f || radius <= 0.001f || m_extraDynLights.size() + 1 >= kMaxDynamicLights) {
        return;
    }
    m_extraDynLights.push_back(ExtraDynLight{position, color, intensity, radius});
}

void Renderer::BeginSplashFrame() {
    if (!m_initialized) {
        return;
    }
    m_inSplashFrame = true;
    m_hdrActiveThisFrame = false;
    m_hasFrustum = false;

    bgfx::setViewName(0, "SplashClear");
    bgfx::setViewFrameBuffer(0, BGFX_INVALID_HANDLE);
    bgfx::setViewClear(0, BGFX_CLEAR_COLOR | BGFX_CLEAR_DEPTH, 0x090b10ff, 1.0f, 0);
    bgfx::setViewRect(0, 0, 0, static_cast<uint16_t>(m_width), static_cast<uint16_t>(m_height));
    bgfx::touch(0);

    m_imgui.BeginFrame(m_width, m_height);
}

void Renderer::BeginFrame(const Camera& camera, const DirectionalLight& light) {
    if (!m_initialized) {
        return;
    }

    m_inSplashFrame = false;
    m_cachedAtmo = BuildWeatherAtmosphere(m_weather);
    m_currentLight = light;
    if (m_weather != WeatherPreset::Daylight) {
        m_currentLight.directionToLight = m_cachedAtmo.sunDirectionToLight;
        m_currentLight.color = m_cachedAtmo.sunColor;
        m_currentLight.intensity = m_cachedAtmo.sunIntensity;
        m_currentLight.ambientColor = m_cachedAtmo.ambientColor;
    }
    m_currentCameraPos = camera.Position();
    m_currentCameraRight = camera.Right();
    m_currentCameraUp = camera.Up();
    m_currentCameraForward = camera.Forward();

    EnsureShadowResources();
    EnsurePostResources();
    const bgfx::Caps* caps = bgfx::getCaps();

    // Views 0 / 5 render the near and far cascades into opposite halves of one
    // shadow atlas, avoiding a second sampler in the lit shader.
    constexpr bgfx::ViewId kShadowView = 0;
    constexpr bgfx::ViewId kShadowFarView = 5;
    constexpr bgfx::ViewId kSceneView = 1;
    if (m_quality.shadowsEnabled && bgfx::isValid(m_shadowFb) && m_shadowMapSize > 0) {
        const glm::vec3 sunDir = glm::normalize(m_currentLight.directionToLight);
        glm::vec3 horizFwd(m_currentCameraForward.x, 0.0f, m_currentCameraForward.z);
        if (glm::length(horizFwd) > 1e-3f) horizFwd = glm::normalize(horizFwd);
        const uint32_t halfH = std::max(128u, m_shadowMapSize / 2u);

        const auto configureCascade = [&](bgfx::ViewId view, uint32_t rectY,
                                          float halfExtent, float focusAhead,
                                          float lightDist, float farPlane, glm::mat4& outMtx) {
            const float texelWorld = (2.0f * halfExtent) / static_cast<float>(halfH);
            const glm::vec3 focus = m_currentCameraPos + horizFwd * focusAhead;
            const glm::vec3 snappedCenter(
                std::floor(focus.x / texelWorld) * texelWorld,
                0.0f,
                std::floor(focus.z / texelWorld) * texelWorld);
            const glm::mat4 lightView = glm::lookAtRH(
                snappedCenter + sunDir * lightDist, snappedCenter, glm::vec3(0.0f, 1.0f, 0.0f));
            const glm::mat4 lightProj = caps->homogeneousDepth
                ? glm::orthoRH_NO(-halfExtent, halfExtent, -halfExtent, halfExtent, 1.0f, farPlane)
                : glm::orthoRH_ZO(-halfExtent, halfExtent, -halfExtent, halfExtent, 1.0f, farPlane);
            outMtx = lightProj * lightView;
            bgfx::setViewFrameBuffer(view, m_shadowFb);
            bgfx::setViewClear(view, BGFX_CLEAR_COLOR | BGFX_CLEAR_DEPTH, 0xffffffff, 1.0f, 0);
            bgfx::setViewRect(view, 0, static_cast<uint16_t>(rectY),
                static_cast<uint16_t>(m_shadowMapSize), static_cast<uint16_t>(halfH));
            bgfx::setViewTransform(view, glm::value_ptr(lightView), glm::value_ptr(lightProj));
            bgfx::touch(view);
        };

        bgfx::setViewName(kShadowView, "ShadowMapNear");
        configureCascade(kShadowView, 0, 24.0f, 9.0f, 48.0f, 115.0f, m_lightMtx);
        bgfx::setViewName(kShadowFarView, "ShadowMapFar");
        configureCascade(kShadowFarView, halfH, 62.0f, 18.0f, 105.0f, 230.0f, m_lightMtxFar);
    }

    m_hdrActiveThisFrame = bgfx::isValid(m_sceneHdrFb) && bgfx::isValid(m_compositeProgram);
    const uint32_t rtW = m_hdrActiveThisFrame ? m_sceneWidth : m_width;
    const uint32_t rtH = m_hdrActiveThisFrame ? m_sceneHeight : m_height;
    const bgfx::FrameBufferHandle kInvalidFb = BGFX_INVALID_HANDLE;

    // View 1: Main 3D Scene pass (into RGBA16F scaled target when HDR is active)
    bgfx::setViewName(kSceneView, m_hdrActiveThisFrame ? "MainSceneHDR" : "MainScene");
    bgfx::setViewFrameBuffer(kSceneView, m_hdrActiveThisFrame ? m_sceneHdrFb : kInvalidFb);
    bgfx::setViewClear(
        kSceneView,
        BGFX_CLEAR_COLOR | BGFX_CLEAR_DEPTH,
        0x162230ff,
        1.0f,
        0);
    bgfx::setViewRect(
        kSceneView,
        0,
        0,
        static_cast<uint16_t>(rtW),
        static_cast<uint16_t>(rtH));

    const float aspect = static_cast<float>(rtW) / static_cast<float>(std::max(1u, rtH));
    const glm::mat4 view = camera.ViewMatrix();
    const glm::mat4 proj = camera.ProjectionMatrix(aspect, caps->homogeneousDepth);
    bgfx::setViewTransform(kSceneView, glm::value_ptr(view), glm::value_ptr(proj));
    bgfx::touch(kSceneView);

    // Extract normalized frustum planes for CPU culling
    const glm::mat4 clip = proj * view;
    const glm::vec4 r0(clip[0][0], clip[1][0], clip[2][0], clip[3][0]);
    const glm::vec4 r1(clip[0][1], clip[1][1], clip[2][1], clip[3][1]);
    const glm::vec4 r2(clip[0][2], clip[1][2], clip[2][2], clip[3][2]);
    const glm::vec4 r3(clip[0][3], clip[1][3], clip[2][3], clip[3][3]);
    auto normPlane = [](const glm::vec4& p) {
        const float len = glm::length(glm::vec3(p));
        return (len > 1e-6f) ? (p / len) : glm::vec4(0.0f, 1.0f, 0.0f, 1000.0f);
    };
    m_frustumPlanes[0] = normPlane(r3 + r0);
    m_frustumPlanes[1] = normPlane(r3 - r0);
    m_frustumPlanes[2] = normPlane(r3 + r1);
    m_frustumPlanes[3] = normPlane(r3 - r1);
    m_frustumPlanes[4] = normPlane(caps->homogeneousDepth ? (r3 + r2) : r2);
    m_frustumPlanes[5] = normPlane(r3 - r2);
    m_hasFrustum = true;

    m_cachedFrameUniforms = BuildSceneFrameUniforms(m_hdrActiveThisFrame);
    m_activeSceneView = 1;
    m_inViewmodelPass = false;

    // Draw Rayleigh Sky Dome around camera on View 1
    if (bgfx::isValid(m_skyProgram) && bgfx::isValid(m_skyVbh) && bgfx::isValid(m_skyIbh)) {
        const glm::vec3 sunDir = glm::normalize(m_currentLight.directionToLight);
        const float uLightDirArr[4]{sunDir.x, sunDir.y, sunDir.z, 0.0f};
        const float uLightColorArr[4]{m_currentLight.color.r, m_currentLight.color.g, m_currentLight.color.b, m_currentLight.intensity};
        const float uZenithArr[4]{m_cachedAtmo.skyZenith.r, m_cachedAtmo.skyZenith.g, m_cachedAtmo.skyZenith.b, m_cachedAtmo.cloudDensity};
        const float uHorizonArr[4]{m_cachedAtmo.skyHorizon.r, m_cachedAtmo.skyHorizon.g, m_cachedAtmo.skyHorizon.b, m_cachedAtmo.haze};
        const float uPostArr[4]{
            m_hdrActiveThisFrame ? 2.0f : (m_quality.acesToneMapping ? 1.0f : 0.0f),
            m_elapsedTimeSec,
            m_thermalVision ? 1.0f : 0.0f,
            0.0f};

        const glm::mat4 skyMtx = glm::scale(glm::translate(glm::mat4(1.0f), m_currentCameraPos), glm::vec3(95.0f));
        bgfx::setTransform(glm::value_ptr(skyMtx));
        bgfx::setVertexBuffer(0, m_skyVbh);
        bgfx::setIndexBuffer(m_skyIbh);
        bgfx::setUniform(u_lightDir, uLightDirArr);
        bgfx::setUniform(u_lightColor, uLightColorArr);
        bgfx::setUniform(u_skyZenith, uZenithArr);
        bgfx::setUniform(u_skyHorizon, uHorizonArr);
        bgfx::setUniform(u_postParams, uPostArr);
        bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A | BGFX_STATE_DEPTH_TEST_LEQUAL);
        bgfx::submit(kSceneView, m_skyProgram);
    }

    m_imgui.BeginFrame(m_width, m_height);
}

bool Renderer::IsTransformedBoxVisible(
    const glm::mat4& mtx,
    const glm::vec3& localMin,
    const glm::vec3& localMax) const {
    if (!m_hasFrustum) {
        return true;
    }
    const glm::vec3 lCenter = (localMin + localMax) * 0.5f;
    const glm::vec3 lExtent = glm::max((localMax - localMin) * 0.5f, glm::vec3(0.05f));
    const glm::vec3 wCenter = glm::vec3(mtx * glm::vec4(lCenter, 1.0f));
    const glm::vec3 wExtent(
        std::abs(mtx[0][0]) * lExtent.x + std::abs(mtx[1][0]) * lExtent.y + std::abs(mtx[2][0]) * lExtent.z,
        std::abs(mtx[0][1]) * lExtent.x + std::abs(mtx[1][1]) * lExtent.y + std::abs(mtx[2][1]) * lExtent.z,
        std::abs(mtx[0][2]) * lExtent.x + std::abs(mtx[1][2]) * lExtent.y + std::abs(mtx[2][2]) * lExtent.z);

    for (const auto& p : m_frustumPlanes) {
        const float r = std::abs(p.x) * wExtent.x + std::abs(p.y) * wExtent.y + std::abs(p.z) * wExtent.z;
        const float d = p.x * wCenter.x + p.y * wCenter.y + p.z * wCenter.z + p.w;
        if (d + r < -0.75f) {
            return false;
        }
    }
    return true;
}

Renderer::FrameUniformData Renderer::BuildSceneFrameUniforms(bool hdrTarget) const {
    const glm::vec3 lightDir = glm::normalize(m_currentLight.directionToLight);
    const bgfx::Caps* caps = bgfx::getCaps();
    const bool shadowsActive = m_quality.shadowsEnabled && bgfx::isValid(m_shadowFb) && m_shadowMapSize > 0;

    FrameUniformData f;
    f.lightDir[0] = lightDir.x;
    f.lightDir[1] = lightDir.y;
    f.lightDir[2] = lightDir.z;
    f.lightDir[3] = 0.0f;

    f.lightColor[0] = m_currentLight.color.r;
    f.lightColor[1] = m_currentLight.color.g;
    f.lightColor[2] = m_currentLight.color.b;
    f.lightColor[3] = m_currentLight.intensity;

    f.ambient[0] = m_currentLight.ambientColor.r;
    f.ambient[1] = m_currentLight.ambientColor.g;
    f.ambient[2] = m_currentLight.ambientColor.b;
    f.ambient[3] = 1.0f;

    f.camPos[0] = m_currentCameraPos.x;
    f.camPos[1] = m_currentCameraPos.y;
    f.camPos[2] = m_currentCameraPos.z;
    f.camPos[3] = 1.0f;

    f.fog[0] = m_cachedAtmo.fogColor.r;
    f.fog[1] = m_cachedAtmo.fogColor.g;
    f.fog[2] = m_cachedAtmo.fogColor.b;
    f.fog[3] = m_quality.fogEnabled ? (m_quality.fogDensity * m_cachedAtmo.fogDensityScale) : 0.0f;

    f.post[0] = hdrTarget ? 2.0f : (m_quality.acesToneMapping ? 1.0f : 0.0f);
    f.post[1] = m_quality.bloomEnabled ? 0.34f : 0.0f;
    f.post[2] = m_thermalVision ? 1.0f : 0.0f;
    f.post[3] = m_elapsedTimeSec;

    f.shadowParams[0] = caps->homogeneousDepth ? 1.0f : 0.0f;
    f.shadowParams[1] = shadowsActive ? (1.0f / static_cast<float>(m_shadowMapSize)) : 0.0f;
    f.shadowParams[2] = caps->originBottomLeft ? 1.0f : 0.0f;
    f.shadowParams[3] = shadowsActive ? 1.0f : 0.0f;

    f.flashlightPos[0] = m_flashlightPos.x;
    f.flashlightPos[1] = m_flashlightPos.y;
    f.flashlightPos[2] = m_flashlightPos.z;
    f.flashlightPos[3] = m_flashlightEnabled ? m_flashlightIntensity : 0.0f;

    f.flashlightDir[0] = m_flashlightDir.x;
    f.flashlightDir[1] = m_flashlightDir.y;
    f.flashlightDir[2] = m_flashlightDir.z;
    f.flashlightDir[3] = m_flashlightCosOuter;

    f.dynLightPos[0][0] = m_dynLightPos.x;
    f.dynLightPos[0][1] = m_dynLightPos.y;
    f.dynLightPos[0][2] = m_dynLightPos.z;
    f.dynLightPos[0][3] = m_dynLightEnabled ? m_dynLightRadius : 0.0f;

    f.dynLightColor[0][0] = m_dynLightColor.r;
    f.dynLightColor[0][1] = m_dynLightColor.g;
    f.dynLightColor[0][2] = m_dynLightColor.b;
    f.dynLightColor[0][3] = m_dynLightEnabled ? m_dynLightIntensity : 0.0f;

    const uint32_t rawCount = !m_extraDynLights.empty()
        ? (1u + static_cast<uint32_t>(m_extraDynLights.size()))
        : (m_dynLightEnabled ? 1u : 0u);
    f.activeDynLights = std::min<uint32_t>(rawCount, std::min<uint32_t>(kMaxDynamicLights, m_quality.maxDynamicLights));
    for (uint32_t i = 0; i < m_extraDynLights.size() && (i + 1u) < f.activeDynLights; ++i) {
        const auto& dl = m_extraDynLights[i];
        f.dynLightPos[i + 1u][0] = dl.pos.x;
        f.dynLightPos[i + 1u][1] = dl.pos.y;
        f.dynLightPos[i + 1u][2] = dl.pos.z;
        f.dynLightPos[i + 1u][3] = dl.radius;
        f.dynLightColor[i + 1u][0] = dl.color.r;
        f.dynLightColor[i + 1u][1] = dl.color.g;
        f.dynLightColor[i + 1u][2] = dl.color.b;
        f.dynLightColor[i + 1u][3] = dl.intensity;
    }
    return f;
}

void Renderer::SubmitLitPrimitive(
    bgfx::ViewId viewId,
    const GpuModel& model,
    const GpuMaterial& mat,
    const glm::mat4& modelMtx,
    const glm::vec4& colorTint,
    float emissive,
    const FrameUniformData& frameUniforms,
    const WeatherAtmosphere& atmo,
    bool enableShadowMap) const {
    const auto& textures = model.Textures();
    auto resolveTex = [&](int32_t idx, bgfx::TextureHandle fallback, bool& found) {
        if (idx >= 0 && static_cast<size_t>(idx) < textures.size() &&
            bgfx::isValid(textures[static_cast<size_t>(idx)])) {
            found = true;
            return textures[static_cast<size_t>(idx)];
        }
        found = false;
        return fallback;
    };

    bool hasAlbedo = false;
    bool hasNormal = false;
    bool hasOrm = false;
    bool hasEmissive = false;
    const bgfx::TextureHandle texAlbedo = resolveTex(mat.textureIndex, m_whiteTexture, hasAlbedo);
    const bgfx::TextureHandle texNormal = resolveTex(mat.normalTextureIndex, m_flatNormalTexture, hasNormal);
    const bgfx::TextureHandle texOrm = resolveTex(mat.ormTextureIndex, m_whiteTexture, hasOrm);
    const bgfx::TextureHandle texEmissive = resolveTex(mat.emissiveTextureIndex, m_whiteTexture, hasEmissive);
    (void)hasAlbedo;

    const bgfx::TextureHandle shadowTex =
        (enableShadowMap && bgfx::isValid(m_shadowFb)) ? bgfx::getTexture(m_shadowFb, 0) : m_whiteTexture;
    const bool cascadeActive = enableShadowMap && bgfx::isValid(m_shadowFb) && m_shadowMapSize > 0;

    const float uBaseColor[4]{
        mat.baseColorFactor.r * colorTint.r,
        mat.baseColorFactor.g * colorTint.g,
        mat.baseColorFactor.b * colorTint.b,
        mat.baseColorFactor.a * colorTint.a};
    const float texFlags = (hasNormal ? 1.0f : 0.0f) + (hasOrm ? 2.0f : 0.0f);
    const float uMatParams[4]{
        mat.metallicFactor,
        mat.roughnessFactor,
        emissive,
        texFlags};

    bgfx::setTransform(glm::value_ptr(modelMtx));
    bgfx::setTexture(0, u_texColor, texAlbedo);
    bgfx::setTexture(1, u_texNormal, texNormal);
    bgfx::setTexture(2, u_texOrm, texOrm);
    bgfx::setTexture(3, u_shadowMap, shadowTex);
    bgfx::setTexture(4, u_texEmissive, texEmissive);
    const bool useWeaponCamo = (m_camoPatternScale > 0.01f) && bgfx::isValid(m_camoOverrideTexture);
    bgfx::setTexture(5, u_texDetail, useWeaponCamo ? m_camoOverrideTexture : m_detailTexture);
    bgfx::setTexture(6, u_envMap, bgfx::isValid(m_envTexture) ? m_envTexture : m_whiteTexture);
    const float uEnv[4]{bgfx::isValid(m_envTexture) ? 1.0f : 0.0f, 0.90f, 0.0f, 0.0f};
    bgfx::setUniform(u_envParams, uEnv);
    const float uCascade[4]{
        30.0f,
        6.0f,
        cascadeActive ? 1.0f : 0.0f,
        static_cast<float>(frameUniforms.activeDynLights)};
    bgfx::setUniform(u_cascadeParams, uCascade);
    bgfx::setUniform(u_lightMtxFar, glm::value_ptr(m_lightMtxFar));
    const float uEmissive[4]{
        mat.emissiveFactor.r, mat.emissiveFactor.g, mat.emissiveFactor.b,
        hasEmissive ? 1.0f : 0.0f};
    const float uAlpha[4]{
        static_cast<float>(mat.alphaMode), mat.alphaCutoff, hasAlbedo ? 1.0f : 0.0f,
        useWeaponCamo ? m_camoPatternScale : 0.0f};
    bgfx::setUniform(u_emissiveParams, uEmissive);
    bgfx::setUniform(u_alphaParams, uAlpha);
    bgfx::setUniform(u_lightMtx, glm::value_ptr(m_lightMtx));
    bgfx::setUniform(u_lightDir, frameUniforms.lightDir);
    bgfx::setUniform(u_lightColor, frameUniforms.lightColor);
    bgfx::setUniform(u_ambientColor, frameUniforms.ambient);
    bgfx::setUniform(u_cameraPos, frameUniforms.camPos);
    bgfx::setUniform(u_baseColorFactor, uBaseColor);
    bgfx::setUniform(u_materialParams, uMatParams);
    bgfx::setUniform(u_fogColor, frameUniforms.fog);
    bgfx::setUniform(u_postParams, frameUniforms.post);
    bgfx::setUniform(u_shadowParams, frameUniforms.shadowParams);
    bgfx::setUniform(u_flashlightPos, frameUniforms.flashlightPos);
    bgfx::setUniform(u_flashlightDir, frameUniforms.flashlightDir);
    const uint16_t dynUniformCount = static_cast<uint16_t>(std::max(1u, frameUniforms.activeDynLights));
    bgfx::setUniform(u_dynLightPos, frameUniforms.dynLightPos, dynUniformCount);
    bgfx::setUniform(u_dynLightColor, frameUniforms.dynLightColor, dynUniformCount);
    const float uSkyZ[4]{atmo.skyZenith.r, atmo.skyZenith.g, atmo.skyZenith.b, atmo.cloudDensity};
    const float uSkyH[4]{atmo.skyHorizon.r, atmo.skyHorizon.g, atmo.skyHorizon.b, atmo.haze};
    bgfx::setUniform(u_skyZenith, uSkyZ);
    bgfx::setUniform(u_skyHorizon, uSkyH);

    // Right-handed view/projection preserves glTF CCW front faces, so backfaces are CW.
    const uint64_t cullFlag = mat.doubleSided ? 0ull : BGFX_STATE_CULL_CW;
    const bool blend = mat.alphaMode == engine::assets::AlphaMode::Blend;
    uint64_t state = BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A |
                     BGFX_STATE_DEPTH_TEST_LESS | cullFlag | BGFX_STATE_MSAA;
    if (blend) {
        state |= BGFX_STATE_BLEND_ALPHA; // translucent materials (glass, smoke planes, decals)
    } else {
        state |= BGFX_STATE_WRITE_Z;
    }
    bgfx::setState(state);
    bgfx::submit(viewId, m_litProgram);
}

void Renderer::BeginViewmodelPass(const Camera& camera, float viewmodelFovDeg, bool clearDepth) {
    if (!m_initialized) {
        return;
    }
    constexpr bgfx::ViewId kViewmodelView = 2;
    const bgfx::Caps* caps = bgfx::getCaps();
    const uint32_t rtW = m_hdrActiveThisFrame ? m_sceneWidth : m_width;
    const uint32_t rtH = m_hdrActiveThisFrame ? m_sceneHeight : m_height;
    const float aspect = static_cast<float>(rtW) / static_cast<float>(std::max(1u, rtH));
    const float clampedFov = std::clamp(viewmodelFovDeg, 28.0f, 74.0f);
    const glm::mat4 view = camera.ViewMatrix();
    const glm::mat4 proj = caps->homogeneousDepth
        ? glm::perspectiveRH_NO(glm::radians(clampedFov), aspect, 0.02f, 6.0f)
        : glm::perspectiveRH_ZO(glm::radians(clampedFov), aspect, 0.02f, 6.0f);

    const bgfx::FrameBufferHandle kInvalidFb = BGFX_INVALID_HANDLE;
    bgfx::setViewName(kViewmodelView, "Viewmodel");
    bgfx::setViewFrameBuffer(kViewmodelView, m_hdrActiveThisFrame ? m_sceneHdrFb : kInvalidFb);
    bgfx::setViewClear(kViewmodelView, clearDepth ? BGFX_CLEAR_DEPTH : BGFX_CLEAR_NONE, 0x00000000, 1.0f, 0);
    bgfx::setViewRect(kViewmodelView, 0, 0, static_cast<uint16_t>(rtW), static_cast<uint16_t>(rtH));
    bgfx::setViewTransform(kViewmodelView, glm::value_ptr(view), glm::value_ptr(proj));
    bgfx::touch(kViewmodelView);

    m_activeSceneView = kViewmodelView;
    m_inViewmodelPass = true;
}

void Renderer::ResumeViewmodelPass() {
    if (!m_initialized) {
        return;
    }
    m_activeSceneView = 2;
    m_inViewmodelPass = true;
}

void Renderer::EndViewmodelPass() {
    m_activeSceneView = 1;
    m_inViewmodelPass = false;
}

void Renderer::DrawModel(const GpuModel& model, const glm::mat4& worldTransform, bool castShadow) {
    DrawTintedModel(model, worldTransform, glm::vec4(1.0f), 0.0f, castShadow);
}

void Renderer::DrawTintedModel(
    const GpuModel& model,
    const glm::mat4& worldTransform,
    const glm::vec4& colorTint,
    float emissive,
    bool castShadow) {
    if (!m_initialized || !model.IsValid()) {
        return;
    }

    constexpr bgfx::ViewId kShadowView = 0;
    constexpr bgfx::ViewId kShadowFarView = 5;
    const bgfx::ViewId sceneView = m_activeSceneView;
    const bool isPreview = (sceneView >= 3 && !m_inViewmodelPass);
    const FrameUniformData previewUniforms = isPreview ? BuildStudioPreviewUniforms() : FrameUniformData{};
    const FrameUniformData& frameUniforms = isPreview ? previewUniforms : m_cachedFrameUniforms;
    const bool cullInstances = !isPreview && !m_inViewmodelPass;

    if (cullInstances && !IsTransformedBoxVisible(worldTransform, model.AabbMin(), model.AabbMax())) {
        // Still allow shadow if within shadow ortho distance
        const glm::vec3 center = glm::vec3(worldTransform * glm::vec4((model.AabbMin() + model.AabbMax()) * 0.5f, 1.0f));
        const float radius = glm::length(model.AabbMax() - model.AabbMin()) * 0.5f;
        const float shadowCutoff = 115.0f;
        if (!castShadow || glm::length(center - m_currentCameraPos) - radius > shadowCutoff) {
            return;
        }
    }

    const bool doShadow = !m_inViewmodelPass && !isPreview && castShadow && m_quality.shadowsEnabled &&
        bgfx::isValid(m_shadowFb) && bgfx::isValid(m_shadowProgram) && emissive < 0.4f;
    const auto& materials = model.Materials();

    for (const auto& inst : model.Instances()) {
        const glm::mat4 modelMtx = worldTransform * inst.worldTransform;
        const bool visible = !cullInstances || IsTransformedBoxVisible(modelMtx, inst.aabbMin, inst.aabbMax);
        const glm::vec3 ext = inst.aabbMax - inst.aabbMin;
        const glm::vec3 worldExt(
            std::abs(modelMtx[0][0]) * ext.x + std::abs(modelMtx[1][0]) * ext.y + std::abs(modelMtx[2][0]) * ext.z,
            std::abs(modelMtx[0][1]) * ext.x + std::abs(modelMtx[1][1]) * ext.y + std::abs(modelMtx[2][1]) * ext.z,
            std::abs(modelMtx[0][2]) * ext.x + std::abs(modelMtx[1][2]) * ext.y + std::abs(modelMtx[2][2]) * ext.z);
        const float maxExtent = std::max({worldExt.x, worldExt.y, worldExt.z});
        const glm::vec3 worldCenter = glm::vec3(
            modelMtx * glm::vec4((inst.aabbMin + inst.aabbMax) * 0.5f, 1.0f));
        const float distCam = glm::length(worldCenter - m_currentCameraPos);
        const float instRadius = glm::length(worldExt) * 0.5f;

        if (cullInstances && visible) {
            // LOD bias: tiny decorative props stop being submitted at a distance
            // that scales with the quality preset (Ultra keeps them longer).
            const float lodDistance = std::max(14.0f, 40.0f - m_quality.lodBias * 14.0f);
            if (maxExtent < 0.25f && distCam > lodDistance) {
                continue;
            }
        }
        bool castInstShadow = doShadow;
        if (castInstShadow && cullInstances) {
            const float shadowCutoff = 115.0f;
            if (distCam - instRadius > shadowCutoff || maxExtent < 0.22f) {
                castInstShadow = false;
            }
        }
        if (!visible && !castInstShadow) {
            continue;
        }

        for (const auto& prim : inst.primitives) {
            if (!bgfx::isValid(prim.vbh) || !bgfx::isValid(prim.ibh)) {
                continue;
            }
            GpuMaterial mat{};
            if (prim.materialIndex >= 0 &&
                static_cast<size_t>(prim.materialIndex) < materials.size()) {
                mat = materials[static_cast<size_t>(prim.materialIndex)];
            }

            if (castInstShadow) {
                const uint64_t cullFlag = mat.doubleSided ? 0ull : BGFX_STATE_CULL_CW;
                const bool inNearShadow = (distCam - instRadius < 40.0f);
                const bool inFarShadow = m_quality.shadowsEnabled && (maxExtent > 1.35f) && (distCam < 120.0f);
                if (inNearShadow || inFarShadow) {
                    bgfx::setTransform(glm::value_ptr(modelMtx));
                    bgfx::setVertexBuffer(0, prim.vbh);
                    bgfx::setIndexBuffer(prim.ibh);
                    bgfx::setUniform(u_shadowParams, frameUniforms.shadowParams);
                    bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_Z | BGFX_STATE_DEPTH_TEST_LESS | cullFlag);
                    if (inNearShadow) {
                        bgfx::submit(kShadowView, m_shadowProgram);
                    }
                    if (inFarShadow) {
                        bgfx::submit(kShadowFarView, m_shadowProgram);
                    }
                }
            }

            if (visible) {
                bgfx::setVertexBuffer(0, prim.vbh);
                bgfx::setIndexBuffer(prim.ibh);
                SubmitLitPrimitive(sceneView, model, mat, modelMtx, colorTint, emissive, frameUniforms, m_cachedAtmo, true);
            }
        }
    }
}

void Renderer::DrawSkinnedModel(
    const GpuModel& gpuModel,
    const engine::assets::ModelData& cpuModel,
    const glm::mat4& worldTransform,
    const engine::assets::EvaluatedPose& pose,
    const glm::vec4& colorTint,
    float emissive,
    bool castShadow) {
    if (!m_initialized || !gpuModel.IsValid()) {
        return;
    }
    if (gpuModel.Instances().size() != cpuModel.instances.size()) {
        DrawTintedModel(gpuModel, worldTransform, colorTint, emissive, castShadow);
        return;
    }
    const bool visible = m_inViewmodelPass || IsTransformedBoxVisible(worldTransform, gpuModel.AabbMin(), gpuModel.AabbMax());
    const glm::vec3 worldCenter = glm::vec3(worldTransform * glm::vec4((gpuModel.AabbMin() + gpuModel.AabbMax()) * 0.5f, 1.0f));
    const float distCam = glm::length(worldCenter - m_currentCameraPos);
    const bool doShadow = !m_inViewmodelPass && castShadow && m_quality.shadowsEnabled &&
        bgfx::isValid(m_shadowFb) && bgfx::isValid(m_shadowProgram) && emissive < 0.4f &&
        distCam < 34.0f;
    if (!visible && !doShadow) {
        return;
    }
    SubmitSkinnedInternal(m_activeSceneView, gpuModel, cpuModel, worldTransform, pose, colorTint, emissive, doShadow, m_cachedFrameUniforms);
}

void Renderer::SubmitSkinnedInternal(
    bgfx::ViewId viewId,
    const GpuModel& gpuModel,
    const engine::assets::ModelData& cpuModel,
    const glm::mat4& worldTransform,
    const engine::assets::EvaluatedPose& pose,
    const glm::vec4& colorTint,
    float emissive,
    bool doShadow,
    const FrameUniformData& frameUniforms) {
    constexpr bgfx::ViewId kShadowView = 0;
    const auto& materials = gpuModel.Materials();
    const bgfx::VertexLayout& layout = GpuModel::GetVertexLayout();
    const bool enableShadowMap = (viewId == m_activeSceneView);

    for (size_t i = 0; i < gpuModel.Instances().size(); ++i) {
        const auto& gpuInst = gpuModel.Instances()[i];
        const auto& cpuInst = cpuModel.instances[i];
        const bool isSkinned =
            cpuInst.skinIndex >= 0 &&
            static_cast<size_t>(cpuInst.skinIndex) < pose.skinMatrices.size() &&
            !pose.skinMatrices[static_cast<size_t>(cpuInst.skinIndex)].empty();

        glm::mat4 instModelMtx = worldTransform;
        if (!isSkinned) {
            if (cpuInst.nodeIndex >= 0 &&
                static_cast<size_t>(cpuInst.nodeIndex) < pose.nodeWorldMatrices.size()) {
                instModelMtx = worldTransform * pose.nodeWorldMatrices[static_cast<size_t>(cpuInst.nodeIndex)];
            } else {
                instModelMtx = worldTransform * gpuInst.worldTransform;
            }
        }

        const size_t primCount = std::min(gpuInst.primitives.size(), cpuInst.primitives.size());
        for (size_t p = 0; p < primCount; ++p) {
            const auto& gPrim = gpuInst.primitives[p];
            const auto& cPrim = cpuInst.primitives[p];
            if (!bgfx::isValid(gPrim.ibh)) {
                continue;
            }

            const uint32_t vertCount = static_cast<uint32_t>(cPrim.vertices.size());
            const bool canTransient = isSkinned &&
                !cPrim.skinVertices.empty() &&
                vertCount > 0 &&
                bgfx::getAvailTransientVertexBuffer(vertCount, layout) >= vertCount;

            bgfx::TransientVertexBuffer tvb{};
            if (canTransient) {
                const auto& skinMats = pose.skinMatrices[static_cast<size_t>(cpuInst.skinIndex)];
                const size_t maxJoint = skinMats.size();
                bgfx::allocTransientVertexBuffer(&tvb, vertCount, layout);
                auto* dst = reinterpret_cast<engine::assets::VertexPNUV*>(tvb.data);

                for (uint32_t v = 0; v < vertCount; ++v) {
                    const auto& srcV = cPrim.vertices[v];
                    const auto& sk = cPrim.skinVertices[v];
                    // Dominant single-bone fast path skips 3 matrix blends for ~70% of character vertices
                    if (sk.weights[0] > 0.985f || (sk.weights[1] <= 0.005f && sk.weights[2] <= 0.005f && sk.weights[3] <= 0.005f)) {
                        const size_t j0 = (sk.joints[0] < maxJoint) ? sk.joints[0] : 0;
                        const glm::mat4& m0 = skinMats[j0];
                        dst[v].position = glm::vec3(m0 * glm::vec4(srcV.position, 1.0f));
                        const glm::vec3 n = glm::mat3(m0) * srcV.normal;
                        const float nLen = glm::length(n);
                        dst[v].normal = (nLen > 1e-5f) ? (n / nLen) : srcV.normal;
                        dst[v].texcoord = srcV.texcoord;
                        continue;
                    }
                    glm::mat4 skinMtx(0.0f);
                    for (int k = 0; k < 4; ++k) {
                        if (sk.weights[k] <= 0.001f) continue;
                        const size_t j = (sk.joints[k] < maxJoint) ? sk.joints[k] : 0;
                        skinMtx += skinMats[j] * sk.weights[k];
                    }
                    dst[v].position = glm::vec3(skinMtx * glm::vec4(srcV.position, 1.0f));
                    const glm::vec3 n = glm::mat3(skinMtx) * srcV.normal;
                    const float nLen = glm::length(n);
                    dst[v].normal = (nLen > 1e-5f) ? (n / nLen) : srcV.normal;
                    dst[v].texcoord = srcV.texcoord;
                }
            } else if (!bgfx::isValid(gPrim.vbh)) {
                continue;
            }

            GpuMaterial mat{};
            if (gPrim.materialIndex >= 0 &&
                static_cast<size_t>(gPrim.materialIndex) < materials.size()) {
                mat = materials[static_cast<size_t>(gPrim.materialIndex)];
            }

            if (doShadow) {
                const uint64_t cullFlag = mat.doubleSided ? 0ull : BGFX_STATE_CULL_CW;
                bgfx::setTransform(glm::value_ptr(instModelMtx));
                if (canTransient) bgfx::setVertexBuffer(0, &tvb);
                else bgfx::setVertexBuffer(0, gPrim.vbh);
                bgfx::setIndexBuffer(gPrim.ibh);
                bgfx::setUniform(u_shadowParams, frameUniforms.shadowParams);
                bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_Z | BGFX_STATE_DEPTH_TEST_LESS | cullFlag);
                bgfx::submit(kShadowView, m_shadowProgram);
            }

            if (canTransient) bgfx::setVertexBuffer(0, &tvb);
            else bgfx::setVertexBuffer(0, gPrim.vbh);
            bgfx::setIndexBuffer(gPrim.ibh);
            SubmitLitPrimitive(viewId, gpuModel, mat, instModelMtx, colorTint, emissive, frameUniforms, m_cachedAtmo, enableShadowMap);
        }
    }
}


} // namespace engine::renderer
