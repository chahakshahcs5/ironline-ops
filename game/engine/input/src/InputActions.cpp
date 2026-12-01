#include "engine/input/InputActions.hpp"
#include "engine/input/InputState.hpp"

#include <SDL3/SDL_keyboard.h>
#include <SDL3/SDL_scancode.h>
#include <algorithm>
#include <cmath>

namespace engine::input {

KeyBindingTable InputActionMapper::DefaultKeyBindings() {
    KeyBindingTable t{};
    t[static_cast<size_t>(BindableAction::MoveForward)]  = SDL_SCANCODE_W;
    t[static_cast<size_t>(BindableAction::MoveBack)]     = SDL_SCANCODE_S;
    t[static_cast<size_t>(BindableAction::MoveLeft)]     = SDL_SCANCODE_A;
    t[static_cast<size_t>(BindableAction::MoveRight)]    = SDL_SCANCODE_D;
    t[static_cast<size_t>(BindableAction::LeanLeft)]     = SDL_SCANCODE_Q;
    t[static_cast<size_t>(BindableAction::LeanRight)]    = SDL_SCANCODE_E;
    t[static_cast<size_t>(BindableAction::Jump)]         = SDL_SCANCODE_SPACE;
    t[static_cast<size_t>(BindableAction::Crouch)]       = SDL_SCANCODE_LCTRL;
    t[static_cast<size_t>(BindableAction::Sprint)]       = SDL_SCANCODE_LSHIFT;
    t[static_cast<size_t>(BindableAction::Prone)]        = SDL_SCANCODE_U;
    t[static_cast<size_t>(BindableAction::Melee)]        = SDL_SCANCODE_J;
    t[static_cast<size_t>(BindableAction::Ability)]      = SDL_SCANCODE_K;
    t[static_cast<size_t>(BindableAction::Reload)]       = SDL_SCANCODE_R;
    t[static_cast<size_t>(BindableAction::Grenade)]      = SDL_SCANCODE_G;
    t[static_cast<size_t>(BindableAction::CycleGrenade)] = SDL_SCANCODE_T;
    t[static_cast<size_t>(BindableAction::UsePlate)]     = SDL_SCANCODE_X;
    t[static_cast<size_t>(BindableAction::Interact)]     = SDL_SCANCODE_F;
    t[static_cast<size_t>(BindableAction::Inspect)]      = SDL_SCANCODE_I;
    t[static_cast<size_t>(BindableAction::Flashlight)]   = SDL_SCANCODE_L;
    t[static_cast<size_t>(BindableAction::Thermal)]      = SDL_SCANCODE_N;
    t[static_cast<size_t>(BindableAction::Ping)]         = SDL_SCANCODE_P;
    t[static_cast<size_t>(BindableAction::Perspective)]  = SDL_SCANCODE_V;
    t[static_cast<size_t>(BindableAction::Armory)]         = SDL_SCANCODE_B;
    t[static_cast<size_t>(BindableAction::ZoomToggle)]     = SDL_SCANCODE_Z;
    t[static_cast<size_t>(BindableAction::Scoreboard)]     = SDL_SCANCODE_TAB;
    t[static_cast<size_t>(BindableAction::PushToTalk)]     = SDL_SCANCODE_GRAVE;
    t[static_cast<size_t>(BindableAction::PushToTalkProx)] = SDL_SCANCODE_M;
    t[static_cast<size_t>(BindableAction::TeamChat)]       = SDL_SCANCODE_Y;
    t[static_cast<size_t>(BindableAction::AllChat)]        = SDL_SCANCODE_RETURN;
    t[static_cast<size_t>(BindableAction::DeployGadget)]   = SDL_SCANCODE_O;
    t[static_cast<size_t>(BindableAction::FireModeToggle)] = SDL_SCANCODE_PERIOD;
    t[static_cast<size_t>(BindableAction::DropWeapon)]     = SDL_SCANCODE_COMMA;
    return t;
}

const char* InputActionMapper::ActionDisplayName(BindableAction action) {
    static constexpr const char* kNames[static_cast<size_t>(BindableAction::Count)] = {
        "Move Forward", "Move Back", "Strafe Left", "Strafe Right",
        "Lean Left", "Lean Right", "Jump / Skip Cam", "Crouch / Slide",
        "Tactical Sprint", "Prone Stance", "Melee / Finisher", "Operator Ability",
        "Reload Weapon", "Throw Grenade", "Cycle Throwable", "Apply Armor Plate",
        "Interact / Bomb / C4", "Inspect Weapon", "Tac Flashlight", "Thermal Optic",
        "Tactical Ping", "Switch 1P / 3P", "Open Armory", "Scope Zoom", "Scoreboard",
        "Push-To-Talk (Squad)", "Push-To-Talk (Proximity)", "Team Text Chat", "All Text Chat",
        "Deploy Field Gadget", "Cycle Fire Mode", "Drop Weapon"
    };
    const auto idx = static_cast<size_t>(action);
    return (idx < static_cast<size_t>(BindableAction::Count)) ? kNames[idx] : "Action";
}

const char* InputActionMapper::ActionConfigKey(BindableAction action) {
    static constexpr const char* kKeys[static_cast<size_t>(BindableAction::Count)] = {
        "move_forward", "move_back", "move_left", "move_right",
        "lean_left", "lean_right", "jump", "crouch",
        "sprint", "prone", "melee", "ability",
        "reload", "grenade", "cycle_grenade", "use_plate",
        "interact", "inspect", "flashlight", "thermal",
        "ping", "perspective", "armory", "zoom_toggle", "scoreboard",
        "push_to_talk", "push_to_talk_prox", "team_chat", "all_chat", "deploy_gadget",
        "fire_mode_toggle", "drop_weapon"
    };
    const auto idx = static_cast<size_t>(action);
    return (idx < static_cast<size_t>(BindableAction::Count)) ? kKeys[idx] : "action";
}

const char* InputActionMapper::ScancodeDisplayName(int32_t sdlScancode) {
    if (sdlScancode <= 0 || sdlScancode >= SDL_SCANCODE_COUNT) return "UNBOUND";
    const char* name = SDL_GetScancodeName(static_cast<SDL_Scancode>(sdlScancode));
    return (name && name[0] != '\0') ? name : "KEY";
}

int32_t InputActionMapper::BoundScancode(BindableAction action) const {
    const auto idx = static_cast<size_t>(action);
    if (idx >= m_settings.keyBindings.size()) return 0;
    return m_settings.keyBindings[idx];
}

void InputActionMapper::SetKeyBinding(BindableAction action, int32_t sdlScancode) {
    const auto idx = static_cast<size_t>(action);
    if (idx < m_settings.keyBindings.size() && sdlScancode > 0 && sdlScancode < SDL_SCANCODE_COUNT) {
        m_settings.keyBindings[idx] = sdlScancode;
    }
}

void InputActionMapper::ResetDefaultBindings() {
    m_settings.keyBindings = DefaultKeyBindings();
}

void InputActionMapper::AccumulateFrameLook(
    const InputState& input,
    float gyroYawDeg,
    float gyroPitchDeg,
    float touchYawDeg,
    float touchPitchDeg) {
    const float ySign = m_settings.invertY ? -1.0f : 1.0f;
    const float sensScale = std::clamp(m_lookScale, 0.08f, 1.5f);
    m_accumYawDeg += input.MouseDeltaX() * m_settings.mouseSensitivity * sensScale;
    m_accumPitchDeg -= input.MouseDeltaY() * m_settings.mouseSensitivity * sensScale * ySign;

    if (m_settings.gyroEnabled) {
        m_accumYawDeg += gyroYawDeg * m_settings.gyroSensitivity * sensScale;
        m_accumPitchDeg += gyroPitchDeg * m_settings.gyroSensitivity * sensScale * ySign;
    }

    m_accumYawDeg += touchYawDeg * m_settings.touchLookSensitivity * sensScale;
    m_accumPitchDeg += touchPitchDeg * m_settings.touchLookSensitivity * sensScale * ySign;
}

PlayerInputCmd InputActionMapper::SampleTickCommand(
    const InputState& input,
    uint32_t sequenceId,
    uint32_t tickIndex,
    float fixedDt) {
    PlayerInputCmd cmd;
    cmd.sequenceId = sequenceId;
    cmd.tickIndex = tickIndex;

    auto keyDown = [&](BindableAction a) -> bool {
        const int32_t sc = BoundScancode(a);
        return sc > 0 && sc < SDL_SCANCODE_COUNT && input.IsKeyDown(static_cast<SDL_Scancode>(sc));
    };
    auto keyPressed = [&](BindableAction a) -> bool {
        const int32_t sc = BoundScancode(a);
        return sc > 0 && sc < SDL_SCANCODE_COUNT && input.WasKeyPressed(static_cast<SDL_Scancode>(sc));
    };

    // Keyboard & Mouse (bound via rebindable keyBindings table)
    float fwd = 0.0f;
    float right = 0.0f;
    if (keyDown(BindableAction::MoveForward)) fwd += 1.0f;
    if (keyDown(BindableAction::MoveBack))    fwd -= 1.0f;
    if (keyDown(BindableAction::MoveRight))   right += 1.0f;
    if (keyDown(BindableAction::MoveLeft))    right -= 1.0f;
    if (keyDown(BindableAction::LeanRight))   cmd.leanInput += 1.0f;
    if (keyDown(BindableAction::LeanLeft))    cmd.leanInput -= 1.0f;

    cmd.jumpHeld = keyDown(BindableAction::Jump);
    cmd.jumpPressed = keyPressed(BindableAction::Jump);
    cmd.crouchHeld = keyDown(BindableAction::Crouch) ||
        (BoundScancode(BindableAction::Crouch) == SDL_SCANCODE_LCTRL && input.IsKeyDown(SDL_SCANCODE_C));
    cmd.sprintHeld = keyDown(BindableAction::Sprint);
    cmd.pronePressed = keyPressed(BindableAction::Prone);
    cmd.meleePressed = keyPressed(BindableAction::Melee);
    cmd.abilityPressed = keyPressed(BindableAction::Ability);
    cmd.fireHeld = input.IsMouseButtonDown(MouseButton::Left);
    cmd.firePressed = input.WasMouseButtonPressed(MouseButton::Left);
    cmd.adsHeld = input.IsMouseButtonDown(MouseButton::Right);
    cmd.reloadPressed = keyPressed(BindableAction::Reload);
    cmd.throwGrenadePressed = keyPressed(BindableAction::Grenade);
    cmd.throwGrenadeHeld = keyDown(BindableAction::Grenade);
    cmd.switchPerspectivePressed = keyPressed(BindableAction::Perspective);
    cmd.buyMenuPressed = keyPressed(BindableAction::Armory);
    cmd.cycleThrowablePressed = keyPressed(BindableAction::CycleGrenade);
    cmd.useEquipmentPressed = keyPressed(BindableAction::UsePlate);
    cmd.thermalTogglePressed = keyPressed(BindableAction::Thermal);
    cmd.holdBreathHeld = keyDown(BindableAction::Sprint);
    cmd.inspectPressed = keyPressed(BindableAction::Inspect);
    cmd.flashlightPressed = keyPressed(BindableAction::Flashlight);
    cmd.interactPressed = keyPressed(BindableAction::Interact);
    cmd.interactHeld = keyDown(BindableAction::Interact);
    cmd.pingPressed = keyPressed(BindableAction::Ping) || input.WasMouseButtonPressed(MouseButton::Middle);
    cmd.pingHeld = keyDown(BindableAction::Ping) || input.IsMouseButtonDown(MouseButton::Middle);
    cmd.scoreboardHeld = keyDown(BindableAction::Scoreboard);
    cmd.deployGadgetPressed = keyPressed(BindableAction::DeployGadget);
    cmd.fireModeTogglePressed = keyPressed(BindableAction::FireModeToggle);
    cmd.dropWeaponPressed = keyPressed(BindableAction::DropWeapon);

    if (keyPressed(BindableAction::ZoomToggle)) {
        cmd.zoomStepDelta = 1;
    }

    if (input.WasKeyPressed(SDL_SCANCODE_1)) cmd.weaponSlot = 1;
    else if (input.WasKeyPressed(SDL_SCANCODE_2)) cmd.weaponSlot = 2;
    else if (input.WasKeyPressed(SDL_SCANCODE_3)) cmd.weaponSlot = 3;
    else if (input.WasKeyPressed(SDL_SCANCODE_4)) cmd.weaponSlot = 4;
    else if (input.WasKeyPressed(SDL_SCANCODE_5)) cmd.weaponSlot = 5;
    else if (input.WasKeyPressed(SDL_SCANCODE_6)) cmd.weaponSlot = 6;
    else if (input.WasKeyPressed(SDL_SCANCODE_7)) cmd.weaponSlot = 7;
    else if (input.WasKeyPressed(SDL_SCANCODE_8)) cmd.weaponSlot = 8;
    else if (input.WasKeyPressed(SDL_SCANCODE_MINUS)) cmd.weaponSlot = 9;

    if (input.WasKeyPressed(SDL_SCANCODE_9)) cmd.scorestreakSlot = 1;
    else if (input.WasKeyPressed(SDL_SCANCODE_0)) cmd.scorestreakSlot = 2;
    else if (input.WasKeyPressed(SDL_SCANCODE_H)) cmd.scorestreakSlot = 3;
    else if (input.WasKeyPressed(SDL_SCANCODE_RIGHTBRACKET)) cmd.scorestreakSlot = 4;

    if (input.WasKeyPressed(SDL_SCANCODE_F3)) cmd.squadOrderSlot = 1;
    else if (input.WasKeyPressed(SDL_SCANCODE_F4)) cmd.squadOrderSlot = 2;
    else if (input.WasKeyPressed(SDL_SCANCODE_F5)) cmd.squadOrderSlot = 3;
    else if (input.WasKeyPressed(SDL_SCANCODE_F6)) cmd.squadOrderSlot = 4;

    if (input.ScrollDeltaY() > 0.1f) {
        if (cmd.adsHeld) cmd.zoomStepDelta = 1;
        else cmd.weaponCycleDelta = -1;
    } else if (input.ScrollDeltaY() < -0.1f) {
        if (cmd.adsHeld) cmd.zoomStepDelta = -1;
        else cmd.weaponCycleDelta = 1;
    }

    // Persistent SDL3 Gamepad
    const GamepadSample gp = m_gamepad.Sample(
        m_settings.stickDeadzone,
        m_settings.gamepadLookSpeedDegPerSec,
        m_settings.invertY,
        fixedDt);
    if (gp.connected) {
        fwd += gp.moveForward;
        right += gp.moveRight;
        m_accumYawDeg += gp.lookYawDeg;
        m_accumPitchDeg += gp.lookPitchDeg;

        cmd.fireHeld = cmd.fireHeld || gp.fireHeld;
        cmd.firePressed = cmd.firePressed || gp.firePressed;
        cmd.adsHeld = cmd.adsHeld || gp.adsHeld;
        cmd.jumpHeld = cmd.jumpHeld || gp.jumpHeld;
        cmd.jumpPressed = cmd.jumpPressed || gp.jumpPressed;
        cmd.crouchHeld = cmd.crouchHeld || gp.crouchHeld;
        cmd.sprintHeld = cmd.sprintHeld || gp.sprintHeld;
        cmd.reloadPressed = cmd.reloadPressed || gp.reloadPressed;
        cmd.throwGrenadePressed = cmd.throwGrenadePressed || gp.throwGrenadePressed;
        cmd.switchPerspectivePressed = cmd.switchPerspectivePressed || gp.switchPerspectivePressed;
        if (gp.weaponCycleDelta != 0) {
            cmd.weaponCycleDelta = gp.weaponCycleDelta;
        }
    }

    const float lenSq = fwd * fwd + right * right;
    if (lenSq > 1.0f) {
        const float invLen = 1.0f / std::sqrt(lenSq);
        fwd *= invLen;
        right *= invLen;
    }
    cmd.moveForward = std::clamp(fwd, -1.0f, 1.0f);
    cmd.moveRight = std::clamp(right, -1.0f, 1.0f);

    cmd.lookYawDelta = m_accumYawDeg;
    cmd.lookPitchDelta = m_accumPitchDeg;
    m_accumYawDeg = 0.0f;
    m_accumPitchDeg = 0.0f;

    return cmd;
}

} // namespace engine::input
