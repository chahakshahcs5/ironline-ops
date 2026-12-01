#include "gameplay/weapons/WeaponInstance.hpp"

#include <algorithm>
#include <cmath>
#include <glm/gtc/constants.hpp>

namespace gameplay::weapons {

namespace {
uint32_t HashU32(uint32_t x) {
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    x ^= x >> 16;
    return x;
}

float RandFloat01(uint32_t seed) {
    return static_cast<float>(HashU32(seed) & 0x00FFFFFFu) / static_cast<float>(0x01000000u);
}
} // namespace

void WeaponInstance::Initialize(const WeaponDefinition& def) {
    m_def = def;
    m_activeFireMode = def.fireMode;
    m_state = WeaponActionState::Ready;
    m_ammoInMag = def.magazineSize;
    m_reserveAmmo = def.reserveAmmoMax;
    m_cooldownTimer = 0.0f;
    m_actionTimer = 0.0f;
    m_burstRemaining = 0;
    m_shotCounter = 0;
}

void WeaponInstance::StartEquip() {
    m_state = WeaponActionState::Equipping;
    m_actionTimer = m_def.equipTimeSec;
    m_burstRemaining = 0;
}

void WeaponInstance::StartReload() {
    if (m_state == WeaponActionState::Reloading) {
        return;
    }
    if (m_ammoInMag >= m_def.magazineSize || m_reserveAmmo == 0) {
        return;
    }
    m_state = WeaponActionState::Reloading;
    m_actionTimer = m_def.reloadTimeSec;
    m_burstRemaining = 0;
}

float WeaponInstance::ReloadProgress() const {
    if (m_state != WeaponActionState::Reloading || m_def.reloadTimeSec <= 1e-4f) {
        return 0.0f;
    }
    return std::clamp(1.0f - (m_actionTimer / m_def.reloadTimeSec), 0.0f, 1.0f);
}

glm::vec3 WeaponInstance::PerturbDirection(
    const glm::vec3& forward,
    float spreadDeg,
    uint32_t seed) const {
    const glm::vec3 fwd = glm::normalize(forward);
    if (spreadDeg <= 1e-4f) {
        return fwd;
    }

    const glm::vec3 refUp = (std::abs(fwd.y) < 0.99f)
        ? glm::vec3(0.0f, 1.0f, 0.0f)
        : glm::vec3(1.0f, 0.0f, 0.0f);
    const glm::vec3 right = glm::normalize(glm::cross(fwd, refUp));
    const glm::vec3 up = glm::normalize(glm::cross(right, fwd));

    const float angle = RandFloat01(seed * 2u + 1u) * glm::two_pi<float>();
    const float radius = std::sqrt(RandFloat01(seed * 2u + 2u)) * std::tan(glm::radians(spreadDeg));

    return glm::normalize(fwd + right * (std::cos(angle) * radius) + up * (std::sin(angle) * radius));
}

bool WeaponInstance::CanCycleFireMode() const {
    return m_def.category == WeaponCategory::AssaultRifle ||
           m_def.category == WeaponCategory::SMG ||
           m_def.category == WeaponCategory::LMG;
}

FireMode WeaponInstance::CycleFireMode() {
    if (!CanCycleFireMode()) {
        return m_activeFireMode;
    }
    m_burstRemaining = 0;
    if (m_activeFireMode == FireMode::Auto) {
        m_activeFireMode = FireMode::Burst;
    } else if (m_activeFireMode == FireMode::Burst) {
        m_activeFireMode = FireMode::Semi;
    } else {
        m_activeFireMode = FireMode::Auto;
    }
    return m_activeFireMode;
}

WeaponStepResult WeaponInstance::Step(
    bool fireHeld,
    bool firePressed,
    bool reloadPressed,
    bool isAds,
    float ownerPlanarSpeed,
    const glm::vec3& muzzleOrigin,
    const glm::vec3& aimForward,
    uint32_t deterministicSeed,
    float fixedDt,
    float accuracyMultiplier,
    float reloadSpeedMultiplier) {
    WeaponStepResult result;

    if (m_cooldownTimer > 0.0f) {
        m_cooldownTimer = std::max(0.0f, m_cooldownTimer - fixedDt);
    }

    if (m_state == WeaponActionState::Equipping) {
        m_actionTimer -= fixedDt;
        if (m_actionTimer <= 0.0f) {
            m_state = WeaponActionState::Ready;
            m_actionTimer = 0.0f;
        }
        return result;
    }

    if (m_state == WeaponActionState::Reloading) {
        m_actionTimer -= fixedDt * std::clamp(reloadSpeedMultiplier, 0.5f, 2.5f);
        if (m_actionTimer <= 0.0f) {
            const uint32_t needed = m_def.magazineSize - m_ammoInMag;
            const uint32_t taken = std::min(needed, m_reserveAmmo);
            m_ammoInMag += taken;
            m_reserveAmmo -= taken;
            m_state = WeaponActionState::Ready;
            m_actionTimer = 0.0f;
            result.finishedReload = true;
        }
        return result;
    }

    if (reloadPressed && m_ammoInMag < m_def.magazineSize && m_reserveAmmo > 0) {
        StartReload();
        result.startedReload = true;
        return result;
    }

    bool wantsToFire = false;
    switch (m_activeFireMode) {
    case FireMode::Semi:
        wantsToFire = firePressed;
        break;
    case FireMode::Burst:
        if (firePressed && m_burstRemaining == 0) {
            m_burstRemaining = m_def.burstCount;
        }
        wantsToFire = m_burstRemaining > 0;
        break;
    case FireMode::Auto:
        wantsToFire = fireHeld;
        break;
    }

    if (!wantsToFire || m_cooldownTimer > 0.0f) {
        return result;
    }

    if (m_ammoInMag == 0) {
        m_burstRemaining = 0;
        if (m_reserveAmmo > 0) {
            StartReload();
            result.startedReload = true;
        }
        return result;
    }

    // Execute shot (melee weapons never consume durability/ammo)
    if (m_def.category != WeaponCategory::Melee && m_ammoInMag > 0) {
        --m_ammoInMag;
    }
    if (m_burstRemaining > 0) {
        --m_burstRemaining;
    }
    m_cooldownTimer = m_def.SecondsPerShot();
    ++m_shotCounter;

    const float baseSpread = isAds ? m_def.adsSpreadDeg : m_def.baseSpreadDeg;
    const float moveSpread = (ownerPlanarSpeed > 0.5f)
        ? m_def.moveSpreadAddDeg * std::min(1.0f, ownerPlanarSpeed / 6.0f)
        : 0.0f;
    const float totalSpread = (baseSpread + moveSpread * (isAds ? 0.35f : 1.0f)) *
        std::max(0.05f, accuracyMultiplier);

    const uint32_t pellets = std::max(1u, m_def.pelletsPerShot);
    result.rays.reserve(pellets);
    for (uint32_t p = 0; p < pellets; ++p) {
        const uint32_t raySeed = deterministicSeed ^ (m_shotCounter * 977u + p * 131u);
        result.rays.push_back(ShotRay{
            muzzleOrigin,
            PerturbDirection(aimForward, totalSpread, raySeed)
        });
    }

    const float yawRand = (RandFloat01(deterministicSeed ^ (m_shotCounter * 521u)) * 2.0f - 1.0f);
    result.firedThisTick = true;
    result.recoilPitchKickDeg = m_def.recoilPitchDeg * (isAds ? 0.8f : 1.0f);
    result.recoilYawKickDeg = yawRand * m_def.recoilYawMaxDeg * (isAds ? 0.8f : 1.0f);
    return result;
}

} // namespace gameplay::weapons
