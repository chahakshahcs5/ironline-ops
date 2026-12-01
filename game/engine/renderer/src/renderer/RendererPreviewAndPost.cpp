#include "engine/renderer/Renderer.hpp"
#include "engine/renderer/ShaderManager.hpp"
#include "engine/core/Log.hpp"

#include <algorithm>
#include <cmath>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

namespace engine::renderer {

void Renderer::SubmitFullscreenQuad(bgfx::ViewId viewId, bgfx::ProgramHandle program, uint64_t state) const {
    if (!bgfx::isValid(program) ||
        bgfx::getAvailTransientVertexBuffer(4, m_postLayout) < 4 ||
        bgfx::getAvailTransientIndexBuffer(6) < 6) {
        return;
    }
    struct PostVertex {
        float x, y;
        float u, v;
    };
    bgfx::TransientVertexBuffer tvb{};
    bgfx::TransientIndexBuffer tib{};
    bgfx::allocTransientVertexBuffer(&tvb, 4, m_postLayout);
    bgfx::allocTransientIndexBuffer(&tib, 6);

    const bool originBot = bgfx::getCaps()->originBottomLeft;
    const float vTop = originBot ? 1.0f : 0.0f;
    const float vBot = originBot ? 0.0f : 1.0f;

    auto* v = reinterpret_cast<PostVertex*>(tvb.data);
    v[0] = {0.0f, 0.0f, 0.0f, vTop};
    v[1] = {1.0f, 0.0f, 1.0f, vTop};
    v[2] = {1.0f, 1.0f, 1.0f, vBot};
    v[3] = {0.0f, 1.0f, 0.0f, vBot};

    auto* idx = reinterpret_cast<uint16_t*>(tib.data);
    idx[0] = 0; idx[1] = 1; idx[2] = 2;
    idx[3] = 0; idx[4] = 2; idx[5] = 3;

    bgfx::setVertexBuffer(0, &tvb);
    bgfx::setIndexBuffer(&tib);
    bgfx::setState(state);
    bgfx::submit(viewId, program);
}

Renderer::FrameUniformData Renderer::BuildStudioPreviewUniforms() const {
    FrameUniformData u;
    u.lightDir[0] = 0.52f;
    u.lightDir[1] = 0.68f;
    u.lightDir[2] = 0.52f;
    u.lightColor[0] = 1.0f;
    u.lightColor[1] = 0.96f;
    u.lightColor[2] = 0.90f;
    u.lightColor[3] = 2.55f;
    u.ambient[0] = 0.34f;
    u.ambient[1] = 0.37f;
    u.ambient[2] = 0.44f;
    u.ambient[3] = 1.0f;
    u.camPos[0] = 0.0f;
    u.camPos[1] = 0.30f;
    u.camPos[2] = 1.15f;
    u.camPos[3] = 1.0f;
    u.post[0] = 1.0f;
    u.post[1] = 0.22f;

    // Crisp 3-point studio photography rig: cool fill front-right + warm copper rim back-left
    u.dynLightPos[0][0] = 0.65f;
    u.dynLightPos[0][1] = 0.80f;
    u.dynLightPos[0][2] = 1.35f;
    u.dynLightPos[0][3] = 5.0f;
    u.dynLightColor[0][0] = 0.74f;
    u.dynLightColor[0][1] = 0.86f;
    u.dynLightColor[0][2] = 1.0f;
    u.dynLightColor[0][3] = 1.45f;

    u.dynLightPos[1][0] = -1.25f;
    u.dynLightPos[1][1] = 0.55f;
    u.dynLightPos[1][2] = -0.95f;
    u.dynLightPos[1][3] = 5.0f;
    u.dynLightColor[1][0] = 1.0f;
    u.dynLightColor[1][1] = 0.76f;
    u.dynLightColor[1][2] = 0.48f;
    u.dynLightColor[1][3] = 1.75f;

    u.flashlightPos[0] = -0.95f;
    u.flashlightPos[1] = 0.80f;
    u.flashlightPos[2] = 0.85f;
    u.flashlightPos[3] = 0.85f;
    u.flashlightDir[0] = 0.60f;
    u.flashlightDir[1] = -0.45f;
    u.flashlightDir[2] = -0.66f;
    u.flashlightDir[3] = 0.50f;
    return u;
}

void Renderer::BeginPreviewPass(
    bgfx::FrameBufferHandle fb,
    bgfx::ViewId viewId,
    const char* viewName,
    uint16_t fbW,
    uint16_t fbH,
    const glm::vec3& eyePos,
    const glm::vec3& targetPos,
    float fovDeg,
    float farClip) {
    if (!m_initialized || !bgfx::isValid(fb)) {
        return;
    }
    m_activePreviewView = viewId;
    bgfx::setViewName(viewId, viewName);
    bgfx::setViewFrameBuffer(viewId, fb);
    bgfx::setViewClear(viewId, BGFX_CLEAR_COLOR | BGFX_CLEAR_DEPTH, 0x171c27ff, 1.0f, 0);
    bgfx::setViewRect(viewId, 0, 0, fbW, fbH);

    const glm::mat4 view = glm::lookAtRH(eyePos, targetPos, glm::vec3(0.0f, 1.0f, 0.0f));
    const float aspect = static_cast<float>(fbW) / static_cast<float>(std::max<uint16_t>(1, fbH));
    const glm::mat4 proj = bgfx::getCaps()->homogeneousDepth
        ? glm::perspectiveRH_NO(glm::radians(fovDeg), aspect, 0.05f, farClip)
        : glm::perspectiveRH_ZO(glm::radians(fovDeg), aspect, 0.05f, farClip);
    bgfx::setViewTransform(viewId, glm::value_ptr(view), glm::value_ptr(proj));
    bgfx::touch(viewId);
}

void Renderer::BeginWeaponPreview() {
    BeginPreviewPass(
        m_previewFb, 3, "WeaponPreview", 1280, 720,
        glm::vec3(0.0f, 0.015f, 0.49f), glm::vec3(0.0f, 0.0f, 0.0f), 26.0f, 20.0f);
}

void Renderer::BeginPreviewViewmodelPass(const Camera& camera, float viewmodelFovDeg) {
    if (!m_initialized || !bgfx::isValid(m_previewFb)) {
        return;
    }
    constexpr bgfx::ViewId kPreviewView = 3;
    constexpr uint16_t kFbW = 1280;
    constexpr uint16_t kFbH = 720;
    const float aspect = static_cast<float>(kFbW) / static_cast<float>(kFbH);
    const float fov = std::clamp(viewmodelFovDeg, 28.0f, 74.0f);
    const glm::mat4 view = camera.ViewMatrix();
    const glm::mat4 proj = bgfx::getCaps()->homogeneousDepth
        ? glm::perspectiveRH_NO(glm::radians(fov), aspect, 0.02f, 6.0f)
        : glm::perspectiveRH_ZO(glm::radians(fov), aspect, 0.02f, 6.0f);

    bgfx::setViewName(kPreviewView, "WeaponGameViewPreview");
    bgfx::setViewFrameBuffer(kPreviewView, m_previewFb);
    bgfx::setViewClear(kPreviewView, BGFX_CLEAR_COLOR | BGFX_CLEAR_DEPTH, 0x171c27ff, 1.0f, 0);
    bgfx::setViewRect(kPreviewView, 0, 0, kFbW, kFbH);
    bgfx::setViewTransform(kPreviewView, glm::value_ptr(view), glm::value_ptr(proj));
    bgfx::touch(kPreviewView);

    m_activePreviewView = kPreviewView;
    m_activeSceneView = kPreviewView;
    m_inViewmodelPass = true;
}

void Renderer::EndPreviewViewmodelPass() {
    m_activeSceneView = 1;
    m_inViewmodelPass = false;
}

void Renderer::BeginOperatorPreview() {
    BeginPreviewPass(
        m_previewFb, 3, "OperatorPreview", 1280, 720,
        glm::vec3(0.0f, 0.51f, 1.56f), glm::vec3(0.0f, 0.49f, 0.0f), 33.0f, 20.0f);
}

void Renderer::BeginMapPreview(const glm::vec3& eyePos, const glm::vec3& targetPos) {
    BeginPreviewPass(
        m_mapPreviewFb, 4, "MapPreview", 1024, 640,
        eyePos, targetPos, 32.0f, 240.0f);
}

void Renderer::DrawPreviewModel(
    const GpuModel& model,
    const glm::mat4& worldTransform,
    const glm::vec4& colorTint,
    float albedoBoost) {
    if (!m_initialized || !model.IsValid()) {
        return;
    }
    const glm::vec4 previewTint{
        colorTint.r * albedoBoost,
        colorTint.g * albedoBoost,
        colorTint.b * albedoBoost,
        colorTint.a};
    const FrameUniformData previewUniforms = BuildStudioPreviewUniforms();
    const auto& materials = model.Materials();
    for (const auto& inst : model.Instances()) {
        const glm::mat4 modelMtx = worldTransform * inst.worldTransform;
        for (const auto& prim : inst.primitives) {
            if (!bgfx::isValid(prim.vbh) || !bgfx::isValid(prim.ibh)) continue;
            GpuMaterial mat{};
            if (prim.materialIndex >= 0 && static_cast<size_t>(prim.materialIndex) < materials.size()) {
                mat = materials[static_cast<size_t>(prim.materialIndex)];
            }
            bgfx::setVertexBuffer(0, prim.vbh);
            bgfx::setIndexBuffer(prim.ibh);
            SubmitLitPrimitive(m_activePreviewView, model, mat, modelMtx, previewTint, 0.0f, previewUniforms, m_cachedAtmo, false);
        }
    }
}

void Renderer::DrawPreviewSkinnedModel(
    const GpuModel& gpuModel,
    const engine::assets::ModelData& cpuModel,
    const glm::mat4& worldTransform,
    const engine::assets::EvaluatedPose& pose,
    const glm::vec4& colorTint) {
    if (!m_initialized || !gpuModel.IsValid()) {
        return;
    }
    if (gpuModel.Instances().size() != cpuModel.instances.size()) {
        DrawPreviewModel(gpuModel, worldTransform, colorTint);
        return;
    }
    const FrameUniformData previewUniforms = BuildStudioPreviewUniforms();
    SubmitSkinnedInternal(m_activePreviewView, gpuModel, cpuModel, worldTransform, pose, colorTint, 0.0f, false, previewUniforms);
}

uint16_t Renderer::PreviewTextureHandleIdx() const {
    if (!bgfx::isValid(m_previewFb)) return 0;
    return bgfx::getTexture(m_previewFb, 0).idx;
}

uint16_t Renderer::MapPreviewTextureHandleIdx() const {
    if (!bgfx::isValid(m_mapPreviewFb)) return 0;
    return bgfx::getTexture(m_mapPreviewFb, 0).idx;
}

void Renderer::RequestScreenshot(const std::string& pngPath) {
    m_pendingScreenshotPath = pngPath;
}

void Renderer::EndFrame() {
    if (!m_initialized) {
        return;
    }

    if (!m_inSplashFrame && m_hdrActiveThisFrame && bgfx::isValid(m_sceneHdrFb)) {
        const bgfx::Caps* caps = bgfx::getCaps();
        const glm::mat4 ortho = caps->homogeneousDepth
            ? glm::orthoRH_NO(0.0f, 1.0f, 1.0f, 0.0f, -1.0f, 1.0f)
            : glm::orthoRH_ZO(0.0f, 1.0f, 1.0f, 0.0f, -1.0f, 1.0f);
        const uint64_t postState = BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A;
        const bool bloomReady = m_quality.bloomEnabled &&
            bgfx::isValid(m_bloomProgram) &&
            bgfx::isValid(m_bloomFb0) &&
            bgfx::isValid(m_bloomFb1);

        if (bloomReady) {
            // View 10: Bright extract + downsample HDR scene -> Bloom0
            constexpr bgfx::ViewId kExtractView = 10;
            bgfx::setViewName(kExtractView, "BloomExtract");
            bgfx::setViewFrameBuffer(kExtractView, m_bloomFb0);
            bgfx::setViewRect(kExtractView, 0, 0, static_cast<uint16_t>(m_bloomWidth), static_cast<uint16_t>(m_bloomHeight));
            bgfx::setViewTransform(kExtractView, nullptr, glm::value_ptr(ortho));
            const float exTexel[4]{
                1.0f / static_cast<float>(std::max(1u, m_sceneWidth)),
                1.0f / static_cast<float>(std::max(1u, m_sceneHeight)),
                0.0f,
                1.08f};
            bgfx::setTexture(0, u_texColor, bgfx::getTexture(m_sceneHdrFb, 0));
            bgfx::setUniform(u_postTexel, exTexel);
            SubmitFullscreenQuad(kExtractView, m_bloomProgram, postState);

            // View 11: Blur Horizontal Bloom0 -> Bloom1
            constexpr bgfx::ViewId kBlurHView = 11;
            bgfx::setViewName(kBlurHView, "BloomBlurH");
            bgfx::setViewFrameBuffer(kBlurHView, m_bloomFb1);
            bgfx::setViewRect(kBlurHView, 0, 0, static_cast<uint16_t>(m_bloomWidth), static_cast<uint16_t>(m_bloomHeight));
            bgfx::setViewTransform(kBlurHView, nullptr, glm::value_ptr(ortho));
            const float hTexel[4]{
                1.0f / static_cast<float>(std::max(1u, m_bloomWidth)),
                1.0f / static_cast<float>(std::max(1u, m_bloomHeight)),
                1.0f,
                1.08f};
            bgfx::setTexture(0, u_texColor, bgfx::getTexture(m_bloomFb0, 0));
            bgfx::setUniform(u_postTexel, hTexel);
            SubmitFullscreenQuad(kBlurHView, m_bloomProgram, postState);

            // View 12: Blur Vertical Bloom1 -> Bloom0
            constexpr bgfx::ViewId kBlurVView = 12;
            bgfx::setViewName(kBlurVView, "BloomBlurV");
            bgfx::setViewFrameBuffer(kBlurVView, m_bloomFb0);
            bgfx::setViewRect(kBlurVView, 0, 0, static_cast<uint16_t>(m_bloomWidth), static_cast<uint16_t>(m_bloomHeight));
            bgfx::setViewTransform(kBlurVView, nullptr, glm::value_ptr(ortho));
            const float vTexel[4]{
                1.0f / static_cast<float>(std::max(1u, m_bloomWidth)),
                1.0f / static_cast<float>(std::max(1u, m_bloomHeight)),
                2.0f,
                1.08f};
            bgfx::setTexture(0, u_texColor, bgfx::getTexture(m_bloomFb1, 0));
            bgfx::setUniform(u_postTexel, vTexel);
            SubmitFullscreenQuad(kBlurVView, m_bloomProgram, postState);
        }

        // View 13: Final HDR Composite + ACES + Bloom + Screen FX -> Backbuffer
        constexpr bgfx::ViewId kCompositeView = 13;
        bgfx::setViewName(kCompositeView, "PostComposite");
        bgfx::setViewFrameBuffer(kCompositeView, BGFX_INVALID_HANDLE);
        bgfx::setViewRect(kCompositeView, 0, 0, static_cast<uint16_t>(m_width), static_cast<uint16_t>(m_height));
        bgfx::setViewTransform(kCompositeView, nullptr, glm::value_ptr(ortho));
        const float compParams[4]{
            m_quality.acesToneMapping ? 1.0f : 0.0f,
            bloomReady ? 0.42f : 0.0f,
            m_thermalVision ? 1.0f : 0.0f,
            m_elapsedTimeSec};
        const float compFx[4]{
            m_screenFx.vignette,
            m_screenFx.damageFlash,
            m_screenFx.stunWhiteout,
            m_screenFx.lowHealthDesat};
        const float compTexel[4]{
            1.0f / static_cast<float>(std::max(1u, m_sceneWidth)),
            1.0f / static_cast<float>(std::max(1u, m_sceneHeight)),
            0.22f,
            1.0f};
        bgfx::TextureHandle sceneDepthTex{};
        if (bgfx::isValid(m_sceneHdrFb)) {
            sceneDepthTex = bgfx::getTexture(m_sceneHdrFb, 1);
        }
        bgfx::setTexture(0, u_texColor, bgfx::getTexture(m_sceneHdrFb, 0));
        bgfx::setTexture(1, u_texBloom, bloomReady ? bgfx::getTexture(m_bloomFb0, 0) : m_whiteTexture);
        bgfx::setTexture(2, u_sceneDepth, bgfx::isValid(sceneDepthTex) ? sceneDepthTex : m_whiteTexture);
        const float ssaoParams[4]{
            (m_quality.aoEnabled && m_ssaoEnabled) ? 1.0f : 0.0f,
            m_quality.preset == GraphicsQualityPreset::Ultra ? 0.095f :
            (m_quality.preset == GraphicsQualityPreset::High ? 0.075f : 0.055f),
            0.012f,
            0.0f};
        bgfx::setUniform(u_ssaoParams, ssaoParams);
        bgfx::setUniform(u_postParams, compParams);
        bgfx::setUniform(u_postEffects, compFx);
        bgfx::setUniform(u_postTexel, compTexel);
        SubmitFullscreenQuad(kCompositeView, m_compositeProgram, postState);
    }

    bgfx::setViewFrameBuffer(255, BGFX_INVALID_HANDLE);
    m_imgui.EndFrameAndRender();
    if (!m_pendingScreenshotPath.empty()) {
        bgfx::requestScreenShot(BGFX_INVALID_HANDLE, m_pendingScreenshotPath.c_str());
        m_pendingScreenshotPath.clear();
    }
    bgfx::frame();
}

void Renderer::BindVfxSceneUniforms() const {
    bgfx::setUniform(u_lightDir, m_cachedFrameUniforms.lightDir);
    bgfx::setUniform(u_lightColor, m_cachedFrameUniforms.lightColor);
    bgfx::setUniform(u_ambientColor, m_cachedFrameUniforms.ambient);
    bgfx::setUniform(u_cameraPos, m_cachedFrameUniforms.camPos);
    bgfx::setUniform(u_fogColor, m_cachedFrameUniforms.fog);
    bgfx::setUniform(u_postParams, m_cachedFrameUniforms.post);
}


} // namespace engine::renderer
