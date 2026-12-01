#pragma once

#include <SDL3/SDL_events.h>
#include <SDL3/SDL_sensor.h>
#include <SDL3/SDL_touch.h>
#include <SDL3/SDL_video.h>
#include <array>
#include <cstdint>

namespace engine::input {

enum class TouchButtonId : uint8_t {
    Fire = 0,
    Ads,
    Jump,
    Crouch,
    Reload,
    Grenade,
    CycleWeapon,
    Perspective,
    Ability,
    Plate,
    Interact,
    Zoom,
    Pause,
    Armory,
    Scoreboard,
    Count
};

struct TouchControlZone {
    TouchButtonId id = TouchButtonId::Fire;
    bool visible = false;
    bool isCircle = true;
    float cx = 0.0f;     // center X in logical viewport pixels
    float cy = 0.0f;     // center Y in logical viewport pixels
    float radius = 0.0f; // hit radius if isCircle
    float halfW = 0.0f;  // half-width if !isCircle
    float halfH = 0.0f;  // half-height if !isCircle
    bool pressed = false;
};

struct TouchControlLayout {
    float viewW = 1280.0f;
    float viewH = 720.0f;
    bool isPortrait = false;
    // Normalized [0..1] idle anchor for the left virtual thumbstick ring
    float stickHomeNormX = 0.14f;
    float stickHomeNormY = 0.76f;
    float stickRadiusPx = 64.0f;
    float stickZoneMaxNormX = 0.44f;
    float stickZoneMinNormY = 0.28f;
    std::array<TouchControlZone, static_cast<size_t>(TouchButtonId::Count)> zones{};
};

struct VirtualTouchState {
    bool enabled = false;
    float moveX = 0.0f; // [-1, 1]
    float moveY = 0.0f; // [-1, 1] (up = +1)
    bool moveStickActive = false;
    float moveOriginX = 0.14f; // normalized [0..1]
    float moveOriginY = 0.76f; // normalized [0..1]
    float moveCurrentX = 0.14f;
    float moveCurrentY = 0.76f;

    float lookDeltaYawDeg = 0.0f;   // accumulated touch swipe yaw (+right)
    float lookDeltaPitchDeg = 0.0f; // accumulated touch swipe pitch (+up)

    bool sprintHeld = false;
    bool fireHeld = false;
    bool firePressed = false;
    bool adsHeld = false;
    bool jumpHeld = false;
    bool jumpPressed = false;
    bool crouchToggled = false;
    bool reloadPressed = false;
    bool throwGrenadeHeld = false;
    bool throwGrenadePressed = false;
    bool switchPerspectivePressed = false;
    bool abilityPressed = false;
    bool useEquipmentPressed = false;
    bool interactHeld = false;
    bool interactPressed = false;
    bool zoomPressed = false;
    bool pausePressed = false;
    bool armoryPressed = false;
    bool scoreboardToggled = false;
    int8_t weaponCycleDelta = 0;
};

/// Manages SDL3/Web gyroscope polling, responsive multi-touch layout zones,
/// simultaneous virtual joystick, look swipe, and independent button fingers.
class MobileSensorAndTouch {
public:
    void InitSensors();
    void ShutdownSensors();

    /// Override mode: -1 = Auto (Android/Web touch/first finger), 0 = Off, 1 = On.
    void SetTouchOverride(int8_t overrideMode);
    [[nodiscard]] int8_t TouchOverride() const { return m_touchOverride; }
    void SetTouchControlsEnabled(bool enabled);
    [[nodiscard]] bool TouchControlsEnabled() const { return m_touch.enabled; }
    void SetAdsToggleMode(bool toggleOnTap) { m_adsToggleMode = toggleOnTap; }
    [[nodiscard]] bool AdsToggleMode() const { return m_adsToggleMode; }

    /// Recomputes normalized/pixel hit zones whenever viewport or button scale changes.
    void UpdateLayout(float viewW, float viewH, float buttonScale = 1.0f);
    [[nodiscard]] const TouchControlLayout& Layout() const { return m_layout; }

    void ProcessEvent(const SDL_Event& event);
    void SampleGyroDelta(
        float dt,
        SDL_DisplayOrientation orientation,
        bool gyroEnabled,
        bool gyroAdsOnly,
        bool isAdsHeld,
        float& outYawDeg,
        float& outPitchDeg);

    /// Consumes accumulated touch swipe look deltas cleanly once per render frame.
    void ConsumeTouchLookDelta(float& outYawDeg, float& outPitchDeg);
    [[nodiscard]] bool ConsumePausePressed();
    [[nodiscard]] bool ConsumeArmoryPressed();
    void ClearOneShotTouchButtons();
    void ClearHeldTouchStates();

    [[nodiscard]] VirtualTouchState& TouchState() { return m_touch; }
    [[nodiscard]] const VirtualTouchState& TouchState() const { return m_touch; }

    [[nodiscard]] bool HasHardwareGyroscope() const { return m_gyroSensor != nullptr; }
    [[nodiscard]] bool HasGyroscope() const { return m_gyroSensor != nullptr || m_externalGyroActive; }
    [[nodiscard]] bool HasTouchDeviceCapability() const { return m_hasTouchCapability; }

    static void PushExternalGyroDelta(float yawDeg, float pitchDeg);
    static void SetExternalTouchDetected(bool detected);

private:
    static constexpr size_t kMaxTrackedFingers = 10;
    enum class FingerRole : uint8_t {
        None = 0,
        MoveStick,
        LookSwipe,
        Button
    };
    struct TrackedFinger {
        bool active = false;
        SDL_FingerID id = 0;
        FingerRole role = FingerRole::None;
        TouchButtonId button = TouchButtonId::Fire;
        float startX = 0.0f;
        float startY = 0.0f;
        float lastX = 0.0f;
        float lastY = 0.0f;
    };

    TrackedFinger* FindFinger(SDL_FingerID id);
    TrackedFinger* AllocFinger(SDL_FingerID id);
    void ReleaseFinger(TrackedFinger& tf);
    bool HitTestButton(float px, float py, TouchButtonId& outId) const;
    void ApplyButtonState(TouchButtonId id, bool down);

    SDL_Sensor* m_gyroSensor = nullptr;
    SDL_SensorID m_gyroSensorId = 0;
    float m_lastSensorGyro[3]{0.0f, 0.0f, 0.0f};
    bool m_hasSensorSample = false;

    VirtualTouchState m_touch{};
    TouchControlLayout m_layout{};
    std::array<TrackedFinger, kMaxTrackedFingers> m_fingers{};

    int8_t m_touchOverride = -1; // -1 Auto, 0 Off, 1 On
    float m_buttonScale = 1.0f;
    bool m_adsToggleMode = true;
    bool m_hasTouchCapability = false;
    bool m_externalGyroActive = false;
};

} // namespace engine::input
