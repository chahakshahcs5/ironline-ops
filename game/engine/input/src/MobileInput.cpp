#include "engine/input/MobileInput.hpp"

#include <SDL3/SDL_stdinc.h>
#include <algorithm>
#include <atomic>
#include <cmath>

#if defined(__EMSCRIPTEN__)
#include <emscripten.h>
#endif

namespace engine::input {

namespace {
std::atomic<int> s_extGyroYawMicroDeg{0};
std::atomic<int> s_extGyroPitchMicroDeg{0};
std::atomic<bool> s_extGyroSeen{false};
std::atomic<bool> s_extTouchSeen{false};
} // namespace

#if defined(__EMSCRIPTEN__)
extern "C" {
EMSCRIPTEN_KEEPALIVE void ironline_push_web_gyro(float yawDeg, float pitchDeg) {
    MobileSensorAndTouch::PushExternalGyroDelta(yawDeg, pitchDeg);
}

EMSCRIPTEN_KEEPALIVE void ironline_set_web_touch(int detected) {
    MobileSensorAndTouch::SetExternalTouchDetected(detected != 0);
}
}
#endif

void MobileSensorAndTouch::PushExternalGyroDelta(float yawDeg, float pitchDeg) {
    s_extGyroSeen.store(true, std::memory_order_relaxed);
    s_extGyroYawMicroDeg.fetch_add(static_cast<int>(std::lround(yawDeg * 1000.0f)), std::memory_order_relaxed);
    s_extGyroPitchMicroDeg.fetch_add(static_cast<int>(std::lround(pitchDeg * 1000.0f)), std::memory_order_relaxed);
}

void MobileSensorAndTouch::SetExternalTouchDetected(bool detected) {
    s_extTouchSeen.store(detected, std::memory_order_relaxed);
}

void MobileSensorAndTouch::InitSensors() {
    ShutdownSensors();
    int count = 0;
    if (SDL_SensorID* sensors = SDL_GetSensors(&count)) {
        for (int i = 0; i < count; ++i) {
            if (SDL_GetSensorTypeForID(sensors[i]) == SDL_SENSOR_GYRO) {
                m_gyroSensor = SDL_OpenSensor(sensors[i]);
                if (m_gyroSensor) {
                    m_gyroSensorId = sensors[i];
                    break;
                }
            }
        }
        SDL_free(sensors);
    }

    int touchCount = 0;
    if (SDL_TouchID* touchDevs = SDL_GetTouchDevices(&touchCount)) {
        if (touchCount > 0) {
            m_hasTouchCapability = true;
        }
        SDL_free(touchDevs);
    }

#if defined(__ANDROID__)
    m_hasTouchCapability = true;
#elif defined(__EMSCRIPTEN__)
    const int webTouch = EM_ASM_INT({
        return (navigator.maxTouchPoints > 0 ||
                ('ontouchstart' in window) ||
                (window.matchMedia && window.matchMedia('(pointer: coarse)').matches)) ? 1 : 0;
    });
    if (webTouch != 0) {
        m_hasTouchCapability = true;
        s_extTouchSeen.store(true, std::memory_order_relaxed);
    }
#endif

    if (m_touchOverride == 1) {
        m_touch.enabled = true;
    } else if (m_touchOverride == 0) {
        m_touch.enabled = false;
    } else {
        m_touch.enabled = m_hasTouchCapability || s_extTouchSeen.load(std::memory_order_relaxed);
    }
    UpdateLayout(m_layout.viewW, m_layout.viewH, m_buttonScale);
}

void MobileSensorAndTouch::ShutdownSensors() {
    if (m_gyroSensor) {
        SDL_CloseSensor(m_gyroSensor);
        m_gyroSensor = nullptr;
    }
    m_gyroSensorId = 0;
    m_hasSensorSample = false;
    ClearHeldTouchStates();
}

void MobileSensorAndTouch::SetTouchOverride(int8_t overrideMode) {
    m_touchOverride = std::clamp<int8_t>(overrideMode, -1, 1);
    if (m_touchOverride == 1) {
        m_touch.enabled = true;
    } else if (m_touchOverride == 0) {
        m_touch.enabled = false;
        ClearHeldTouchStates();
    } else {
        m_touch.enabled = m_hasTouchCapability || s_extTouchSeen.load(std::memory_order_relaxed);
    }
}

void MobileSensorAndTouch::SetTouchControlsEnabled(bool enabled) {
    m_touchOverride = enabled ? 1 : 0;
    m_touch.enabled = enabled;
    if (!enabled) {
        ClearHeldTouchStates();
    }
}

void MobileSensorAndTouch::UpdateLayout(float viewW, float viewH, float buttonScale) {
    const float w = std::max(320.0f, viewW);
    const float h = std::max(240.0f, viewH);
    const float bs = std::clamp(buttonScale, 0.70f, 1.50f);
    const float shortEdge = std::min(w, h);
    const bool portrait = (w < h * 1.05f);

    m_buttonScale = bs;
    m_layout.viewW = w;
    m_layout.viewH = h;
    m_layout.isPortrait = portrait;

    // Responsive radii: crisp thumb targets without overlap on 390p portrait or 2340x1080 raw pixels
    const float baseR = std::clamp(shortEdge * (portrait ? 0.085f : 0.072f) * bs, 24.0f, 70.0f);
    const float fireR = std::clamp(baseR * 1.24f, 32.0f, 88.0f);
    const float adsR  = std::clamp(baseR * 0.94f, 22.0f, 64.0f);
    const float smR   = std::clamp(baseR * 0.72f, 20.0f, 52.0f);
    const float gap   = std::clamp(smR * 0.24f, 6.0f, 16.0f);
    const float marginX = std::clamp(w * 0.030f, 14.0f, 52.0f);
    const float marginBot = std::clamp(h * 0.038f, 14.0f, 44.0f);

    m_layout.stickRadiusPx = std::clamp(shortEdge * 0.140f * bs, 44.0f, 148.0f);
    m_layout.stickHomeNormX = std::clamp((marginX + m_layout.stickRadiusPx * 1.05f) / w, 0.10f, 0.24f);
    m_layout.stickHomeNormY = std::clamp((h - marginBot - m_layout.stickRadiusPx * (portrait ? 1.35f : 0.96f)) / h, 0.60f, 0.84f);
    m_layout.stickZoneMaxNormX = portrait ? 0.45f : 0.40f;
    m_layout.stickZoneMinNormY = portrait ? 0.45f : 0.26f;

    auto setCircle = [&](TouchButtonId id, float cx, float cy, float r) {
        auto& z = m_layout.zones[static_cast<size_t>(id)];
        z.id = id;
        z.visible = true;
        z.isCircle = true;
        z.cx = cx;
        z.cy = cy;
        z.radius = r;
        z.halfW = r;
        z.halfH = r;
    };
    auto setPill = [&](TouchButtonId id, float cx, float cy, float halfW, float halfH) {
        auto& z = m_layout.zones[static_cast<size_t>(id)];
        z.id = id;
        z.visible = true;
        z.isCircle = false;
        z.cx = cx;
        z.cy = cy;
        z.radius = std::max(halfW, halfH);
        z.halfW = halfW;
        z.halfH = halfH;
    };

    const float pillH = std::clamp(shortEdge * 0.028f * bs, 14.0f, 30.0f);
    const float pillW = std::clamp(shortEdge * (portrait ? 0.068f : 0.058f) * bs, 24.0f, 66.0f);
    const float topY = portrait ? 96.0f : std::clamp(12.0f + pillH, 24.0f, 48.0f);
    const float pillGap = std::clamp(shortEdge * 0.012f, 6.0f, 14.0f);

    const float swapHalfW = std::clamp(pillW * 1.24f, 30.0f, 82.0f);
    const float swapCenterY = h - marginBot - pillH;
    const float fireX = w - marginX - std::max(fireR + smR * 0.72f, swapHalfW * 1.35f);
    const float fireY = swapCenterY - pillH - gap - fireR - (portrait ? 26.0f : 4.0f);
    setCircle(TouchButtonId::Fire, fireX, fireY, fireR);

    // Non-overlapping geometric spacing around primary Fire trigger
    const float dFireAds = fireR + adsR + gap;
    const float dFireSm  = fireR + smR + gap;
    const float dAdsSm   = adsR + smR + gap;
    const float dSmSm    = smR * 2.0f + gap;

    const float adsX    = fireX - dFireAds * 0.984f;
    const float adsY    = fireY - dFireAds * 0.180f;
    const float jumpX   = fireX + dFireSm * 0.38f;
    const float jumpY   = fireY - dFireSm * 0.96f;
    const float reloadX = fireX - dFireSm * 0.52f;
    const float reloadY = fireY - dFireSm * 1.00f;
    const float crouchX = fireX - dFireSm * 0.92f;
    const float crouchY = fireY + dFireSm * 0.70f;

    setCircle(TouchButtonId::Ads,    adsX,    adsY,    adsR);
    setCircle(TouchButtonId::Jump,   jumpX,   jumpY,   smR * 1.02f);
    setCircle(TouchButtonId::Reload, reloadX, reloadY, smR * 0.96f);
    setCircle(TouchButtonId::Crouch, crouchX, crouchY, smR);

    if (portrait) {
        setCircle(TouchButtonId::Grenade, adsX - (adsR + smR * 0.92f + gap), crouchY - smR * 0.18f, smR * 0.92f);
        setCircle(TouchButtonId::Ability, adsX - smR * 1.35f, reloadY - smR * 2.25f, smR * 0.88f);
        setCircle(TouchButtonId::Zoom,    reloadX + smR * 1.15f, reloadY - smR * 2.35f, smR * 0.84f);
    } else {
        setCircle(TouchButtonId::Ability, adsX - dAdsSm * 0.96f, adsY - dAdsSm * 0.16f, smR * 0.92f);
        setCircle(TouchButtonId::Grenade, crouchX - dSmSm * 1.02f, crouchY - smR * 0.10f, smR * 0.94f);
        setCircle(TouchButtonId::Zoom,    adsX - dAdsSm * 0.45f, reloadY - smR * 0.25f, smR * 0.85f);
    }
    setCircle(TouchButtonId::Plate,    marginX + smR * 0.9f, fireY - m_layout.stickRadiusPx * 1.48f, smR * 0.90f);
    setCircle(TouchButtonId::Interact,
        portrait ? (w * 0.40f) : (w * 0.50f),
        portrait ? (adsY - adsR * 1.90f) : (fireY - fireR * 1.05f),
        smR * 0.95f);

    // Top-right tactical utility pills (Menu/Pause, Armory, 1P/3P, Scoreboard)
    // In narrow portrait mode, tuck neatly below the top-center clock bar so zero overlap occurs.

    if (portrait && w < 480.0f) {
        const float stepX = pillW * 2.0f + pillGap;
        const float stepY = pillH * 2.0f + 6.0f;
        setPill(TouchButtonId::Pause,       w - marginX - pillW,         topY,         pillW, pillH);
        setPill(TouchButtonId::Armory,      w - marginX - pillW - stepX, topY,         pillW, pillH);
        setPill(TouchButtonId::Perspective, w - marginX - pillW,         topY + stepY, pillW, pillH);
        setPill(TouchButtonId::Scoreboard,  w - marginX - pillW - stepX, topY + stepY, pillW, pillH);
    } else {
        const float stepX = pillW * 2.0f + pillGap;
        setPill(TouchButtonId::Pause,       w - marginX - pillW,              topY, pillW, pillH);
        setPill(TouchButtonId::Armory,      w - marginX - pillW - stepX,      topY, pillW, pillH);
        setPill(TouchButtonId::Perspective, w - marginX - pillW - stepX * 2.0f, topY, pillW * 0.85f, pillH);
        setPill(TouchButtonId::Scoreboard,  w - marginX - pillW - stepX * 2.88f, topY, pillW * 0.85f, pillH);
    }

    // Weapon swap pill placed reliably near bottom-right corner below Fire
    setPill(TouchButtonId::CycleWeapon,
        std::min(w - marginX - swapHalfW, fireX + fireR * 0.15f),
        swapCenterY,
        swapHalfW,
        pillH);
}

MobileSensorAndTouch::TrackedFinger* MobileSensorAndTouch::FindFinger(SDL_FingerID id) {
    for (auto& f : m_fingers) {
        if (f.active && f.id == id) {
            return &f;
        }
    }
    return nullptr;
}

MobileSensorAndTouch::TrackedFinger* MobileSensorAndTouch::AllocFinger(SDL_FingerID id) {
    if (auto* existing = FindFinger(id)) {
        return existing;
    }
    for (auto& f : m_fingers) {
        if (!f.active) {
            f = TrackedFinger{};
            f.active = true;
            f.id = id;
            return &f;
        }
    }
    return nullptr;
}

void MobileSensorAndTouch::ReleaseFinger(TrackedFinger& tf) {
    if (!tf.active) {
        return;
    }
    if (tf.role == FingerRole::MoveStick) {
        m_touch.moveStickActive = false;
        m_touch.moveX = 0.0f;
        m_touch.moveY = 0.0f;
        m_touch.sprintHeld = false;
        m_touch.moveOriginX = m_layout.stickHomeNormX;
        m_touch.moveOriginY = m_layout.stickHomeNormY;
        m_touch.moveCurrentX = m_layout.stickHomeNormX;
        m_touch.moveCurrentY = m_layout.stickHomeNormY;
    } else if (tf.role == FingerRole::Button) {
        ApplyButtonState(tf.button, false);
    }
    tf.active = false;
    tf.role = FingerRole::None;
}

bool MobileSensorAndTouch::HitTestButton(float px, float py, TouchButtonId& outId) const {
    for (size_t i = 0; i < m_layout.zones.size(); ++i) {
        const auto& z = m_layout.zones[i];
        if (!z.visible) {
            continue;
        }
        if (z.isCircle) {
            const float dx = px - z.cx;
            const float dy = py - z.cy;
            const float hitR = z.radius * 1.12f;
            if ((dx * dx + dy * dy) <= (hitR * hitR)) {
                outId = z.id;
                return true;
            }
        } else {
            if (std::abs(px - z.cx) <= z.halfW * 1.10f &&
                std::abs(py - z.cy) <= z.halfH * 1.25f) {
                outId = z.id;
                return true;
            }
        }
    }
    return false;
}

void MobileSensorAndTouch::ApplyButtonState(TouchButtonId id, bool down) {
    auto& zone = m_layout.zones[static_cast<size_t>(id)];
    zone.pressed = down;

    switch (id) {
    case TouchButtonId::Fire:
        if (down && !m_touch.fireHeld) {
            m_touch.firePressed = true;
        }
        m_touch.fireHeld = down;
        break;
    case TouchButtonId::Ads:
        if (m_adsToggleMode) {
            if (down) {
                m_touch.adsHeld = !m_touch.adsHeld;
            }
        } else {
            m_touch.adsHeld = down;
        }
        break;
    case TouchButtonId::Jump:
        if (down && !m_touch.jumpHeld) {
            m_touch.jumpPressed = true;
        }
        m_touch.jumpHeld = down;
        break;
    case TouchButtonId::Crouch:
        if (down) {
            m_touch.crouchToggled = !m_touch.crouchToggled;
        }
        break;
    case TouchButtonId::Reload:
        if (down) {
            m_touch.reloadPressed = true;
        }
        break;
    case TouchButtonId::Grenade:
        if (down && !m_touch.throwGrenadeHeld) {
            m_touch.throwGrenadePressed = true;
        }
        m_touch.throwGrenadeHeld = down;
        break;
    case TouchButtonId::CycleWeapon:
        if (down) {
            m_touch.weaponCycleDelta = 1;
        }
        break;
    case TouchButtonId::Perspective:
        if (down) {
            m_touch.switchPerspectivePressed = true;
        }
        break;
    case TouchButtonId::Ability:
        if (down) {
            m_touch.abilityPressed = true;
        }
        break;
    case TouchButtonId::Plate:
        if (down) {
            m_touch.useEquipmentPressed = true;
        }
        break;
    case TouchButtonId::Interact:
        if (down && !m_touch.interactHeld) {
            m_touch.interactPressed = true;
        }
        m_touch.interactHeld = down;
        break;
    case TouchButtonId::Zoom:
        if (down) {
            m_touch.zoomPressed = true;
        }
        break;
    case TouchButtonId::Pause:
        if (down) {
            m_touch.pausePressed = true;
        }
        break;
    case TouchButtonId::Armory:
        if (down) {
            m_touch.armoryPressed = true;
        }
        break;
    case TouchButtonId::Scoreboard:
        if (down) {
            m_touch.scoreboardToggled = !m_touch.scoreboardToggled;
        }
        break;
    case TouchButtonId::Count:
        break;
    }
}

void MobileSensorAndTouch::ProcessEvent(const SDL_Event& event) {
    if (event.type == SDL_EVENT_SENSOR_UPDATE) {
        if (m_gyroSensor && event.sensor.which == m_gyroSensorId) {
            m_lastSensorGyro[0] = event.sensor.data[0];
            m_lastSensorGyro[1] = event.sensor.data[1];
            m_lastSensorGyro[2] = event.sensor.data[2];
            m_hasSensorSample = true;
        }
        return;
    }

    if (event.type == SDL_EVENT_FINGER_DOWN) {
        m_hasTouchCapability = true;
        if (m_touchOverride != 0 && !m_touch.enabled) {
            m_touch.enabled = true;
        }
    }

    if (!m_touch.enabled) {
        return;
    }

    const float viewW = std::max(320.0f, m_layout.viewW);
    const float viewH = std::max(240.0f, m_layout.viewH);
    const float stickR = std::max(32.0f, m_layout.stickRadiusPx);

    switch (event.type) {
    case SDL_EVENT_FINGER_DOWN: {
        const float nx = std::clamp(event.tfinger.x, 0.0f, 1.0f);
        const float ny = std::clamp(event.tfinger.y, 0.0f, 1.0f);
        const float px = nx * viewW;
        const float py = ny * viewH;

        TrackedFinger* tf = AllocFinger(event.tfinger.fingerID);
        if (!tf) {
            break;
        }
        tf->startX = nx;
        tf->startY = ny;
        tf->lastX = nx;
        tf->lastY = ny;

        TouchButtonId hitBtn = TouchButtonId::Fire;
        if (HitTestButton(px, py, hitBtn)) {
            tf->role = FingerRole::Button;
            tf->button = hitBtn;
            ApplyButtonState(hitBtn, true);
        } else if (nx < m_layout.stickZoneMaxNormX && ny >= m_layout.stickZoneMinNormY && !m_touch.moveStickActive) {
            tf->role = FingerRole::MoveStick;
            const float clampMinX = (stickR + 12.0f) / viewW;
            const float clampMaxX = m_layout.stickZoneMaxNormX - 0.04f;
            const float clampMinY = (m_layout.stickZoneMinNormY * viewH + stickR * 0.4f) / viewH;
            const float clampMaxY = (viewH - stickR - 12.0f) / viewH;
            m_touch.moveStickActive = true;
            m_touch.moveOriginX = std::clamp(nx, clampMinX, std::max(clampMinX, clampMaxX));
            m_touch.moveOriginY = std::clamp(ny, clampMinY, std::max(clampMinY, clampMaxY));
            m_touch.moveCurrentX = nx;
            m_touch.moveCurrentY = ny;
            m_touch.moveX = 0.0f;
            m_touch.moveY = 0.0f;
            m_touch.sprintHeld = false;
        } else {
            tf->role = FingerRole::LookSwipe;
        }
        break;
    }
    case SDL_EVENT_FINGER_MOTION: {
        TrackedFinger* tf = FindFinger(event.tfinger.fingerID);
        if (!tf) {
            break;
        }
        const float nx = std::clamp(event.tfinger.x, 0.0f, 1.0f);
        const float ny = std::clamp(event.tfinger.y, 0.0f, 1.0f);
        const float dxNorm = (event.tfinger.dx != 0.0f) ? event.tfinger.dx : (nx - tf->lastX);
        const float dyNorm = (event.tfinger.dy != 0.0f) ? event.tfinger.dy : (ny - tf->lastY);
        tf->lastX = nx;
        tf->lastY = ny;

        if (tf->role == FingerRole::MoveStick) {
            const float dxPx = (nx - m_touch.moveOriginX) * viewW;
            const float dyPx = (ny - m_touch.moveOriginY) * viewH;
            const float distPx = std::hypot(dxPx, dyPx);
            const float clampedDist = std::min(distPx, stickR);
            const float angle = (distPx > 1e-4f) ? std::atan2(dyPx, dxPx) : 0.0f;
            m_touch.moveCurrentX = m_touch.moveOriginX + (std::cos(angle) * clampedDist) / viewW;
            m_touch.moveCurrentY = m_touch.moveOriginY + (std::sin(angle) * clampedDist) / viewH;

            float sx = std::clamp(dxPx / stickR, -1.0f, 1.0f);
            float sy = std::clamp(-dyPx / stickR, -1.0f, 1.0f);
            const float mag = std::hypot(sx, sy);
            if (mag < 0.12f) {
                sx = 0.0f;
                sy = 0.0f;
            } else if (mag > 1.0f) {
                sx /= mag;
                sy /= mag;
            }
            m_touch.moveX = sx;
            m_touch.moveY = sy;
            m_touch.sprintHeld = (mag > 0.85f && sy > 0.45f);
        } else if (tf->role == FingerRole::LookSwipe ||
                   (tf->role == FingerRole::Button && (tf->button == TouchButtonId::Fire || tf->button == TouchButtonId::Ads))) {
            // Dragging the primary Fire or ADS thumb also aims smoothly like native mobile shooters
            const float aspect = viewW / viewH;
            const float yawScaleDeg = (m_layout.isPortrait ? 180.0f : 230.0f);
            const float pitchScaleDeg = yawScaleDeg / std::max(0.6f, std::min(aspect, 2.2f));
            m_touch.lookDeltaYawDeg += std::clamp(dxNorm * yawScaleDeg, -55.0f, 55.0f);
            m_touch.lookDeltaPitchDeg += std::clamp(-dyNorm * pitchScaleDeg, -45.0f, 45.0f);
        }
        break;
    }
    case SDL_EVENT_FINGER_UP:
    case SDL_EVENT_FINGER_CANCELED:
        if (TrackedFinger* tf = FindFinger(event.tfinger.fingerID)) {
            ReleaseFinger(*tf);
        }
        break;
    default:
        break;
    }
}

void MobileSensorAndTouch::SampleGyroDelta(
    float dt,
    SDL_DisplayOrientation orientation,
    bool gyroEnabled,
    bool gyroAdsOnly,
    bool isAdsHeld,
    float& outYawDeg,
    float& outPitchDeg) {
    outYawDeg = 0.0f;
    outPitchDeg = 0.0f;

    const bool hasExtSeen = s_extGyroSeen.load(std::memory_order_relaxed);
    if (hasExtSeen) {
        m_externalGyroActive = true;
    }

    const int extYawMicro = s_extGyroYawMicroDeg.exchange(0, std::memory_order_relaxed);
    const int extPitchMicro = s_extGyroPitchMicroDeg.exchange(0, std::memory_order_relaxed);

    if (!gyroEnabled || (gyroAdsOnly && !isAdsHeld)) {
        return;
    }

    if (extYawMicro != 0 || extPitchMicro != 0) {
        outYawDeg += static_cast<float>(extYawMicro) * 0.001f;
        outPitchDeg += static_cast<float>(extPitchMicro) * 0.001f;
    }

    if (!m_gyroSensor || dt <= 0.0f) {
        return;
    }

    float data[3]{0.0f, 0.0f, 0.0f};
    bool ok = SDL_GetSensorData(m_gyroSensor, data, 3);
    if (!ok && m_hasSensorSample) {
        data[0] = m_lastSensorGyro[0];
        data[1] = m_lastSensorGyro[1];
        data[2] = m_lastSensorGyro[2];
        ok = true;
    }
    if (!ok) {
        return;
    }

    constexpr float kDeadzoneRadSec = 0.014f;
    auto filterAxis = [](float v) {
        return (std::abs(v) < kDeadzoneRadSec) ? 0.0f : v;
    };
    const float gx = filterAxis(data[0]);
    const float gy = filterAxis(data[1]);
    constexpr float kRadToDeg = 57.2957795f;

    SDL_DisplayOrientation effOrient = orientation;
    if (effOrient == SDL_ORIENTATION_UNKNOWN) {
        effOrient = m_layout.isPortrait ? SDL_ORIENTATION_PORTRAIT : SDL_ORIENTATION_LANDSCAPE;
    }

    switch (effOrient) {
    case SDL_ORIENTATION_LANDSCAPE_FLIPPED:
        outYawDeg += gx * kRadToDeg * dt;
        outPitchDeg += gy * kRadToDeg * dt;
        break;
    case SDL_ORIENTATION_PORTRAIT:
        outYawDeg += -gy * kRadToDeg * dt;
        outPitchDeg += gx * kRadToDeg * dt;
        break;
    case SDL_ORIENTATION_PORTRAIT_FLIPPED:
        outYawDeg += gy * kRadToDeg * dt;
        outPitchDeg += -gx * kRadToDeg * dt;
        break;
    case SDL_ORIENTATION_LANDSCAPE:
    default:
        outYawDeg += -gx * kRadToDeg * dt;
        outPitchDeg += -gy * kRadToDeg * dt;
        break;
    }
}

void MobileSensorAndTouch::ConsumeTouchLookDelta(float& outYawDeg, float& outPitchDeg) {
    outYawDeg = m_touch.lookDeltaYawDeg;
    outPitchDeg = m_touch.lookDeltaPitchDeg;
    m_touch.lookDeltaYawDeg = 0.0f;
    m_touch.lookDeltaPitchDeg = 0.0f;
}

bool MobileSensorAndTouch::ConsumePausePressed() {
    const bool v = m_touch.pausePressed;
    m_touch.pausePressed = false;
    return v;
}

bool MobileSensorAndTouch::ConsumeArmoryPressed() {
    const bool v = m_touch.armoryPressed;
    m_touch.armoryPressed = false;
    return v;
}

void MobileSensorAndTouch::ClearOneShotTouchButtons() {
    m_touch.firePressed = false;
    m_touch.jumpPressed = false;
    m_touch.reloadPressed = false;
    m_touch.throwGrenadePressed = false;
    m_touch.switchPerspectivePressed = false;
    m_touch.abilityPressed = false;
    m_touch.useEquipmentPressed = false;
    m_touch.interactPressed = false;
    m_touch.zoomPressed = false;
    m_touch.weaponCycleDelta = 0;
}

void MobileSensorAndTouch::ClearHeldTouchStates() {
    for (auto& tf : m_fingers) {
        tf.active = false;
        tf.role = FingerRole::None;
    }
    for (auto& z : m_layout.zones) {
        z.pressed = false;
    }
    m_touch.moveStickActive = false;
    m_touch.moveX = 0.0f;
    m_touch.moveY = 0.0f;
    m_touch.moveOriginX = m_layout.stickHomeNormX;
    m_touch.moveOriginY = m_layout.stickHomeNormY;
    m_touch.moveCurrentX = m_layout.stickHomeNormX;
    m_touch.moveCurrentY = m_layout.stickHomeNormY;
    m_touch.lookDeltaYawDeg = 0.0f;
    m_touch.lookDeltaPitchDeg = 0.0f;
    m_touch.sprintHeld = false;
    m_touch.fireHeld = false;
    m_touch.adsHeld = false;
    m_touch.jumpHeld = false;
    m_touch.throwGrenadeHeld = false;
    m_touch.interactHeld = false;
    m_touch.scoreboardToggled = false;
    m_touch.pausePressed = false;
    m_touch.armoryPressed = false;
    ClearOneShotTouchButtons();
}

} // namespace engine::input
