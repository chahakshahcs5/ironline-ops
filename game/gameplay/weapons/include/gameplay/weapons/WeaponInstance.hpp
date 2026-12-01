#pragma once

#include "gameplay/weapons/WeaponConfig.hpp"
#include <cstdint>
#include <glm/glm.hpp>
#include <vector>

namespace gameplay::weapons {

enum class WeaponActionState : uint8_t {
    Ready = 0,
    Equipping,
    Reloading
};

struct ShotRay {
    glm::vec3 origin{0.0f};
    glm::vec3 direction{0.0f, 0.0f, -1.0f};
};

struct WeaponStepResult {
    bool firedThisTick = false;
    bool startedReload = false;
    bool finishedReload = false;
    float recoilPitchKickDeg = 0.0f;
    float recoilYawKickDeg = 0.0f;
    std::vector<ShotRay> rays;
};

/// Deterministic, data-driven weapon state machine for magazine, reload, spread, and fire cadence.
class WeaponInstance {
public:
    void Initialize(const WeaponDefinition& def);

    void StartEquip();
    void StartReload();
    void RefillMag() {
        m_ammoInMag = m_def.magazineSize;
        m_reserveAmmo = m_def.reserveAmmoMax;
    }
    void SetAmmo(uint32_t inMag, uint32_t reserve) {
        m_ammoInMag = std::min(inMag, m_def.magazineSize);
        m_reserveAmmo = std::min(reserve, m_def.reserveAmmoMax);
    }
    void AddAmmoInMag(uint32_t delta) {
        m_ammoInMag = std::min(m_ammoInMag + delta, m_def.magazineSize);
    }
    void RefillReserve() {
        if (m_reserveAmmo < m_def.reserveAmmoMax) {
            m_reserveAmmo = m_def.reserveAmmoMax;
        }
    }

    WeaponStepResult Step(
        bool fireHeld,
        bool firePressed,
        bool reloadPressed,
        bool isAds,
        float ownerPlanarSpeed,
        const glm::vec3& muzzleOrigin,
        const glm::vec3& aimForward,
        uint32_t deterministicSeed,
        float fixedDt,
        float accuracyMultiplier = 1.0f, // >1 = wider spread (suppression), <1 = tighter
        float reloadSpeedMultiplier = 1.0f); // >1 = faster reload via Flow/Overdrive

    [[nodiscard]] const WeaponDefinition& Def() const { return m_def; }
    [[nodiscard]] FireMode ActiveFireMode() const { return m_activeFireMode; }
    [[nodiscard]] bool CanCycleFireMode() const;
    FireMode CycleFireMode();
    [[nodiscard]] WeaponActionState State() const { return m_state; }
    [[nodiscard]] uint32_t AmmoInMag() const { return m_ammoInMag; }
    [[nodiscard]] uint32_t ReserveAmmo() const { return m_reserveAmmo; }
    [[nodiscard]] bool IsReloading() const { return m_state == WeaponActionState::Reloading; }
    [[nodiscard]] float ReloadProgress() const;

private:
    glm::vec3 PerturbDirection(
        const glm::vec3& forward,
        float spreadDeg,
        uint32_t seed) const;

    WeaponDefinition m_def{};
    FireMode m_activeFireMode = FireMode::Auto;
    WeaponActionState m_state = WeaponActionState::Ready;
    uint32_t m_ammoInMag = 0;
    uint32_t m_reserveAmmo = 0;
    float m_cooldownTimer = 0.0f;
    float m_actionTimer = 0.0f;
    uint32_t m_burstRemaining = 0;
    uint32_t m_shotCounter = 0;
};

} // namespace gameplay::weapons
