#pragma once

#include <SDL3/SDL_events.h>
#include <SDL3/SDL_gamepad.h>
#include <array>
#include <cstdint>
#include <string>

namespace engine::input {

struct GamepadSample {
    bool connected = false;
    float moveForward = 0.0f;
    float moveRight = 0.0f;
    float lookYawDeg = 0.0f;
    float lookPitchDeg = 0.0f;
    bool fireHeld = false;
    bool firePressed = false;
    bool adsHeld = false;
    bool jumpHeld = false;
    bool jumpPressed = false;
    bool crouchHeld = false;
    bool sprintHeld = false;
    bool reloadPressed = false;
    bool throwGrenadePressed = false;
    bool switchPerspectivePressed = false;
    int8_t weaponCycleDelta = 0; // -1 prev, 0 none, +1 next
};

/// Manages persistent SDL3 Gamepad connection, exponential deadzone curve,
/// edge-triggered button presses, Start pause menu toggle, and dual-motor rumble haptics.
class GamepadInput {
public:
    GamepadInput() = default;
    ~GamepadInput();

    GamepadInput(const GamepadInput&) = delete;
    GamepadInput& operator=(const GamepadInput&) = delete;

    void ProcessEvent(const SDL_Event& event);
    void RefreshConnection();
    void Shutdown();

    [[nodiscard]] GamepadSample Sample(
        float deadzone,
        float lookSpeedDegPerSec,
        bool invertY,
        float dt);

    [[nodiscard]] bool ConsumePausePressed();
    void TriggerRumble(float lowFreq01, float highFreq01, uint32_t durationMs);

    [[nodiscard]] bool IsConnected() const { return m_gamepad != nullptr; }
    [[nodiscard]] const std::string& DeviceName() const { return m_deviceName; }

private:
    void OpenFirstAvailable();

    SDL_Gamepad* m_gamepad = nullptr;
    std::string m_deviceName;
    std::array<bool, SDL_GAMEPAD_BUTTON_COUNT> m_prevButtons{};
    bool m_prevRightTrigger = false;
    bool m_pauseQueued = false;
};

} // namespace engine::input
