#pragma once

#include "gameplay/combat/CombatTypes.hpp"
#include <cstdint>
#include <unordered_map>
#include <vector>

namespace gameplay::combat {

struct HitboxRef {
    uint32_t actorId = 0;
    HitZone zone = HitZone::Torso;
};

/// Authoritative combat resolver handling armor absorption, hitzone multipliers,
/// kill credits, and the rolling kill feed.
class CombatSystem {
public:
    static constexpr size_t kMaxKillFeedEntries = 6;

    void Clear();
    void RegisterHitbox(uint64_t userDataKey, uint32_t actorId, HitZone zone);
    [[nodiscard]] bool LookupHitbox(uint64_t userDataKey, HitboxRef& outRef) const;

    DamageOutcome ApplyDamage(
        HealthArmorState& target,
        uint32_t attackerId,
        uint8_t attackerTeam,
        const std::string& attackerName,
        const std::string& weaponName,
        float rawDamage,
        HitZone zone,
        const glm::vec3& attackerPos,
        bool friendlyFire = false,
        bool allowDowned = false,
        float bleedOutSec = 12.0f);

    // ---- Revive / suppression mechanics ----
    /// Knocks a target into the downed state instead of killing them outright.
    static void KnockDown(HealthArmorState& target, float bleedOutSec);
    /// Advance a revive on a downed target. Returns true when the target is back up.
    static bool AdvanceRevive(HealthArmorState& target, float dt, float revivePerSec = 0.5f);
    /// Ticks bleed-out. Returns true when the target has bled out and must be killed.
    static bool TickBleedOut(HealthArmorState& target, float dt);
    /// Adds suppression; strength is 0..1 and duration refreshes the existing timer.
    static void ApplySuppression(HealthArmorState& target, float strength, float durationSec);
    /// Current accuracy multiplier from suppression (1.0 = unaffected).
    static float SuppressionAccuracyMultiplier(const HealthArmorState& target);
    /// Camera shake / visual intensity from suppression (0..1).
    static float SuppressionIntensity(const HealthArmorState& target);
    /// Close-range behind-target takedown damage bonus (1.0 = no bonus).
    static float FinisherDamageMultiplier(bool behindTarget, bool targetSuppressed);

    static void EquipArmor(HealthArmorState& target, ArmorTier tier);
    static const char* ArmorTierName(ArmorTier tier);

    void UpdateTimers(float dt);
    [[nodiscard]] const std::vector<KillFeedEntry>& KillFeed() const { return m_killFeed; }

private:
    std::unordered_map<uint64_t, HitboxRef> m_hitboxes;
    std::vector<KillFeedEntry> m_killFeed;
};

} // namespace gameplay::combat
