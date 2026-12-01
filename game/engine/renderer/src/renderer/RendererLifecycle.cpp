#include "engine/renderer/Renderer.hpp"
#include "engine/assets/ImageLoader.hpp"
#include "engine/renderer/ShaderManager.hpp"
#include "engine/core/Log.hpp"

#include <bgfx/platform.h>
#include <SDL3/SDL_properties.h>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdarg>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <vector>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

#if defined(_MSC_VER)
#pragma warning(push)
#pragma warning(disable: 4996)
#endif
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image_write.h>
#if defined(_MSC_VER)
#pragma warning(pop)
#endif

namespace engine::renderer {

namespace {

// Neutral concrete/panel grunge used as triplanar detail on glTF materials that
// ship without a base color texture (blockout map geometry, fallback props).
// It keeps authored tints intact while adding believable surface breakup.
bgfx::TextureHandle CreateDetailTexture() {
    constexpr uint32_t kSize = 256;
    std::vector<uint8_t> pixels(static_cast<size_t>(kSize) * kSize * 4u);

    const auto hash = [](uint32_t x, uint32_t y) -> float {
        uint32_t h = x * 374761393u + y * 668265263u;
        h = (h ^ (h >> 13)) * 1274126177u;
        return static_cast<float>(h & 0xFFFFu) / 65535.0f;
    };
    const auto valueNoise = [&](float x, float y, uint32_t period) -> float {
        const uint32_t xi = static_cast<uint32_t>(std::floor(x));
        const uint32_t yi = static_cast<uint32_t>(std::floor(y));
        const float fx = x - std::floor(x);
        const float fy = y - std::floor(y);
        const float sx = fx * fx * (3.0f - 2.0f * fx);
        const float sy = fy * fy * (3.0f - 2.0f * fy);
        const auto at = [&](uint32_t ax, uint32_t ay) {
            return hash((ax + 8191u) % period, (ay + 8191u) % period);
        };
        const float a = glm::mix(at(xi, yi), at(xi + 1u, yi), sx);
        const float b = glm::mix(at(xi, yi + 1u), at(xi + 1u, yi + 1u), sx);
        return glm::mix(a, b, sy);
    };

    for (uint32_t y = 0; y < kSize; ++y) {
        for (uint32_t x = 0; x < kSize; ++x) {
            const float fx = static_cast<float>(x) / kSize;
            const float fy = static_cast<float>(y) / kSize;
            float n = valueNoise(fx * 8.0f, fy * 8.0f, 8u) * 0.55f;
            n += valueNoise(fx * 24.0f, fy * 24.0f, 24u) * 0.30f;
            n += valueNoise(fx * 96.0f, fy * 96.0f, 96u) * 0.15f;
            const bool seam = (x % 64u) < 2u || (y % 64u) < 2u;
            const float grime = glm::smoothstep(0.32f, 0.78f, n);
            float v = 0.74f + 0.26f * grime;
            if (seam) v *= 0.74f;
            const uint8_t b = static_cast<uint8_t>(glm::clamp(v, 0.0f, 1.0f) * 255.0f);
            uint8_t* dst = &pixels[(static_cast<size_t>(y) * kSize + x) * 4u];
            dst[0] = b;
            dst[1] = b;
            dst[2] = b;
            dst[3] = 255;
        }
    }

    return CreateMipmappedTextureRGBA8(
        kSize, kSize, pixels.data(),
        BGFX_SAMPLER_MIN_ANISOTROPIC | BGFX_SAMPLER_MAG_ANISOTROPIC);
}

uint16_t FloatToHalf(float value) {
    uint32_t bits = 0;
    std::memcpy(&bits, &value, sizeof(bits));
    const uint32_t sign = (bits >> 16u) & 0x8000u;
    int exp = static_cast<int>((bits >> 23u) & 0xFFu) - 127 + 15;
    const uint32_t mantissa = bits & 0x7FFFFFu;
    if (exp <= 0) return static_cast<uint16_t>(sign);
    if (exp >= 31) return static_cast<uint16_t>(sign | 0x7C00u);
    return static_cast<uint16_t>(sign | (static_cast<uint32_t>(exp) << 10u) | (mantissa >> 13u));
}

bgfx::TextureHandle CreateEnvironmentTexture(const std::string& vfsPath = "textures/env/courtyard_1k.hdr") {
    engine::assets::DecodedHdr hdr;
    const std::string& path = vfsPath.empty() ? std::string("textures/env/courtyard_1k.hdr") : vfsPath;
    if (!engine::assets::LoadHdrFromVfs(path, hdr) ||
        hdr.width == 0 || hdr.height == 0) {
        return BGFX_INVALID_HANDLE;
    }
    std::vector<uint16_t> pixels(static_cast<size_t>(hdr.width) * hdr.height * 4u);
    for (size_t i = 0; i < static_cast<size_t>(hdr.width) * hdr.height; ++i) {
        pixels[i * 4u + 0u] = FloatToHalf(hdr.rgb[i * 3u + 0u]);
        pixels[i * 4u + 1u] = FloatToHalf(hdr.rgb[i * 3u + 1u]);
        pixels[i * 4u + 2u] = FloatToHalf(hdr.rgb[i * 3u + 2u]);
        pixels[i * 4u + 3u] = FloatToHalf(1.0f);
    }
    return bgfx::createTexture2D(
        static_cast<uint16_t>(hdr.width), static_cast<uint16_t>(hdr.height), false, 1,
        bgfx::TextureFormat::RGBA16F,
        BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP,
        bgfx::copy(pixels.data(), static_cast<uint32_t>(pixels.size() * sizeof(uint16_t))));
}

class RendererCallback final : public bgfx::CallbackI {
public:
    void fatal(const char* filePath, uint16_t line, bgfx::Fatal::Enum code, const char* str) override {
        ENGINE_FATAL("bgfx fatal ({}) at {}:{}: {}", static_cast<int>(code), filePath ? filePath : "", line, str ? str : "");
        std::abort();
    }
    void traceVargs(const char*, uint16_t, const char*, va_list) override {}
    void profilerBegin(const char*, uint32_t, const char*, uint16_t) override {}
    void profilerBeginLiteral(const char*, uint32_t, const char*, uint16_t) override {}
    void profilerEnd() override {}
    uint32_t cacheReadSize(uint64_t) override { return 0; }
    bool cacheRead(uint64_t, void*, uint32_t) override { return false; }
    void cacheWrite(uint64_t, const void*, uint32_t) override {}
    void captureBegin(uint32_t, uint32_t, uint32_t, bgfx::TextureFormat::Enum, bool) override {}
    void captureEnd() override {}
    void captureFrame(const void*, uint32_t) override {}

    void screenShot(
        const char* filePath,
        uint32_t width,
        uint32_t height,
        uint32_t pitch,
        const void* data,
        uint32_t /*size*/,
        bool yflip) override {
        if (!filePath || !data || width == 0 || height == 0) {
            return;
        }
        std::vector<uint8_t> rgba(static_cast<size_t>(width) * height * 4);
        const auto* srcBytes = static_cast<const uint8_t*>(data);
        for (uint32_t y = 0; y < height; ++y) {
            const uint32_t srcY = yflip ? (height - 1u - y) : y;
            const uint8_t* row = srcBytes + static_cast<size_t>(srcY) * pitch;
            uint8_t* dst = rgba.data() + static_cast<size_t>(y) * width * 4;
            for (uint32_t x = 0; x < width; ++x) {
                dst[x * 4 + 0] = row[x * 4 + 2]; // R
                dst[x * 4 + 1] = row[x * 4 + 1]; // G
                dst[x * 4 + 2] = row[x * 4 + 0]; // B
                dst[x * 4 + 3] = 255;            // Opaque A
            }
        }
        const std::filesystem::path outPath(filePath);
        if (outPath.has_parent_path()) {
            std::error_code ec;
            std::filesystem::create_directories(outPath.parent_path(), ec);
        }
        if (stbi_write_png(filePath, static_cast<int>(width), static_cast<int>(height), 4, rgba.data(), static_cast<int>(width * 4))) {
            ENGINE_INFO("Saved screenshot ({}x{}) to '{}'", width, height, filePath);
        } else {
            ENGINE_WARN("Failed to write screenshot '{}'", filePath);
        }
    }
};

bgfx::RendererType::Enum ParseBackend(const std::string& pref) {
    std::string lower = pref;
    std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });

    if (lower == "d3d11")    return bgfx::RendererType::Direct3D11;
    if (lower == "d3d12")    return bgfx::RendererType::Direct3D12;
    if (lower == "vulkan")   return bgfx::RendererType::Vulkan;
    if (lower == "opengl")   return bgfx::RendererType::OpenGL;
    if (lower == "opengles") return bgfx::RendererType::OpenGLES;

#if defined(_WIN32)
    return bgfx::RendererType::Direct3D11;
#elif defined(__ANDROID__) || defined(__EMSCRIPTEN__)
    return bgfx::RendererType::OpenGLES;
#else
    return bgfx::RendererType::Vulkan;
#endif
}

bool PopulatePlatformData(SDL_Window* window, bgfx::PlatformData& pd) {
    SDL_PropertiesID props = SDL_GetWindowProperties(window);
    if (props == 0) {
        ENGINE_ERROR("SDL_GetWindowProperties failed: {}", SDL_GetError());
        return false;
    }

#if defined(_WIN32)
    pd.nwh = SDL_GetPointerProperty(props, SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr);
    return pd.nwh != nullptr;
#elif defined(__ANDROID__)
    pd.nwh = SDL_GetPointerProperty(props, SDL_PROP_WINDOW_ANDROID_WINDOW_POINTER, nullptr);
    return pd.nwh != nullptr;
#elif defined(__EMSCRIPTEN__)
    pd.nwh = const_cast<char*>("#canvas");
    return true;
#elif defined(__linux__)
    if (void* wlSurface = SDL_GetPointerProperty(props, SDL_PROP_WINDOW_WAYLAND_SURFACE_POINTER, nullptr)) {
        pd.ndt = SDL_GetPointerProperty(props, SDL_PROP_WINDOW_WAYLAND_DISPLAY_POINTER, nullptr);
        pd.nwh = wlSurface;
        pd.type = bgfx::NativeWindowHandleType::Wayland;
        return true;
    }
    pd.ndt = SDL_GetPointerProperty(props, SDL_PROP_WINDOW_X11_DISPLAY_POINTER, nullptr);
    Sint64 x11Win = SDL_GetNumberProperty(props, SDL_PROP_WINDOW_X11_WINDOW_NUMBER, 0);
    pd.nwh = reinterpret_cast<void*>(static_cast<uintptr_t>(x11Win));
    return pd.nwh != nullptr;
#else
    return false;
#endif
}

} // namespace

bool Renderer::Init(
    SDL_Window* window,
    uint32_t width,
    uint32_t height,
    const std::string& backendPreference,
    bool vsync) {
    if (m_initialized) {
        return true;
    }

    m_width = std::max(1u, width);
    m_height = std::max(1u, height);
    m_vsync = vsync;

    bgfx::Init init;
    m_callback = std::make_unique<RendererCallback>();
    init.callback = m_callback.get();
    init.type = ParseBackend(backendPreference);
    init.resolution.width = m_width;
    init.resolution.height = m_height;
    init.resolution.reset = m_vsync ? BGFX_RESET_VSYNC : BGFX_RESET_NONE;

    if (!PopulatePlatformData(window, init.platformData)) {
        ENGINE_ERROR("Renderer::Init: failed to obtain native window handle");
        return false;
    }

    // Required on platforms where render thread is driven manually or single-threaded
#if defined(__EMSCRIPTEN__)
    bgfx::renderFrame();
#endif

    if (!bgfx::init(init)) {
        ENGINE_WARN("Primary bgfx backend failed; attempting Count (auto-detect) fallback");
        init.type = bgfx::RendererType::Count;
        if (!bgfx::init(init)) {
            ENGINE_ERROR("Renderer::Init: bgfx::init failed");
            return false;
        }
    }

    ENGINE_INFO("bgfx initialized with backend: {}", BackendName());

    m_litProgram = ShaderManager::LoadProgram("vs_lit", "fs_lit");
    if (!bgfx::isValid(m_litProgram)) {
        ENGINE_ERROR("Renderer::Init: failed to load lit shader program");
        bgfx::shutdown();
        return false;
    }
    m_shadowProgram = ShaderManager::LoadProgram("vs_shadow", "fs_shadow");
    m_skyProgram = ShaderManager::LoadProgram("vs_sky", "fs_sky");
    m_bloomProgram = ShaderManager::LoadProgram("vs_post", "fs_bloom");
    m_compositeProgram = ShaderManager::LoadProgram("vs_post", "fs_composite");
    m_postLayout.begin()
        .add(bgfx::Attrib::Position, 2, bgfx::AttribType::Float)
        .add(bgfx::Attrib::TexCoord0, 2, bgfx::AttribType::Float)
        .end();

    // 1x1 white fallback texture for untextured / ORM channels
    const uint32_t whitePixel = 0xFFFFFFFFu;
    m_whiteTexture = bgfx::createTexture2D(
        1, 1, false, 1, bgfx::TextureFormat::RGBA8, 0,
        bgfx::copy(&whitePixel, sizeof(whitePixel)));

    // 1x1 flat tangent-space normal fallback (128, 128, 255, 255 in RGBA byte order = 0xFFFF8080)
    const uint32_t flatNormalPixel = 0xFFFF8080u;
    m_flatNormalTexture = bgfx::createTexture2D(
        1, 1, false, 1, bgfx::TextureFormat::RGBA8, 0,
        bgfx::copy(&flatNormalPixel, sizeof(flatNormalPixel)));
    m_detailTexture = CreateDetailTexture();
    m_loadedEnvPath = "textures/env/courtyard_1k.hdr";
    m_envTexture = CreateEnvironmentTexture(m_loadedEnvPath);

    u_texColor = bgfx::createUniform("s_texColor", bgfx::UniformType::Sampler);
    u_texNormal = bgfx::createUniform("s_texNormal", bgfx::UniformType::Sampler);
    u_texOrm = bgfx::createUniform("s_texOrm", bgfx::UniformType::Sampler);
    u_texEmissive = bgfx::createUniform("s_texEmissive", bgfx::UniformType::Sampler);
    u_texDetail = bgfx::createUniform("s_texDetail", bgfx::UniformType::Sampler);
    u_envMap = bgfx::createUniform("s_envMap", bgfx::UniformType::Sampler);
    u_envParams = bgfx::createUniform("u_envParams", bgfx::UniformType::Vec4);
    u_emissiveParams = bgfx::createUniform("u_emissiveParams", bgfx::UniformType::Vec4);
    u_alphaParams = bgfx::createUniform("u_alphaParams", bgfx::UniformType::Vec4);
    u_texBloom = bgfx::createUniform("s_texBloom", bgfx::UniformType::Sampler);
    u_sceneDepth = bgfx::createUniform("s_sceneDepth", bgfx::UniformType::Sampler);
    u_ssaoParams = bgfx::createUniform("u_ssaoParams", bgfx::UniformType::Vec4);
    u_shadowMap = bgfx::createUniform("s_shadowMap", bgfx::UniformType::Sampler);
    u_lightMtx = bgfx::createUniform("u_lightMtx", bgfx::UniformType::Mat4);
    u_lightMtxFar = bgfx::createUniform("u_lightMtxFar", bgfx::UniformType::Mat4);
    u_cascadeParams = bgfx::createUniform("u_cascadeParams", bgfx::UniformType::Vec4);
    u_lightDir = bgfx::createUniform("u_lightDir", bgfx::UniformType::Vec4);
    u_lightColor = bgfx::createUniform("u_lightColor", bgfx::UniformType::Vec4);
    u_ambientColor = bgfx::createUniform("u_ambientColor", bgfx::UniformType::Vec4);
    u_cameraPos = bgfx::createUniform("u_cameraPos", bgfx::UniformType::Vec4);
    u_baseColorFactor = bgfx::createUniform("u_baseColorFactor", bgfx::UniformType::Vec4);
    u_materialParams = bgfx::createUniform("u_materialParams", bgfx::UniformType::Vec4);
    u_fogColor = bgfx::createUniform("u_fogColor", bgfx::UniformType::Vec4);
    u_postParams = bgfx::createUniform("u_postParams", bgfx::UniformType::Vec4);
    u_postTexel = bgfx::createUniform("u_postTexel", bgfx::UniformType::Vec4);
    u_postEffects = bgfx::createUniform("u_postEffects", bgfx::UniformType::Vec4);
    u_shadowParams = bgfx::createUniform("u_shadowParams", bgfx::UniformType::Vec4);
    u_flashlightPos = bgfx::createUniform("u_flashlightPos", bgfx::UniformType::Vec4);
    u_flashlightDir = bgfx::createUniform("u_flashlightDir", bgfx::UniformType::Vec4);
    u_dynLightPos = bgfx::createUniform("u_dynLightPos", bgfx::UniformType::Vec4, kMaxDynamicLights);
    u_dynLightColor = bgfx::createUniform("u_dynLightColor", bgfx::UniformType::Vec4, kMaxDynamicLights);
    u_skyZenith = bgfx::createUniform("u_skyZenith", bgfx::UniformType::Vec4);
    u_skyHorizon = bgfx::createUniform("u_skyHorizon", bgfx::UniformType::Vec4);

    if (!m_imgui.Init(window, 255)) {
        ENGINE_WARN("Renderer::Init: ImGuiOverlay failed to initialize; continuing without overlay");
    }

    auto createPreviewFb = [](uint16_t w, uint16_t h) {
        const bgfx::TextureHandle tex[2] = {
            bgfx::createTexture2D(
                w, h, false, 1, bgfx::TextureFormat::RGBA8,
                BGFX_TEXTURE_RT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP),
            bgfx::createTexture2D(
                w, h, false, 1, bgfx::TextureFormat::D24S8,
                BGFX_TEXTURE_RT | BGFX_TEXTURE_RT_WRITE_ONLY),
        };
        return bgfx::createFrameBuffer(2, tex, true);
    };
    m_previewFb = createPreviewFb(1280, 720);
    m_mapPreviewFb = createPreviewFb(1024, 640);

    CreateSkyDomeMesh();
    EnsureShadowResources();
    EnsurePostResources();

    m_initialized = true;
    return true;
}

void Renderer::DestroyPostResources() {
    auto destroyFb = [](bgfx::FrameBufferHandle& fb) {
        if (bgfx::isValid(fb)) {
            bgfx::destroy(fb);
            fb = BGFX_INVALID_HANDLE;
        }
    };
    destroyFb(m_sceneHdrFb);
    destroyFb(m_bloomFb0);
    destroyFb(m_bloomFb1);
    m_sceneWidth = 0;
    m_sceneHeight = 0;
    m_sceneMsaaSamples = 0;
    m_bloomWidth = 0;
    m_bloomHeight = 0;
}

void Renderer::EnsurePostResources() {
    if (!bgfx::isValid(m_compositeProgram)) {
        DestroyPostResources();
        return;
    }
    const float scale = std::clamp(m_quality.renderScale, 0.50f, 1.50f);
    const uint32_t targetW = std::clamp(static_cast<uint32_t>(std::lround(static_cast<float>(m_width) * scale)), 320u, 4096u);
    const uint32_t targetH = std::clamp(static_cast<uint32_t>(std::lround(static_cast<float>(m_height) * scale)), 200u, 4096u);
    const uint32_t bloomW = std::max(160u, targetW / 4u);
    const uint32_t bloomH = std::max(90u, targetH / 4u);
    if (bgfx::isValid(m_sceneHdrFb) && m_sceneWidth == targetW && m_sceneHeight == targetH &&
        m_sceneMsaaSamples == m_quality.msaaSamples) {
        return;
    }

    DestroyPostResources();

    const bgfx::TextureFormat::Enum hdrFmt =
        bgfx::isTextureValid(0, false, 1, bgfx::TextureFormat::RGBA16F, BGFX_TEXTURE_RT)
        ? bgfx::TextureFormat::RGBA16F
        : bgfx::TextureFormat::RGBA8;

    // Depth stays sampleable for the composite-pass SSAO (no MSAA RT here;
    // FXAA/CAS in the composite pass handles geometric aliasing).
    const uint64_t sceneColorFlags = BGFX_TEXTURE_RT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;
    const uint64_t sceneDepthFlags = BGFX_TEXTURE_RT;
    const uint32_t requestedMsaa = m_quality.msaaSamples;

    const bgfx::TextureHandle sceneTex[2] = {
        bgfx::createTexture2D(
            static_cast<uint16_t>(targetW), static_cast<uint16_t>(targetH), false, 1, hdrFmt,
            sceneColorFlags),
        bgfx::createTexture2D(
            static_cast<uint16_t>(targetW), static_cast<uint16_t>(targetH), false, 1, bgfx::TextureFormat::D24S8,
            sceneDepthFlags),
    };
    m_sceneHdrFb = bgfx::createFrameBuffer(2, sceneTex, true);

    auto createColorFb = [&](uint32_t w, uint32_t h) {
        return bgfx::createFrameBuffer(
            static_cast<uint16_t>(w), static_cast<uint16_t>(h), hdrFmt,
            BGFX_TEXTURE_RT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
    };
    m_bloomFb0 = createColorFb(bloomW, bloomH);
    m_bloomFb1 = createColorFb(bloomW, bloomH);

    if (bgfx::isValid(m_sceneHdrFb)) {
        m_sceneWidth = targetW;
        m_sceneHeight = targetH;
        m_sceneMsaaSamples = requestedMsaa;
        m_bloomWidth = bloomW;
        m_bloomHeight = bloomH;
    } else {
        DestroyPostResources();
    }
}

bgfx::TextureHandle Renderer::CreateTextureRGBA8(uint32_t width, uint32_t height, const void* rgba8Data) const {
    if (!m_initialized || width == 0 || height == 0 || !rgba8Data) {
        return BGFX_INVALID_HANDLE;
    }
    const bgfx::Memory* mem = bgfx::copy(rgba8Data, width * height * 4u);
    return bgfx::createTexture2D(
        static_cast<uint16_t>(width), static_cast<uint16_t>(height),
        false, 1, bgfx::TextureFormat::RGBA8,
        BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP, mem);
}

void Renderer::DestroyTexture(bgfx::TextureHandle& handle) const {
    if (bgfx::isValid(handle)) {
        bgfx::destroy(handle);
        handle = BGFX_INVALID_HANDLE;
    }
}

void Renderer::EnsureShadowResources() {
    if (!m_quality.shadowsEnabled) {
        if (bgfx::isValid(m_shadowFb)) {
            bgfx::destroy(m_shadowFb);
            m_shadowFb = BGFX_INVALID_HANDLE;
            m_shadowMapSize = 0;
        }
        return;
    }
    const uint32_t targetSize = std::clamp(m_quality.shadowResolution, 512u, 4096u);
    if (bgfx::isValid(m_shadowFb) && m_shadowMapSize == targetSize) {
        return;
    }
    if (bgfx::isValid(m_shadowFb)) {
        bgfx::destroy(m_shadowFb);
        m_shadowFb = BGFX_INVALID_HANDLE;
    }
    const bgfx::TextureFormat::Enum depthColorFmt =
        bgfx::isTextureValid(0, false, 1, bgfx::TextureFormat::R32F, BGFX_TEXTURE_RT)
        ? bgfx::TextureFormat::R32F
        : bgfx::TextureFormat::R16F;
    const bgfx::TextureHandle shadowTex[2] = {
        bgfx::createTexture2D(
            static_cast<uint16_t>(targetSize), static_cast<uint16_t>(targetSize), false, 1, depthColorFmt,
            BGFX_TEXTURE_RT | BGFX_SAMPLER_MIN_POINT | BGFX_SAMPLER_MAG_POINT |
            BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP),
        bgfx::createTexture2D(
            static_cast<uint16_t>(targetSize), static_cast<uint16_t>(targetSize), false, 1, bgfx::TextureFormat::D24S8,
            BGFX_TEXTURE_RT | BGFX_TEXTURE_RT_WRITE_ONLY),
    };
    m_shadowFb = bgfx::createFrameBuffer(2, shadowTex, true);
    m_shadowMapSize = bgfx::isValid(m_shadowFb) ? targetSize : 0u;
}

void Renderer::CreateSkyDomeMesh() {
    constexpr uint32_t kStacks = 14;
    constexpr uint32_t kSlices = 24;
    constexpr float kPi = 3.14159265f;
    std::vector<engine::assets::VertexPNUV> verts;
    std::vector<uint32_t> indices;
    verts.reserve((kStacks + 1) * (kSlices + 1));

    for (uint32_t i = 0; i <= kStacks; ++i) {
        const float v = static_cast<float>(i) / static_cast<float>(kStacks);
        const float phi = v * kPi;
        for (uint32_t j = 0; j <= kSlices; ++j) {
            const float u = static_cast<float>(j) / static_cast<float>(kSlices);
            const float theta = u * 2.0f * kPi;
            const glm::vec3 p(
                std::sin(phi) * std::cos(theta),
                std::cos(phi),
                std::sin(phi) * std::sin(theta));
            verts.push_back({p, -p, glm::vec2(u, v)});
        }
    }
    for (uint32_t i = 0; i < kStacks; ++i) {
        for (uint32_t j = 0; j < kSlices; ++j) {
            const uint32_t a = i * (kSlices + 1) + j;
            const uint32_t b = a + (kSlices + 1);
            indices.push_back(a);
            indices.push_back(b);
            indices.push_back(a + 1);
            indices.push_back(a + 1);
            indices.push_back(b);
            indices.push_back(b + 1);
        }
    }

    m_skyVbh = bgfx::createVertexBuffer(
        bgfx::copy(verts.data(), static_cast<uint32_t>(verts.size() * sizeof(engine::assets::VertexPNUV))),
        GpuModel::GetVertexLayout());
    m_skyIbh = bgfx::createIndexBuffer(
        bgfx::copy(indices.data(), static_cast<uint32_t>(indices.size() * sizeof(uint32_t))),
        BGFX_BUFFER_INDEX32);
}

void Renderer::Shutdown() {
    if (!m_initialized) {
        return;
    }

    if (bgfx::isValid(m_skyVbh)) {
        bgfx::destroy(m_skyVbh);
        m_skyVbh = BGFX_INVALID_HANDLE;
    }
    if (bgfx::isValid(m_skyIbh)) {
        bgfx::destroy(m_skyIbh);
        m_skyIbh = BGFX_INVALID_HANDLE;
    }
    if (bgfx::isValid(m_shadowFb)) {
        bgfx::destroy(m_shadowFb);
        m_shadowFb = BGFX_INVALID_HANDLE;
    }
    if (bgfx::isValid(m_previewFb)) {
        bgfx::destroy(m_previewFb);
        m_previewFb = BGFX_INVALID_HANDLE;
    }
    if (bgfx::isValid(m_mapPreviewFb)) {
        bgfx::destroy(m_mapPreviewFb);
        m_mapPreviewFb = BGFX_INVALID_HANDLE;
    }
    m_imgui.Shutdown();

    auto destroyUniform = [](bgfx::UniformHandle& h) {
        if (bgfx::isValid(h)) {
            bgfx::destroy(h);
            h = BGFX_INVALID_HANDLE;
        }
    };
    destroyUniform(u_texColor);
    destroyUniform(u_texNormal);
    destroyUniform(u_texOrm);
    destroyUniform(u_texEmissive);
    destroyUniform(u_texDetail);
    destroyUniform(u_envMap);
    destroyUniform(u_envParams);
    destroyUniform(u_emissiveParams);
    destroyUniform(u_alphaParams);
    destroyUniform(u_texBloom);
    destroyUniform(u_sceneDepth);
    destroyUniform(u_ssaoParams);
    destroyUniform(u_shadowMap);
    destroyUniform(u_lightMtx);
    destroyUniform(u_lightMtxFar);
    destroyUniform(u_cascadeParams);
    destroyUniform(u_lightDir);
    destroyUniform(u_lightColor);
    destroyUniform(u_ambientColor);
    destroyUniform(u_cameraPos);
    destroyUniform(u_baseColorFactor);
    destroyUniform(u_materialParams);
    destroyUniform(u_fogColor);
    destroyUniform(u_postParams);
    destroyUniform(u_postTexel);
    destroyUniform(u_postEffects);
    destroyUniform(u_shadowParams);
    destroyUniform(u_flashlightPos);
    destroyUniform(u_flashlightDir);
    destroyUniform(u_dynLightPos);
    destroyUniform(u_dynLightColor);
    destroyUniform(u_skyZenith);
    destroyUniform(u_skyHorizon);
    DestroyPostResources();

    if (bgfx::isValid(m_whiteTexture)) {
        bgfx::destroy(m_whiteTexture);
        m_whiteTexture = BGFX_INVALID_HANDLE;
    }
    if (bgfx::isValid(m_flatNormalTexture)) {
        bgfx::destroy(m_flatNormalTexture);
        m_flatNormalTexture = BGFX_INVALID_HANDLE;
    }
    if (bgfx::isValid(m_detailTexture)) {
        bgfx::destroy(m_detailTexture);
        m_detailTexture = BGFX_INVALID_HANDLE;
    }
    for (auto& [key, h] : m_cachedTextures) {
        if (bgfx::isValid(h)) {
            bgfx::destroy(h);
        }
    }
    m_cachedTextures.clear();
    m_camoOverrideTexture = BGFX_INVALID_HANDLE;
    m_camoPatternScale = 0.0f;
    if (bgfx::isValid(m_envTexture)) {
        bgfx::destroy(m_envTexture);
        m_envTexture = BGFX_INVALID_HANDLE;
    }
    m_loadedEnvPath.clear();
    if (bgfx::isValid(m_shadowProgram)) {
        bgfx::destroy(m_shadowProgram);
        m_shadowProgram = BGFX_INVALID_HANDLE;
    }
    if (bgfx::isValid(m_skyProgram)) {
        bgfx::destroy(m_skyProgram);
        m_skyProgram = BGFX_INVALID_HANDLE;
    }
    if (bgfx::isValid(m_bloomProgram)) {
        bgfx::destroy(m_bloomProgram);
        m_bloomProgram = BGFX_INVALID_HANDLE;
    }
    if (bgfx::isValid(m_compositeProgram)) {
        bgfx::destroy(m_compositeProgram);
        m_compositeProgram = BGFX_INVALID_HANDLE;
    }
    if (bgfx::isValid(m_litProgram)) {
        bgfx::destroy(m_litProgram);
        m_litProgram = BGFX_INVALID_HANDLE;
    }

    bgfx::shutdown();
    m_callback.reset();
    m_initialized = false;
}

bgfx::TextureHandle Renderer::LoadUiTexture(const std::string& vfsPath) const {
    return LoadCachedTexture(vfsPath, false);
}

bgfx::TextureHandle Renderer::LoadCachedTexture(const std::string& vfsPath, bool repeatUv) const {
    if (vfsPath.empty()) {
        return BGFX_INVALID_HANDLE;
    }
    const std::string key = std::string(repeatUv ? "R|" : "U|") + vfsPath;
    if (const auto it = m_cachedTextures.find(key); it != m_cachedTextures.end() && bgfx::isValid(it->second)) {
        return it->second;
    }
    engine::assets::DecodedImage img;
    if (!engine::assets::LoadImageFromVfs(vfsPath, img) || img.width == 0 || img.height == 0) {
        ENGINE_WARN("LoadCachedTexture: failed '{}'", vfsPath);
        return BGFX_INVALID_HANDLE;
    }
    const uint64_t flags = repeatUv
        ? BGFX_SAMPLER_NONE
        : (BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
    bgfx::TextureHandle loaded = bgfx::createTexture2D(
        static_cast<uint16_t>(img.width), static_cast<uint16_t>(img.height), false, 1,
        bgfx::TextureFormat::RGBA8, flags,
        bgfx::copy(img.rgba8.data(), static_cast<uint32_t>(img.rgba8.size())));
    if (bgfx::isValid(loaded)) {
        m_cachedTextures[key] = loaded;
        ENGINE_INFO("LoadCachedTexture: '{}' {}x{} (repeat={})", vfsPath, img.width, img.height, repeatUv);
    }
    return loaded;
}

void Renderer::SetWeaponCamoTexture(const std::string& vfsPath, float patternScale) {
    if (vfsPath.empty() || patternScale <= 0.0f) {
        m_camoOverrideTexture = BGFX_INVALID_HANDLE;
        m_camoPatternScale = 0.0f;
        return;
    }
    const bgfx::TextureHandle tex = LoadCachedTexture(vfsPath, true);
    if (bgfx::isValid(tex)) {
        m_camoOverrideTexture = tex;
        m_camoPatternScale = patternScale;
    } else {
        m_camoOverrideTexture = BGFX_INVALID_HANDLE;
        m_camoPatternScale = 0.0f;
    }
}

void Renderer::OnResize(uint32_t width, uint32_t height) {
    if (!m_initialized) {
        return;
    }
    m_width = std::max(1u, width);
    m_height = std::max(1u, height);
    uint32_t flags = m_vsync ? BGFX_RESET_VSYNC : BGFX_RESET_NONE;
    if (m_quality.msaaSamples >= 8) flags |= BGFX_RESET_MSAA_X8;
    else if (m_quality.msaaSamples >= 4) flags |= BGFX_RESET_MSAA_X4;
    else if (m_quality.msaaSamples >= 2) flags |= BGFX_RESET_MSAA_X2;
    bgfx::reset(m_width, m_height, flags);
    EnsurePostResources();
}

void Renderer::ApplyQualitySettings(const GraphicsQualitySettings& quality) {
    const bool msaaChanged = (m_quality.msaaSamples != quality.msaaSamples);
    m_quality = quality;
    if (m_initialized) {
        EnsureShadowResources();
        if (msaaChanged) {
            OnResize(m_width, m_height);
        } else {
            EnsurePostResources();
        }
    }
}

void Renderer::SetVsync(bool enabled) {
    if (m_vsync == enabled) {
        return;
    }
    m_vsync = enabled;
    if (m_initialized) {
        OnResize(m_width, m_height);
    }
}

void Renderer::SetEnvironmentTexture(const std::string& vfsPath) {
    if (!m_initialized) return;
    const std::string target = vfsPath.empty() ? std::string("textures/env/courtyard_1k.hdr") : vfsPath;
    if (target == m_loadedEnvPath && bgfx::isValid(m_envTexture)) return;
    bgfx::TextureHandle nextTex = CreateEnvironmentTexture(target);
    if (!bgfx::isValid(nextTex)) return;
    if (bgfx::isValid(m_envTexture)) {
        bgfx::destroy(m_envTexture);
    }
    m_envTexture = nextTex;
    m_loadedEnvPath = target;
}

const char* Renderer::BackendName() const {
    return bgfx::getRendererName(bgfx::getRendererType());
}

} // namespace engine::renderer
