#pragma once

#include "engine/assets/SkeletalAnimator.hpp"
#include "engine/renderer/Camera.hpp"
#include "engine/renderer/GraphicsSettings.hpp"
#include "engine/renderer/ImGuiOverlay.hpp"
#include "engine/renderer/Mesh.hpp"

#include <SDL3/SDL_video.h>
#include <array>
#include <bgfx/bgfx.h>
#include <cstdint>
#include <glm/glm.hpp>
#include <memory>
#include <string>
#include <unordered_map>

namespace engine::renderer {

struct ScreenPostEffects {
    float vignette = 0.22f;
    float damageFlash = 0.0f;
    float stunWhiteout = 0.0f;
    float lowHealthDesat = 0.0f;
};

struct DirectionalLight {
    glm::vec3 directionToLight{0.55f, 0.78f, 0.30f};
    glm::vec3 color{1.0f, 0.96f, 0.88f};
    float intensity = 1.6f;
    glm::vec3 ambientColor{0.28f, 0.34f, 0.44f};
};

class Renderer {
public:
    bool Init(
        SDL_Window* window,
        uint32_t width,
        uint32_t height,
        const std::string& backendPreference = "auto",
        bool vsync = true);
    void Shutdown();

    /// Loads a VFS PNG/JPG as a BGRA-independent RGBA8 texture for ImGui art.
    [[nodiscard]] bgfx::TextureHandle LoadUiTexture(const std::string& vfsPath) const;
    /// Loads and caches a VFS texture handle cleanly (destroyed automatically on Shutdown).
    [[nodiscard]] bgfx::TextureHandle LoadCachedTexture(const std::string& vfsPath, bool repeatUv = false) const;
    /// Binds a tiled real camo overlay texture to stage 5 for subsequent weapon draws (clear with "", 0.0f).
    void SetWeaponCamoTexture(const std::string& vfsPath, float patternScale = 0.0f);

    void OnResize(uint32_t width, uint32_t height);
    void ApplyQualitySettings(const GraphicsQualitySettings& quality);
    void SetVsync(bool enabled);
    [[nodiscard]] bool IsVsync() const { return m_vsync; }
    [[nodiscard]] const GraphicsQualitySettings& QualitySettings() const { return m_quality; }

    void SetWeatherPreset(WeatherPreset preset) { m_weather = preset; }
    [[nodiscard]] WeatherPreset GetWeatherPreset() const { return m_weather; }

    void SetFlashlight(
        bool enabled,
        const glm::vec3& position,
        const glm::vec3& direction,
        float intensity = 3.2f,
        float cosOuterCone = 0.86f);
    static constexpr uint32_t kMaxDynamicLights = 16u;

    void SetDynamicLight(
        bool enabled,
        const glm::vec3& position,
        const glm::vec3& color,
        float intensity,
        float radius);
    void ClearDynamicLights();
    void AddDynamicLight(
        const glm::vec3& position,
        const glm::vec3& color,
        float intensity,
        float radius);
    void SetThermalVision(bool enabled) { m_thermalVision = enabled; }
    [[nodiscard]] bool IsThermalVision() const { return m_thermalVision; }
    void SetSsaoEnabled(bool enabled) { m_ssaoEnabled = enabled; }
    [[nodiscard]] bool IsSsaoEnabled() const { return m_ssaoEnabled; }
    void SetEnvironmentTexture(const std::string& vfsPath);
    void SetElapsedTime(float timeSec) { m_elapsedTimeSec = timeSec; }
    void SetScreenEffects(const ScreenPostEffects& fx) { m_screenFx = fx; }

    void BeginSplashFrame();
    void BeginFrame(const Camera& camera, const DirectionalLight& light);
    bgfx::TextureHandle CreateTextureRGBA8(uint32_t width, uint32_t height, const void* rgba8Data) const;
    void DestroyTexture(bgfx::TextureHandle& handle) const;
    void BeginViewmodelPass(const Camera& camera, float viewmodelFovDeg = 58.0f, bool clearDepth = true);
    void ResumeViewmodelPass();
    void EndViewmodelPass();
    void DrawModel(
        const GpuModel& model,
        const glm::mat4& worldTransform,
        bool castShadow = true);
    void DrawTintedModel(
        const GpuModel& model,
        const glm::mat4& worldTransform,
        const glm::vec4& colorTint,
        float emissive = 0.0f,
        bool castShadow = true);
    void DrawSkinnedModel(
        const GpuModel& gpuModel,
        const engine::assets::ModelData& cpuModel,
        const glm::mat4& worldTransform,
        const engine::assets::EvaluatedPose& pose,
        const glm::vec4& colorTint,
        float emissive = 0.0f,
        bool castShadow = true);
    void BeginWeaponPreview();
    void BeginPreviewViewmodelPass(const Camera& camera, float viewmodelFovDeg);
    void EndPreviewViewmodelPass();
    void BeginOperatorPreview();
    void BeginMapPreview(const glm::vec3& eyePos, const glm::vec3& targetPos);
    void DrawPreviewModel(
        const GpuModel& model,
        const glm::mat4& worldTransform,
        const glm::vec4& colorTint = glm::vec4(1.0f),
        float albedoBoost = 1.0f);
    void DrawPreviewSkinnedModel(
        const GpuModel& gpuModel,
        const engine::assets::ModelData& cpuModel,
        const glm::mat4& worldTransform,
        const engine::assets::EvaluatedPose& pose,
        const glm::vec4& colorTint = glm::vec4(1.0f));
    [[nodiscard]] uint16_t PreviewTextureHandleIdx() const;
    [[nodiscard]] bool HasPreviewTexture() const { return bgfx::isValid(m_previewFb); }
    [[nodiscard]] uint16_t MapPreviewTextureHandleIdx() const;
    [[nodiscard]] bool HasMapPreviewTexture() const { return bgfx::isValid(m_mapPreviewFb); }
    [[nodiscard]] bool OriginBottomLeft() const { return bgfx::getCaps()->originBottomLeft; }

    void RequestScreenshot(const std::string& pngPath);
    void EndFrame();

    [[nodiscard]] ImGuiOverlay& Overlay() { return m_imgui; }
    [[nodiscard]] const char* BackendName() const;
    [[nodiscard]] uint32_t Width() const { return m_width; }
    [[nodiscard]] uint32_t Height() const { return m_height; }
    [[nodiscard]] const glm::vec3& CurrentCameraPos() const { return m_currentCameraPos; }
    [[nodiscard]] const glm::vec3& CurrentCameraRight() const { return m_currentCameraRight; }
    [[nodiscard]] const glm::vec3& CurrentCameraUp() const { return m_currentCameraUp; }
    [[nodiscard]] const glm::vec3& CurrentCameraForward() const { return m_currentCameraForward; }
    void BindVfxSceneUniforms() const;

private:
    struct FrameUniformData {
        float lightDir[4]{};
        float lightColor[4]{};
        float ambient[4]{};
        float camPos[4]{};
        float fog[4]{};
        float post[4]{};
        float shadowParams[4]{};
        float flashlightPos[4]{};
        float flashlightDir[4]{};
        float dynLightPos[kMaxDynamicLights][4]{};
        float dynLightColor[kMaxDynamicLights][4]{};
        uint32_t activeDynLights = 0;
    };

    void BeginPreviewPass(
        bgfx::FrameBufferHandle fb,
        bgfx::ViewId viewId,
        const char* viewName,
        uint16_t fbW,
        uint16_t fbH,
        const glm::vec3& eyePos,
        const glm::vec3& targetPos,
        float fovDeg,
        float farClip);
    void SubmitSkinnedInternal(
        bgfx::ViewId viewId,
        const GpuModel& gpuModel,
        const engine::assets::ModelData& cpuModel,
        const glm::mat4& worldTransform,
        const engine::assets::EvaluatedPose& pose,
        const glm::vec4& colorTint,
        float emissive,
        bool castShadow,
        const FrameUniformData& frameUniforms);
    void EnsureShadowResources();
    void EnsurePostResources();
    void DestroyPostResources();
    void SubmitFullscreenQuad(bgfx::ViewId viewId, bgfx::ProgramHandle program, uint64_t state) const;
    void CreateSkyDomeMesh();
    [[nodiscard]] bool IsTransformedBoxVisible(const glm::mat4& mtx, const glm::vec3& localMin, const glm::vec3& localMax) const;
    [[nodiscard]] FrameUniformData BuildSceneFrameUniforms(bool hdrTarget) const;
    [[nodiscard]] FrameUniformData BuildStudioPreviewUniforms() const;
    void SubmitLitPrimitive(
        bgfx::ViewId viewId,
        const GpuModel& model,
        const GpuMaterial& mat,
        const glm::mat4& modelMtx,
        const glm::vec4& colorTint,
        float emissive,
        const FrameUniformData& frameUniforms,
        const WeatherAtmosphere& atmo,
        bool enableShadowMap) const;

    bool m_initialized = false;
    uint32_t m_width = 1280;
    uint32_t m_height = 720;
    uint32_t m_sceneWidth = 1280;
    uint32_t m_sceneHeight = 720;
    uint32_t m_sceneMsaaSamples = 0;
    uint32_t m_bloomWidth = 640;
    uint32_t m_bloomHeight = 360;
    bool m_vsync = true;

    bgfx::ProgramHandle m_litProgram = BGFX_INVALID_HANDLE;
    bgfx::ProgramHandle m_shadowProgram = BGFX_INVALID_HANDLE;
    bgfx::ProgramHandle m_skyProgram = BGFX_INVALID_HANDLE;
    bgfx::ProgramHandle m_bloomProgram = BGFX_INVALID_HANDLE;
    bgfx::ProgramHandle m_compositeProgram = BGFX_INVALID_HANDLE;
    bgfx::TextureHandle m_whiteTexture = BGFX_INVALID_HANDLE;
    bgfx::TextureHandle m_flatNormalTexture = BGFX_INVALID_HANDLE;
    bgfx::TextureHandle m_detailTexture = BGFX_INVALID_HANDLE;
    bgfx::TextureHandle m_camoOverrideTexture = BGFX_INVALID_HANDLE;
    float m_camoPatternScale = 0.0f;
    mutable std::unordered_map<std::string, bgfx::TextureHandle> m_cachedTextures;
    bgfx::TextureHandle m_envTexture = BGFX_INVALID_HANDLE;
    std::string m_loadedEnvPath;
    bgfx::FrameBufferHandle m_shadowFb = BGFX_INVALID_HANDLE;
    glm::mat4 m_lightMtxFar{1.0f};
    bgfx::FrameBufferHandle m_sceneHdrFb = BGFX_INVALID_HANDLE;
    bgfx::FrameBufferHandle m_bloomFb0 = BGFX_INVALID_HANDLE;
    bgfx::FrameBufferHandle m_bloomFb1 = BGFX_INVALID_HANDLE;
    bgfx::FrameBufferHandle m_previewFb = BGFX_INVALID_HANDLE;
    bgfx::FrameBufferHandle m_mapPreviewFb = BGFX_INVALID_HANDLE;
    bgfx::ViewId m_activePreviewView = 3;
    bgfx::VertexBufferHandle m_skyVbh = BGFX_INVALID_HANDLE;
    bgfx::IndexBufferHandle m_skyIbh = BGFX_INVALID_HANDLE;
    bgfx::VertexLayout m_postLayout{};
    uint32_t m_shadowMapSize = 0;

    bgfx::UniformHandle u_texColor = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle u_texNormal = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle u_texOrm = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle u_texEmissive = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle u_texDetail = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle u_envMap = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle u_envParams = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle u_emissiveParams = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle u_alphaParams = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle u_texBloom = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle u_sceneDepth = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle u_ssaoParams = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle u_shadowMap = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle u_lightMtx = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle u_lightMtxFar = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle u_cascadeParams = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle u_lightDir = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle u_lightColor = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle u_ambientColor = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle u_cameraPos = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle u_baseColorFactor = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle u_materialParams = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle u_fogColor = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle u_postParams = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle u_postTexel = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle u_postEffects = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle u_shadowParams = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle u_flashlightPos = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle u_flashlightDir = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle u_dynLightPos = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle u_dynLightColor = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle u_skyZenith = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle u_skyHorizon = BGFX_INVALID_HANDLE;

    GraphicsQualitySettings m_quality{};
    WeatherPreset m_weather = WeatherPreset::Daylight;
    WeatherAtmosphere m_cachedAtmo{};
    FrameUniformData m_cachedFrameUniforms{};
    std::array<glm::vec4, 6> m_frustumPlanes{};
    bool m_hasFrustum = false;
    ScreenPostEffects m_screenFx{};
    bool m_inSplashFrame = false;
    bool m_hdrActiveThisFrame = false;
    DirectionalLight m_currentLight{};
    glm::vec3 m_currentCameraPos{0.0f};
    glm::vec3 m_currentCameraRight{1.0f, 0.0f, 0.0f};
    glm::vec3 m_currentCameraUp{0.0f, 1.0f, 0.0f};
    glm::vec3 m_currentCameraForward{0.0f, 0.0f, -1.0f};
    glm::mat4 m_lightMtx{1.0f};

    bool m_flashlightEnabled = false;
    glm::vec3 m_flashlightPos{0.0f};
    glm::vec3 m_flashlightDir{0.0f, 0.0f, -1.0f};
    float m_flashlightIntensity = 0.0f;
    float m_flashlightCosOuter = 0.86f;

    bool m_dynLightEnabled = false;
    glm::vec3 m_dynLightPos{0.0f};
    glm::vec3 m_dynLightColor{1.0f, 0.65f, 0.25f};
    float m_dynLightIntensity = 0.0f;
    float m_dynLightRadius = 0.0f;
    struct ExtraDynLight {
        glm::vec3 pos{0.0f};
        glm::vec3 color{1.0f};
        float intensity = 0.0f;
        float radius = 0.0f;
    };
    std::vector<ExtraDynLight> m_extraDynLights;

    bool m_thermalVision = false;
    bool m_ssaoEnabled = true;
    float m_elapsedTimeSec = 0.0f;
    bgfx::ViewId m_activeSceneView = 1;
    bool m_inViewmodelPass = false;

    std::unique_ptr<bgfx::CallbackI> m_callback;
    std::string m_pendingScreenshotPath;
    ImGuiOverlay m_imgui;
};

} // namespace engine::renderer
