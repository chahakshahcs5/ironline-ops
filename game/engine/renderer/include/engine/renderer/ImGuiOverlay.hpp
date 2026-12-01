#pragma once

#include <SDL3/SDL_events.h>
#include <SDL3/SDL_touch.h>
#include <SDL3/SDL_video.h>
#include <bgfx/bgfx.h>
#include <vector>

namespace engine::renderer {

class ImGuiOverlay {
public:
    bool Init(SDL_Window* window, bgfx::ViewId viewId = 255);
    void Shutdown();

    bool ProcessEvent(const SDL_Event& event, bool forwardTouchToUi = true);
    void ResetPointerState();
    void BeginFrame(uint32_t width, uint32_t height, float displayScale = 1.0f);
    void EndFrameAndRender();

    [[nodiscard]] bool WantsCaptureMouse() const;
    [[nodiscard]] bool WantsCaptureKeyboard() const;

private:
    bool m_initialized = false;
    SDL_Window* m_window = nullptr;
    bool m_uiFingerActive = false;
    SDL_FingerID m_uiFingerId = 0;
    float m_lastUiTouchX = -10000.0f;
    float m_lastUiTouchY = -10000.0f;
    bgfx::ViewId m_viewId = 255;
    bgfx::ProgramHandle m_program = BGFX_INVALID_HANDLE;
    bgfx::TextureHandle m_fontTexture = BGFX_INVALID_HANDLE;
    std::vector<bgfx::TextureHandle> m_managedTextures;
    bgfx::UniformHandle m_texUniform = BGFX_INVALID_HANDLE;
    bgfx::VertexLayout m_layout{};
};

} // namespace engine::renderer
