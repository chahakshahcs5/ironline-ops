#include "engine/input/GamepadInput.hpp"

#include <algorithm>
#include <cmath>

namespace engine::input {

namespace {
float ApplyExponentialDeadzone(float value, float deadzone) {
    const float dz = std::clamp(deadzone, 0.05f, 0.45f);
    const float absVal = std::abs(value);
    if (absVal <= dz) {
        return 0.0f;
    }
    const float norm = std::min(1.0f, (absVal - dz) / std::max(0.01f, 1.0f - dz));
    const float curved = std::pow(norm, 1.65f);
    return (value < 0.0f) ? -curved : curved;
}
} // namespace

GamepadInput::~GamepadInput() {
    Shutdown();
}

void GamepadInput::Shutdown() {
    if (m_gamepad) {
        SDL_CloseGamepad(m_gamepad);
        m_gamepad = nullptr;
    }
    m_deviceName.clear();
    m_prevButtons.fill(false);
    m_prevRightTrigger = false;
}

void GamepadInput::OpenFirstAvailable() {
    if (m_gamepad) return;
    int count = 0;
    if (SDL_JoystickID* pads = SDL_GetGamepads(&count)) {
        for (int i = 0; i < count; ++i) {
            if (SDL_Gamepad* candidate = SDL_OpenGamepad(pads[i])) {
                m_gamepad = candidate;
                const char* nm = SDL_GetGamepadName(candidate);
                m_deviceName = nm ? nm : "Standard Controller";
                break;
            }
        }
        SDL_free(pads);
    }
}

void GamepadInput::RefreshConnection() {
    if (m_gamepad && !SDL_GamepadConnected(m_gamepad)) {
        Shutdown();
    }
    if (!m_gamepad) {
        OpenFirstAvailable();
    }
}

void GamepadInput::ProcessEvent(const SDL_Event& event) {
    switch (event.type) {
    case SDL_EVENT_GAMEPAD_ADDED:
        if (!m_gamepad) {
            OpenFirstAvailable();
        }
        break;
    case SDL_EVENT_GAMEPAD_REMOVED:
        if (m_gamepad && SDL_GetGamepadID(m_gamepad) == event.gdevice.which) {
            Shutdown();
            OpenFirstAvailable();
        }
        break;
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
        if (event.gbutton.button == SDL_GAMEPAD_BUTTON_START) {
            m_pauseQueued = true;
        }
        break;
    default:
        break;
    }
}

bool GamepadInput::ConsumePausePressed() {
    const bool p = m_pauseQueued;
    m_pauseQueued = false;
    return p;
}

void GamepadInput::TriggerRumble(float lowFreq01, float highFreq01, uint32_t durationMs) {
    if (!m_gamepad) return;
    const Uint16 low = static_cast<Uint16>(std::clamp(lowFreq01, 0.0f, 1.0f) * 65535.0f);
    const Uint16 high = static_cast<Uint16>(std::clamp(highFreq01, 0.0f, 1.0f) * 65535.0f);
    const Uint32 ms = std::clamp<uint32_t>(durationMs, 15u, 450u);
    SDL_RumbleGamepad(m_gamepad, low, high, ms);
}

GamepadSample GamepadInput::Sample(
    float deadzone,
    float lookSpeedDegPerSec,
    bool invertY,
    float dt) {
    GamepadSample out;
    RefreshConnection();
    if (!m_gamepad) {
        return out;
    }

    out.connected = true;
    const float lx = ApplyExponentialDeadzone(
        static_cast<float>(SDL_GetGamepadAxis(m_gamepad, SDL_GAMEPAD_AXIS_LEFTX)) / 32767.0f,
        deadzone);
    const float ly = ApplyExponentialDeadzone(
        static_cast<float>(SDL_GetGamepadAxis(m_gamepad, SDL_GAMEPAD_AXIS_LEFTY)) / 32767.0f,
        deadzone);
    out.moveRight = lx;
    out.moveForward = -ly;

    const float rx = ApplyExponentialDeadzone(
        static_cast<float>(SDL_GetGamepadAxis(m_gamepad, SDL_GAMEPAD_AXIS_RIGHTX)) / 32767.0f,
        deadzone);
    const float ry = ApplyExponentialDeadzone(
        static_cast<float>(SDL_GetGamepadAxis(m_gamepad, SDL_GAMEPAD_AXIS_RIGHTY)) / 32767.0f,
        deadzone);
    const float ySign = invertY ? -1.0f : 1.0f;
    out.lookYawDeg = rx * lookSpeedDegPerSec * dt;
    out.lookPitchDeg = -ry * lookSpeedDegPerSec * dt * ySign;

    const float rt = static_cast<float>(SDL_GetGamepadAxis(m_gamepad, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER)) / 32767.0f;
    const float lt = static_cast<float>(SDL_GetGamepadAxis(m_gamepad, SDL_GAMEPAD_AXIS_LEFT_TRIGGER)) / 32767.0f;
    const bool rtDown = (rt > 0.35f);
    out.fireHeld = rtDown;
    out.firePressed = rtDown && !m_prevRightTrigger;
    m_prevRightTrigger = rtDown;
    out.adsHeld = (lt > 0.35f);

    auto readBtn = [&](SDL_GamepadButton b) {
        return SDL_GetGamepadButton(m_gamepad, b);
    };
    auto readJustPressed = [&](SDL_GamepadButton b) {
        const size_t idx = static_cast<size_t>(b);
        return readBtn(b) && !m_prevButtons[idx];
    };

    out.jumpHeld = readBtn(SDL_GAMEPAD_BUTTON_SOUTH);
    out.jumpPressed = readJustPressed(SDL_GAMEPAD_BUTTON_SOUTH);
    out.crouchHeld = readBtn(SDL_GAMEPAD_BUTTON_EAST);
    out.sprintHeld = readBtn(SDL_GAMEPAD_BUTTON_LEFT_STICK) || (std::hypot(lx, ly) > 0.88f && out.moveForward > 0.4f);
    out.reloadPressed = readJustPressed(SDL_GAMEPAD_BUTTON_WEST);
    out.throwGrenadePressed = readJustPressed(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER);
    out.switchPerspectivePressed = readJustPressed(SDL_GAMEPAD_BUTTON_DPAD_UP);

    if (readJustPressed(SDL_GAMEPAD_BUTTON_NORTH)) {
        out.weaponCycleDelta = 1;
    } else if (readJustPressed(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER)) {
        out.weaponCycleDelta = -1;
    }

    for (size_t i = 0; i < m_prevButtons.size(); ++i) {
        m_prevButtons[i] = readBtn(static_cast<SDL_GamepadButton>(i));
    }

    return out;
}

} // namespace engine::input
