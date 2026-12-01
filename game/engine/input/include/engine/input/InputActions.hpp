#pragma once

#include "engine/input/GamepadInput.hpp"

#include <array>
#include <cstdint>

namespace engine::input {

enum class BindableAction : uint8_t {
    MoveForward = 0,
    MoveBack,
    MoveLeft,
    MoveRight,
    LeanLeft,
    LeanRight,
    Jump,
    Crouch,
    Sprint,
    Prone,
    Melee,
    Ability,
    Reload,
    Grenade,
    CycleGrenade,
    UsePlate,
    Interact,
    Inspect,
    Flashlight,
    Thermal,
    Ping,
    Perspective,
    Armory,
    ZoomToggle,
    Scoreboard,
    PushToTalk,
    PushToTalkProx,
    TeamChat,
    AllChat,
    DeployGadget,
    FireModeToggle,
    DropWeapon,
    Count
};

using KeyBindingTable = std::array<int32_t, static_cast<std::size_t>(BindableAction::Count)>;

class InputState;

/// Device-agnostic player command sampled per simulation tick.
/// Designed for both local offline simulation and multiplayer network transmission.
struct PlayerInputCmd {
    uint32_t sequenceId = 0;
    uint32_t tickIndex = 0;

    float moveForward = 0.0f; // [-1, 1]
    float moveRight = 0.0f;   // [-1, 1]
    float leanInput = 0.0f;   // -1 = Lean Left (Q), +1 = Lean Right (E)
    float lookYawDelta = 0.0f;   // degrees accumulated since last tick
    float lookPitchDelta = 0.0f; // degrees accumulated since last tick

    bool jumpHeld = false;
    bool jumpPressed = false;
    bool crouchHeld = false;
    bool sprintHeld = false;
    bool sprintBlocked = false; // set by the match: firing / reloading / heavy weapon cancels tactical sprint
    bool pronePressed = false;  // toggle third (prone) stance
    bool meleePressed = false;  // melee / finisher / takedown
    bool abilityPressed = false; // operator active ability (K)
    bool fireHeld = false;
    bool firePressed = false;
    bool adsHeld = false;
    bool reloadPressed = false;
    bool throwGrenadePressed = false;
    bool throwGrenadeHeld = false;
    bool switchPerspectivePressed = false;
    bool buyMenuPressed = false;
    bool cycleThrowablePressed = false;
    bool useEquipmentPressed = false;
    bool thermalTogglePressed = false;
    bool holdBreathHeld = false;
    bool inspectPressed = false;
    bool flashlightPressed = false;
    bool interactPressed = false;
    bool interactHeld = false;
    bool pingPressed = false;
    bool pingHeld = false;
    bool scoreboardHeld = false;
    bool deployGadgetPressed = false;
    bool fireModeTogglePressed = false;
    bool dropWeaponPressed = false;
    int8_t zoomStepDelta = 0; // -1 = zoom out, +1 = zoom in
    uint8_t weaponSlot = 0; // 0 = no change, 1..N = requested slot
    int8_t weaponCycleDelta = 0; // -1 = prev slot, 0 = none, +1 = next slot
    uint8_t scorestreakSlot = 0; // 0 = none, 1 = UAV [9], 2 = CarePackage [0], 3 = Airstrike [H], 4 = ReconDrone []]
    uint8_t squadOrderSlot = 0;  // 0 = none, 1 = Follow [F3], 2 = Hold [F4], 3 = Rush [F5], 4 = Cover [F6]
    uint8_t quickChatSlot = 0;   // 0 = none, 1..6 = radial tactical callout sector
};

/// Maps raw keyboard/mouse, gamepad, and virtual touch/gyro inputs into PlayerInputCmd.
class InputActionMapper {
public:
    struct Settings {
        float mouseSensitivity = 0.14f;
        float gamepadLookSpeedDegPerSec = 180.0f;
        float gyroSensitivity = 1.0f;
        float touchLookSensitivity = 1.0f;
        bool gyroEnabled = true;
        bool gyroAdsOnly = false;
        float stickDeadzone = 0.15f;
        bool gamepadRumble = true;
        bool invertY = false;
        KeyBindingTable keyBindings = DefaultKeyBindings();
    };

    [[nodiscard]] static KeyBindingTable DefaultKeyBindings();
    [[nodiscard]] static const char* ActionDisplayName(BindableAction action);
    [[nodiscard]] static const char* ActionConfigKey(BindableAction action);
    [[nodiscard]] static const char* ScancodeDisplayName(int32_t sdlScancode);

    void SetSettings(const Settings& settings) { m_settings = settings; }
    [[nodiscard]] const Settings& GetSettings() const { return m_settings; }
    void SetLookSensitivityScale(float scale) { m_lookScale = scale; }
    [[nodiscard]] int32_t BoundScancode(BindableAction action) const;
    void SetKeyBinding(BindableAction action, int32_t sdlScancode);
    void ResetDefaultBindings();

    [[nodiscard]] GamepadInput& Gamepad() { return m_gamepad; }
    [[nodiscard]] const GamepadInput& Gamepad() const { return m_gamepad; }

    /// Accumulates continuous look deltas (mouse / gyro / touch) across render frames
    /// before the next fixed simulation tick consumes them.
    void AccumulateFrameLook(
        const InputState& input,
        float gyroYawDeg = 0.0f,
        float gyroPitchDeg = 0.0f,
        float touchYawDeg = 0.0f,
        float touchPitchDeg = 0.0f);

    /// Samples a deterministic PlayerInputCmd for a simulation tick and clears accumulated look deltas.
    [[nodiscard]] PlayerInputCmd SampleTickCommand(
        const InputState& input,
        uint32_t sequenceId,
        uint32_t tickIndex,
        float fixedDt);

private:
    Settings m_settings{};
    GamepadInput m_gamepad;
    float m_lookScale = 1.0f;
    float m_accumYawDeg = 0.0f;
    float m_accumPitchDeg = 0.0f;
};

} // namespace engine::input
