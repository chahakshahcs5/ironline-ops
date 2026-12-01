#pragma once

#include <SDL3/SDL_events.h>
#include <SDL3/SDL_scancode.h>
#include <array>
#include <cstdint>

namespace engine::input {

enum class MouseButton : uint8_t {
    Left = 0,
    Right = 1,
    Middle = 2,
    Count = 3
};

class InputState {
public:
    void BeginFrame();
    void ProcessEvent(const SDL_Event& event);

    [[nodiscard]] bool IsKeyDown(SDL_Scancode key) const;
    [[nodiscard]] bool WasKeyPressed(SDL_Scancode key) const;

    [[nodiscard]] bool IsMouseButtonDown(MouseButton btn) const;
    [[nodiscard]] bool WasMouseButtonPressed(MouseButton btn) const;

    [[nodiscard]] float MouseDeltaX() const { return m_mouseDeltaX; }
    [[nodiscard]] float MouseDeltaY() const { return m_mouseDeltaY; }
    [[nodiscard]] float ScrollDeltaY() const { return m_scrollDeltaY; }

    [[nodiscard]] bool IsMouseCaptured() const { return m_mouseCaptured; }
    void SetMouseCaptured(SDL_Window* window, bool captured);
    void ClearHeldInputs();
    void ClearMouseButtons();

private:
    std::array<bool, SDL_SCANCODE_COUNT> m_keysDown{};
    std::array<bool, SDL_SCANCODE_COUNT> m_keysPrev{};
    std::array<bool, static_cast<size_t>(MouseButton::Count)> m_mouseDown{};
    std::array<bool, static_cast<size_t>(MouseButton::Count)> m_mousePrev{};

    float m_mouseDeltaX = 0.0f;
    float m_mouseDeltaY = 0.0f;
    float m_scrollDeltaY = 0.0f;
    bool m_mouseCaptured = false;
    bool m_ignoreNextMouseDelta = false;
};

} // namespace engine::input
