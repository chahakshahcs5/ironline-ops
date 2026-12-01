#include "engine/input/InputState.hpp"

#include <SDL3/SDL_mouse.h>
#include <SDL3/SDL_touch.h>
#include <algorithm>

namespace engine::input {

namespace {
int MapSdlButton(Uint8 button) {
    switch (button) {
    case SDL_BUTTON_LEFT:   return static_cast<int>(MouseButton::Left);
    case SDL_BUTTON_RIGHT:  return static_cast<int>(MouseButton::Right);
    case SDL_BUTTON_MIDDLE: return static_cast<int>(MouseButton::Middle);
    default:                return -1;
    }
}
} // namespace

void InputState::BeginFrame() {
    m_keysPrev = m_keysDown;
    m_mousePrev = m_mouseDown;
    m_mouseDeltaX = 0.0f;
    m_mouseDeltaY = 0.0f;
    m_scrollDeltaY = 0.0f;
}

void InputState::ProcessEvent(const SDL_Event& event) {
    switch (event.type) {
    case SDL_EVENT_KEY_DOWN:
        if (!event.key.repeat && event.key.scancode < SDL_SCANCODE_COUNT) {
            m_keysDown[event.key.scancode] = true;
        }
        break;
    case SDL_EVENT_KEY_UP:
        if (event.key.scancode < SDL_SCANCODE_COUNT) {
            m_keysDown[event.key.scancode] = false;
        }
        break;
    case SDL_EVENT_MOUSE_BUTTON_DOWN: {
        if (event.button.which == SDL_TOUCH_MOUSEID) {
            break;
        }
        const int idx = MapSdlButton(event.button.button);
        if (idx >= 0) {
            m_mouseDown[static_cast<size_t>(idx)] = true;
        }
        break;
    }
    case SDL_EVENT_MOUSE_BUTTON_UP: {
        if (event.button.which == SDL_TOUCH_MOUSEID) {
            break;
        }
        const int idx = MapSdlButton(event.button.button);
        if (idx >= 0) {
            m_mouseDown[static_cast<size_t>(idx)] = false;
        }
        break;
    }
    case SDL_EVENT_MOUSE_MOTION:
        if (event.motion.which == SDL_TOUCH_MOUSEID) {
            break;
        }
        if (m_mouseCaptured || m_mouseDown[static_cast<size_t>(MouseButton::Right)]) {
            if (m_ignoreNextMouseDelta) {
                m_ignoreNextMouseDelta = false;
            } else {
                m_mouseDeltaX += event.motion.xrel;
                m_mouseDeltaY += event.motion.yrel;
            }
        }
        break;
    case SDL_EVENT_MOUSE_WHEEL:
        m_scrollDeltaY += event.wheel.y;
        break;
    default:
        break;
    }
}

void InputState::ClearHeldInputs() {
    m_keysDown.fill(false);
    m_keysPrev.fill(false);
    m_mouseDown.fill(false);
    m_mousePrev.fill(false);
    m_mouseDeltaX = 0.0f;
    m_mouseDeltaY = 0.0f;
    m_scrollDeltaY = 0.0f;
}

bool InputState::IsKeyDown(SDL_Scancode key) const {
    return key < SDL_SCANCODE_COUNT && m_keysDown[key];
}

bool InputState::WasKeyPressed(SDL_Scancode key) const {
    return key < SDL_SCANCODE_COUNT && m_keysDown[key] && !m_keysPrev[key];
}

bool InputState::IsMouseButtonDown(MouseButton btn) const {
    return m_mouseDown[static_cast<size_t>(btn)];
}

bool InputState::WasMouseButtonPressed(MouseButton btn) const {
    const auto idx = static_cast<size_t>(btn);
    return m_mouseDown[idx] && !m_mousePrev[idx];
}

void InputState::ClearMouseButtons() {
    m_mouseDown.fill(false);
    m_mousePrev.fill(false);
}

void InputState::SetMouseCaptured(SDL_Window* window, bool captured) {
    if (captured && !m_mouseCaptured) {
        m_ignoreNextMouseDelta = true;
        m_mouseDeltaX = 0.0f;
        m_mouseDeltaY = 0.0f;
    }
    m_mouseCaptured = captured;
    if (window) {
        SDL_SetWindowRelativeMouseMode(window, captured);
    }
}

} // namespace engine::input
