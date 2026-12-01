#include "engine/renderer/ImGuiOverlay.hpp"
#include "engine/renderer/ShaderManager.hpp"
#include "engine/core/Log.hpp"
#include "engine/core/Vfs.hpp"

#include <imgui.h>
#include <imgui_impl_sdl3.h>
#include <SDL3/SDL_touch.h>
#include <algorithm>
#include <cfloat>
#include <cstring>
#include <filesystem>
#include <vector>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

namespace engine::renderer {

bool ImGuiOverlay::Init(SDL_Window* window, bgfx::ViewId viewId) {
    if (m_initialized) {
        return true;
    }

    m_viewId = viewId;
    m_window = window;
    m_uiFingerActive = false;

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableGamepad;
    io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;

    // Dear ImGui 1.92 dynamically rasterizes each requested font size at the
    // physical framebuffer pixel density via ImTextureData updates, avoiding
    // legacy fractional downscale blur.
    io.Fonts->TexDesiredFormat = ImTextureFormat_RGBA32;
    auto addMemoryFont = [&](const std::vector<uint8_t>& bytes, float sizePx, const ImFontConfig& cfg) {
        void* buf = IM_ALLOC(bytes.size());
        std::memcpy(buf, bytes.data(), bytes.size());
        io.Fonts->AddFontFromMemoryTTF(buf, static_cast<int>(bytes.size()), sizePx, &cfg);
    };
    std::vector<uint8_t> medBytes;
    const char* uiFontPath = "C:/Windows/Fonts/segoeui.ttf";
    const char* boldFontPath = "C:/Windows/Fonts/segoeuib.ttf";
    const char* semiBoldPath = "C:/Windows/Fonts/seguisb.ttf";
    std::error_code ec;
    if (engine::core::Vfs::ReadBinary("fonts/Rajdhani-Medium.ttf", medBytes) && !medBytes.empty()) {
        ImFontConfig cfg;
        cfg.OversampleH = 2;
        cfg.OversampleV = 1;
        addMemoryFont(medBytes, 20.0f, cfg);

        std::vector<uint8_t> boldBytes;
        const bool hasBold = engine::core::Vfs::ReadBinary("fonts/Rajdhani-Bold.ttf", boldBytes) && !boldBytes.empty();
        addMemoryFont(hasBold ? boldBytes : medBytes, 34.0f, cfg);

        std::vector<uint8_t> semiBytes;
        const bool hasSemi = engine::core::Vfs::ReadBinary("fonts/Rajdhani-SemiBold.ttf", semiBytes) && !semiBytes.empty();
        addMemoryFont(hasSemi ? semiBytes : (hasBold ? boldBytes : medBytes), 23.0f, cfg);
    } else if (std::filesystem::exists(uiFontPath, ec)) {
        ImFontConfig cfg;
        cfg.OversampleH = 2;
        cfg.OversampleV = 1;
        io.Fonts->AddFontFromFileTTF(uiFontPath, 19.0f, &cfg);
        const char* heroFont = std::filesystem::exists(boldFontPath, ec) ? boldFontPath : uiFontPath;
        io.Fonts->AddFontFromFileTTF(heroFont, 32.0f, &cfg);
        const char* subFont = std::filesystem::exists(semiBoldPath, ec) ? semiBoldPath : heroFont;
        io.Fonts->AddFontFromFileTTF(subFont, 22.0f, &cfg);
    } else {
        ImFontConfig cfg;
        cfg.SizePixels = 16.0f;
        io.Fonts->AddFontDefaultVector(&cfg);
    }
    io.FontGlobalScale = 1.0f;

    ImGui::StyleColorsDark();
    ImGuiStyle& style = ImGui::GetStyle();
    style.WindowRounding = 0.0f;
    style.ChildRounding = 0.0f;
    style.FrameRounding = 2.0f;
    style.PopupRounding = 0.0f;
    style.ScrollbarRounding = 0.0f;
    style.GrabRounding = 0.0f;
    style.TabRounding = 0.0f;
    style.WindowBorderSize = 1.0f;
    style.ChildBorderSize = 1.0f;
    style.FrameBorderSize = 0.0f;
    style.WindowPadding = ImVec2(20.0f, 18.0f);
    style.FramePadding = ImVec2(12.0f, 7.0f);
    style.ItemSpacing = ImVec2(10.0f, 9.0f);

    ImVec4* c = style.Colors;
    c[ImGuiCol_Text]                 = ImVec4(1.00f, 1.00f, 1.00f, 1.00f);
    c[ImGuiCol_TextDisabled]         = ImVec4(0.72f, 0.75f, 0.80f, 1.00f);
    c[ImGuiCol_WindowBg]             = ImVec4(0.047f, 0.051f, 0.063f, 0.94f);
    c[ImGuiCol_ChildBg]              = ImVec4(0.068f, 0.074f, 0.090f, 0.92f);
    c[ImGuiCol_PopupBg]              = ImVec4(0.055f, 0.060f, 0.075f, 0.98f);
    c[ImGuiCol_Border]               = ImVec4(1.00f, 1.00f, 1.00f, 0.11f);
    c[ImGuiCol_FrameBg]              = ImVec4(0.105f, 0.112f, 0.138f, 1.00f);
    c[ImGuiCol_FrameBgHovered]       = ImVec4(0.165f, 0.178f, 0.215f, 1.00f);
    c[ImGuiCol_FrameBgActive]        = ImVec4(0.980f, 0.275f, 0.333f, 0.36f);
    c[ImGuiCol_TitleBg]              = ImVec4(0.040f, 0.044f, 0.055f, 1.00f);
    c[ImGuiCol_TitleBgActive]        = ImVec4(0.058f, 0.063f, 0.078f, 1.00f);
    c[ImGuiCol_Button]               = ImVec4(0.125f, 0.135f, 0.165f, 1.00f);
    c[ImGuiCol_ButtonHovered]        = ImVec4(0.960f, 0.275f, 0.333f, 0.92f);
    c[ImGuiCol_ButtonActive]         = ImVec4(0.840f, 0.180f, 0.240f, 1.00f);
    c[ImGuiCol_Header]               = ImVec4(0.960f, 0.275f, 0.333f, 0.28f);
    c[ImGuiCol_HeaderHovered]        = ImVec4(0.960f, 0.275f, 0.333f, 0.55f);
    c[ImGuiCol_HeaderActive]         = ImVec4(0.960f, 0.275f, 0.333f, 0.85f);
    c[ImGuiCol_SliderGrab]           = ImVec4(0.960f, 0.275f, 0.333f, 1.00f);
    c[ImGuiCol_SliderGrabActive]     = ImVec4(1.000f, 0.440f, 0.490f, 1.00f);
    c[ImGuiCol_CheckMark]            = ImVec4(0.235f, 0.900f, 0.710f, 1.00f);
    c[ImGuiCol_PlotHistogram]        = ImVec4(0.960f, 0.275f, 0.333f, 1.00f);
    c[ImGuiCol_Separator]            = ImVec4(1.000f, 1.000f, 1.000f, 0.10f);

    if (!ImGui_ImplSDL3_InitForOther(window)) {
        ENGINE_ERROR("ImGuiOverlay: ImGui_ImplSDL3_InitForOther failed");
        ImGui::DestroyContext();
        return false;
    }

    m_layout.begin()
        .add(bgfx::Attrib::Position, 2, bgfx::AttribType::Float)
        .add(bgfx::Attrib::TexCoord0, 2, bgfx::AttribType::Float)
        .add(bgfx::Attrib::Color0, 4, bgfx::AttribType::Uint8, true)
        .end();

    m_program = ShaderManager::LoadProgram("vs_imgui", "fs_imgui");
    if (!bgfx::isValid(m_program)) {
        ENGINE_ERROR("ImGuiOverlay: failed to load imgui shaders");
        ImGui_ImplSDL3_Shutdown();
        ImGui::DestroyContext();
        return false;
    }

    m_texUniform = bgfx::createUniform("s_tex", bgfx::UniformType::Sampler);
    // Textures are lazily created and incrementally updated on demand in
    // EndFrameAndRender() via ImDrawData::Textures (ImGuiBackendFlags_RendererHasTextures).
    m_initialized = true;
    return true;
}

void ImGuiOverlay::Shutdown() {
    if (!m_initialized) {
        return;
    }
    for (bgfx::TextureHandle tex : m_managedTextures) {
        if (bgfx::isValid(tex)) {
            bgfx::destroy(tex);
        }
    }
    m_managedTextures.clear();
    if (bgfx::isValid(m_fontTexture)) {
        m_fontTexture = BGFX_INVALID_HANDLE;
    }
    if (bgfx::isValid(m_texUniform)) {
        bgfx::destroy(m_texUniform);
        m_texUniform = BGFX_INVALID_HANDLE;
    }
    if (bgfx::isValid(m_program)) {
        bgfx::destroy(m_program);
        m_program = BGFX_INVALID_HANDLE;
    }
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext();
    m_window = nullptr;
    m_uiFingerActive = false;
    m_initialized = false;
}

void ImGuiOverlay::ResetPointerState() {
    if (!m_initialized) {
        return;
    }
    m_uiFingerActive = false;
    ImGuiIO& io = ImGui::GetIO();
    io.AddMouseButtonEvent(0, false);
    io.AddMousePosEvent(-FLT_MAX, -FLT_MAX);
}

bool ImGuiOverlay::ProcessEvent(const SDL_Event& event, bool forwardTouchToUi) {
    if (!m_initialized) {
        return false;
    }
    // Filter SDL synthetic touch->mouse duplicates; forward genuine touch fingers directly to ImGuiIO.
    if ((event.type == SDL_EVENT_MOUSE_MOTION && event.motion.which == SDL_TOUCH_MOUSEID) ||
        ((event.type == SDL_EVENT_MOUSE_BUTTON_DOWN || event.type == SDL_EVENT_MOUSE_BUTTON_UP) &&
         event.button.which == SDL_TOUCH_MOUSEID) ||
        (event.type == SDL_EVENT_MOUSE_WHEEL && event.wheel.which == SDL_TOUCH_MOUSEID)) {
        return false;
    }

    if (event.type == SDL_EVENT_FINGER_DOWN ||
        event.type == SDL_EVENT_FINGER_MOTION ||
        event.type == SDL_EVENT_FINGER_UP ||
        event.type == SDL_EVENT_FINGER_CANCELED) {
        if (!forwardTouchToUi) {
            return false;
        }
        ImGuiIO& io = ImGui::GetIO();
        float dispW = io.DisplaySize.x;
        float dispH = io.DisplaySize.y;
        if ((dispW <= 0.0f || dispH <= 0.0f) && m_window) {
            int w = 0, h = 0;
            SDL_GetWindowSize(m_window, &w, &h);
            dispW = static_cast<float>(std::max(1, w));
            dispH = static_cast<float>(std::max(1, h));
        }
        const float px = std::clamp(event.tfinger.x, 0.0f, 1.0f) * dispW;
        const float py = std::clamp(event.tfinger.y, 0.0f, 1.0f) * dispH;

        if (event.type == SDL_EVENT_FINGER_DOWN && !m_uiFingerActive) {
            m_uiFingerActive = true;
            m_uiFingerId = event.tfinger.fingerID;
            m_lastUiTouchX = px;
            m_lastUiTouchY = py;
            io.AddMouseSourceEvent(ImGuiMouseSource_TouchScreen);
            io.AddMousePosEvent(px, py);
            io.AddMouseButtonEvent(0, true);
            return true;
        }
        if (event.type == SDL_EVENT_FINGER_MOTION && m_uiFingerActive && event.tfinger.fingerID == m_uiFingerId) {
            const float dx = px - m_lastUiTouchX;
            const float dy = py - m_lastUiTouchY;
            if (dx * dx + dy * dy > 6.25f) {
                m_lastUiTouchX = px;
                m_lastUiTouchY = py;
                io.AddMouseSourceEvent(ImGuiMouseSource_TouchScreen);
                io.AddMousePosEvent(px, py);
            }
            return true;
        }
        if ((event.type == SDL_EVENT_FINGER_UP || event.type == SDL_EVENT_FINGER_CANCELED) &&
            m_uiFingerActive && event.tfinger.fingerID == m_uiFingerId) {
            io.AddMouseSourceEvent(ImGuiMouseSource_TouchScreen);
            const float dx = px - m_lastUiTouchX;
            const float dy = py - m_lastUiTouchY;
            if (dx * dx + dy * dy > 36.0f) {
                io.AddMousePosEvent(px, py);
            }
            io.AddMouseButtonEvent(0, false);
            m_uiFingerActive = false;
            return true;
        }
        return false;
    }

    return ImGui_ImplSDL3_ProcessEvent(&event);
}

void ImGuiOverlay::BeginFrame(uint32_t width, uint32_t height, float displayScale) {
    if (!m_initialized) {
        return;
    }
    ImGui_ImplSDL3_NewFrame();
    ImGuiIO& io = ImGui::GetIO();
    if (io.DisplaySize.x <= 0.0f || io.DisplaySize.y <= 0.0f) {
        io.DisplaySize = ImVec2(static_cast<float>(width), static_cast<float>(height));
        io.DisplayFramebufferScale = ImVec2(displayScale, displayScale);
    }
    io.FontGlobalScale = 1.0f;

    float winDispScale = displayScale;
    if (m_window) {
        const float s = SDL_GetWindowDisplayScale(m_window);
        if (s > 0.5f) {
            winDispScale = s;
        }
    }

    ImGuiStyle& st = ImGui::GetStyle();
    const bool rawPixelMobile = (io.DisplayFramebufferScale.x <= 1.05f && winDispScale > 1.35f);
    const bool compactLogical = (io.DisplaySize.y < 540.0f || io.DisplaySize.x < 920.0f);

    if (rawPixelMobile) {
        // Android raw pixel surface (e.g. 2340x1080 @ 440 dpi): scale UI proportionally for thumb readability.
        const float uiBoost = std::clamp(winDispScale * 0.64f, 1.15f, 1.85f);
        st.FontScaleMain = uiBoost;
        st.WindowPadding = ImVec2(14.0f * uiBoost, 12.0f * uiBoost);
        st.FramePadding = ImVec2(10.0f * uiBoost, 7.0f * uiBoost);
        st.ItemSpacing = ImVec2(8.0f * uiBoost, 7.0f * uiBoost);
        st.ScrollbarSize = 20.0f * uiBoost;
    } else if (compactLogical) {
        const float fit = std::min(io.DisplaySize.x / 720.0f, io.DisplaySize.y / 500.0f);
        st.FontScaleMain = std::clamp(fit, 0.80f, 0.96f);
        st.WindowPadding = ImVec2(12.0f, 10.0f);
        st.FramePadding = ImVec2(9.0f, 6.0f);
        st.ItemSpacing = ImVec2(7.0f, 6.0f);
        st.ScrollbarSize = 18.0f;
    } else {
        st.FontScaleMain = std::clamp(io.DisplaySize.y / 860.0f, 1.0f, 1.60f);
        st.WindowPadding = ImVec2(20.0f, 18.0f);
        st.FramePadding = ImVec2(12.0f, 7.0f);
        st.ItemSpacing = ImVec2(10.0f, 9.0f);
        st.ScrollbarSize = 14.0f;
    }
    ImGui::NewFrame();
}

void ImGuiOverlay::EndFrameAndRender() {
    if (!m_initialized) {
        return;
    }
    ImGui::Render();
    ImDrawData* drawData = ImGui::GetDrawData();
    if (!drawData || drawData->CmdListsCount == 0) {
        return;
    }

    if (drawData->Textures) {
        auto copyRectRgba = [](ImTextureData* tex, uint16_t rx, uint16_t ry, uint16_t rw, uint16_t rh) -> const bgfx::Memory* {
            const uint32_t dstPitch = static_cast<uint32_t>(rw) * 4u;
            const bgfx::Memory* mem = bgfx::alloc(dstPitch * static_cast<uint32_t>(rh));
            uint8_t* dst = mem->data;
            const int srcPitch = tex->GetPitch();
            for (uint16_t row = 0; row < rh; ++row) {
                const uint8_t* src = static_cast<const uint8_t*>(tex->GetPixelsAt(rx, ry + row));
                if (tex->BytesPerPixel == 4) {
                    std::memcpy(dst + row * dstPitch, src, dstPitch);
                } else {
                    uint8_t* rowDst = dst + row * dstPitch;
                    for (uint16_t col = 0; col < rw; ++col) {
                        const uint8_t a = src[col];
                        rowDst[col * 4u + 0u] = 255u;
                        rowDst[col * 4u + 1u] = 255u;
                        rowDst[col * 4u + 2u] = 255u;
                        rowDst[col * 4u + 3u] = a;
                    }
                }
                (void)srcPitch;
            }
            return mem;
        };

        for (ImTextureData* tex : *drawData->Textures) {
            if (!tex) continue;
            if (tex->Status == ImTextureStatus_WantCreate) {
                const uint16_t w = static_cast<uint16_t>(tex->Width);
                const uint16_t h = static_cast<uint16_t>(tex->Height);
                const bgfx::Memory* mem = copyRectRgba(tex, 0, 0, w, h);
                // Must pass nullptr initial mem so bgfx creates a MUTABLE texture;
                // immutable textures reject subsequent updateTexture2D calls on GLES3/WebGL2.
                bgfx::TextureHandle handle = bgfx::createTexture2D(
                    w, h, false, 1, bgfx::TextureFormat::RGBA8,
                    BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP, nullptr);
                if (bgfx::isValid(handle)) {
                    bgfx::updateTexture2D(handle, 0, 0, 0, 0, w, h, mem);
                    m_managedTextures.push_back(handle);
                    if (!bgfx::isValid(m_fontTexture)) {
                        m_fontTexture = handle;
                    }
                    tex->SetTexID(static_cast<ImTextureID>(handle.idx + 1u));
                    tex->SetStatus(ImTextureStatus_OK);
                }
            } else if (tex->Status == ImTextureStatus_WantUpdates && tex->TexID != ImTextureID_Invalid) {
                bgfx::TextureHandle handle{static_cast<uint16_t>(tex->TexID - 1u)};
                if (!tex->Updates.empty()) {
                    for (const ImTextureRect& r : tex->Updates) {
                        const bgfx::Memory* mem = copyRectRgba(tex, r.x, r.y, r.w, r.h);
                        bgfx::updateTexture2D(handle, 0, 0, r.x, r.y, r.w, r.h, mem);
                    }
                } else if (tex->UpdateRect.w > 0 && tex->UpdateRect.h > 0) {
                    const ImTextureRect& r = tex->UpdateRect;
                    const bgfx::Memory* mem = copyRectRgba(tex, r.x, r.y, r.w, r.h);
                    bgfx::updateTexture2D(handle, 0, 0, r.x, r.y, r.w, r.h, mem);
                }
                tex->SetStatus(ImTextureStatus_OK);
            } else if (tex->Status == ImTextureStatus_WantDestroy && tex->UnusedFrames > 0) {
                if (tex->TexID != ImTextureID_Invalid) {
                    bgfx::TextureHandle handle{static_cast<uint16_t>(tex->TexID - 1u)};
                    for (auto it = m_managedTextures.begin(); it != m_managedTextures.end(); ++it) {
                        if (it->idx == handle.idx) {
                            m_managedTextures.erase(it);
                            break;
                        }
                    }
                    if (m_fontTexture.idx == handle.idx) {
                        m_fontTexture = BGFX_INVALID_HANDLE;
                    }
                    if (bgfx::isValid(handle)) {
                        bgfx::destroy(handle);
                    }
                }
                tex->SetTexID(ImTextureID_Invalid);
                tex->SetStatus(ImTextureStatus_Destroyed);
            }
        }
    }

    const float fbWidth = drawData->DisplaySize.x * drawData->FramebufferScale.x;
    const float fbHeight = drawData->DisplaySize.y * drawData->FramebufferScale.y;
    if (fbWidth <= 0.0f || fbHeight <= 0.0f) {
        return;
    }

    bgfx::setViewName(m_viewId, "ImGui");
    bgfx::setViewMode(m_viewId, bgfx::ViewMode::Sequential);
    bgfx::setViewRect(
        m_viewId,
        0,
        0,
        static_cast<uint16_t>(fbWidth),
        static_cast<uint16_t>(fbHeight));

    const float L = drawData->DisplayPos.x;
    const float R = drawData->DisplayPos.x + drawData->DisplaySize.x;
    const float T = drawData->DisplayPos.y;
    const float B = drawData->DisplayPos.y + drawData->DisplaySize.y;

    const glm::mat4 ortho = bgfx::getCaps()->homogeneousDepth
        ? glm::orthoRH_NO(L, R, B, T, -1.0f, 1.0f)
        : glm::orthoRH_ZO(L, R, B, T, -1.0f, 1.0f);
    bgfx::setViewTransform(m_viewId, nullptr, glm::value_ptr(ortho));

    const ImVec2 clipOff = drawData->DisplayPos;
    const ImVec2 clipScale = drawData->FramebufferScale;

    for (int n = 0; n < drawData->CmdListsCount; ++n) {
        const ImDrawList* cmdList = drawData->CmdLists[n];
        const uint32_t numVertices = static_cast<uint32_t>(cmdList->VtxBuffer.Size);
        const uint32_t numIndices = static_cast<uint32_t>(cmdList->IdxBuffer.Size);

        if (bgfx::getAvailTransientVertexBuffer(numVertices, m_layout) < numVertices ||
            bgfx::getAvailTransientIndexBuffer(numIndices, sizeof(ImDrawIdx) == 4) < numIndices) {
            break;
        }

        bgfx::TransientVertexBuffer tvb;
        bgfx::TransientIndexBuffer tib;
        bgfx::allocTransientVertexBuffer(&tvb, numVertices, m_layout);
        bgfx::allocTransientIndexBuffer(&tib, numIndices, sizeof(ImDrawIdx) == 4);

        std::memcpy(tvb.data, cmdList->VtxBuffer.Data, numVertices * sizeof(ImDrawVert));
        std::memcpy(tib.data, cmdList->IdxBuffer.Data, numIndices * sizeof(ImDrawIdx));

        for (int cmdIdx = 0; cmdIdx < cmdList->CmdBuffer.Size; ++cmdIdx) {
            const ImDrawCmd* pcmd = &cmdList->CmdBuffer[cmdIdx];
            if (pcmd->UserCallback) {
                pcmd->UserCallback(cmdList, pcmd);
                continue;
            }
            if (pcmd->ElemCount == 0) {
                continue;
            }

            const float clipX1 = (pcmd->ClipRect.x - clipOff.x) * clipScale.x;
            const float clipY1 = (pcmd->ClipRect.y - clipOff.y) * clipScale.y;
            const float clipX2 = (pcmd->ClipRect.z - clipOff.x) * clipScale.x;
            const float clipY2 = (pcmd->ClipRect.w - clipOff.y) * clipScale.y;
            if (clipX2 <= clipX1 || clipY2 <= clipY1) {
                continue;
            }

            const uint16_t sx = static_cast<uint16_t>(std::max(0.0f, clipX1));
            const uint16_t sy = static_cast<uint16_t>(std::max(0.0f, clipY1));
            const uint16_t sw = static_cast<uint16_t>(std::min(fbWidth, clipX2) - sx);
            const uint16_t sh = static_cast<uint16_t>(std::min(fbHeight, clipY2) - sy);
            bgfx::setScissor(sx, sy, sw, sh);

            bgfx::TextureHandle tex = m_fontTexture;
            if (pcmd->GetTexID() != ImTextureID_Invalid) {
                tex.idx = static_cast<uint16_t>(pcmd->GetTexID() - 1u);
            }

            bgfx::setTexture(0, m_texUniform, tex);
            bgfx::setVertexBuffer(0, &tvb, pcmd->VtxOffset, numVertices);
            bgfx::setIndexBuffer(&tib, pcmd->IdxOffset, pcmd->ElemCount);
            bgfx::setState(
                BGFX_STATE_WRITE_RGB
                | BGFX_STATE_WRITE_A
                | BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_SRC_ALPHA, BGFX_STATE_BLEND_INV_SRC_ALPHA));
            bgfx::submit(m_viewId, m_program);
        }
    }
}

bool ImGuiOverlay::WantsCaptureMouse() const {
    return m_initialized && ImGui::GetIO().WantCaptureMouse;
}

bool ImGuiOverlay::WantsCaptureKeyboard() const {
    return m_initialized && ImGui::GetIO().WantCaptureKeyboard;
}

} // namespace engine::renderer
