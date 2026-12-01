#include "gameplay/combat/CombatSystem.hpp"

#include <algorithm>

namespace gameplay::combat {

void CombatSystem::Clear() {
    m_hitboxes.clear();
    m_killFeed.clear();
}

void CombatSystem::RegisterHitbox(uint64_t userDataKey, uint32_t actorId, HitZone zone) {
    m_hitboxes[userDataKey] = HitboxRef{actorId, zone};
}

bool CombatSystem::LookupHitbox(uint64_t userDataKey, HitboxRef& outRef) const {
    const auto it = m_hitboxes.find(userDataKey);
    if (it == m_hitboxes.end()) {
        return false;
    }
    outRef = it->second;
    return true;
}

DamageOutcome CombatSystem::ApplyDamage(
    HealthArmorState& target,
    uint32_t attackerId,
    uint8_t attackerTeam,
    const std::string& attackerName,
    const std::string& weaponName,
    float rawDamage,
    HitZone zone,
    const glm::vec3& attackerPos,
    bool friendlyFire,
    bool allowDowned,
    float bleedOutSec) {
    DamageOutcome out;
    out.zone = zone;

    if (!target.alive || rawDamage <= 0.0f || target.spawnProtectionTimer > 0.0f) {
        return out;
    }
    if (!friendlyFire && attackerId != target.actorId && attackerTeam == target.teamId && attackerTeam != 255) {
        return out;
    }

    // Armor absorption scales cleanly by armor tier and whether the actor wears a tactical helmet.
    float absorbed = 0.0f;
    const float prevArmor = target.armor;
    if (target.armor > 0.0f) {
        float torsoRatio = 0.45f;
        float headRatio = 0.25f;
        switch (target.armorTier) {
        case ArmorTier::None:
            torsoRatio = 0.0f;
            headRatio = 0.0f;
            break;
        case ArmorTier::LightKevlar:
            torsoRatio = 0.45f;
            headRatio = 0.25f;
            break;
        case ArmorTier::TacticalHelmet:
            torsoRatio = 0.55f;
            headRatio = 0.50f;
            break;
        case ArmorTier::HeavyJuggernaut:
            torsoRatio = 0.65f;
            headRatio = 0.55f;
            break;
        }
        const float absorbRatio = (zone == HitZone::Head) ? headRatio : torsoRatio;
        absorbed = std::min(target.armor, rawDamage * absorbRatio);
        target.armor -= absorbed;
        if (prevArmor > 0.0f && target.armor <= 0.01f) {
            target.armor = 0.0f;
            out.armorBroken = true;
        }
    }

    const float hpDmg = std::max(0.0f, rawDamage - absorbed);
    target.health = std::max(0.0f, target.health - hpDmg);
    target.lastAttackerId = attackerId;
    target.lastDamageOrigin = attackerPos;
    target.recentDamageIndicatorTimer = 1.2f;
    if (attackerId != target.actorId) {
        ApplySuppression(target, 0.42f, 1.8f);
    }

    out.applied = true;
    out.finalArmorDamage = absorbed;
    out.finalHealthDamage = hpDmg;

    // Already-downed actors bleed out faster instead of taking normal health damage.
    if (target.downed) {
        target.downedDamageCarry += hpDmg;
        target.bleedOutRemainingSec = std::max(0.0f,
            target.bleedOutRemainingSec - hpDmg * 0.14f);
        return out;
    }

    if (target.health <= 0.0f) {
        if (allowDowned) {
            KnockDown(target, bleedOutSec);
            out.downed = true;
            return out;
        }
        target.alive = false;
        out.killed = true;

        KillFeedEntry entry;
        entry.killerId = attackerId;
        entry.killerTeam = attackerTeam;
        entry.killerName = attackerName;
        entry.victimId = target.actorId;
        entry.victimTeam = target.teamId;
        entry.victimName = target.displayName;
        entry.weaponName = weaponName;
        entry.headshot = (zone == HitZone::Head);
        entry.ageSeconds = 0.0f;

        m_killFeed.insert(m_killFeed.begin(), std::move(entry));
        if (m_killFeed.size() > kMaxKillFeedEntries) {
            m_killFeed.resize(kMaxKillFeedEntries);
        }
    }

    return out;
}

void CombatSystem::KnockDown(HealthArmorState& target, float bleedOutSec) {
    if (!target.alive || target.downed) {
        return;
    }
    target.downed = true;
    target.alive = true; // still a living, revivable actor
    target.health = 0.0f;
    target.armor = 0.0f;
    target.bleedOutRemainingSec = std::max(2.0f, bleedOutSec);
    target.reviveProgress = 0.0f;
    target.downedDamageCarry = 0.0f;
}

bool CombatSystem::AdvanceRevive(HealthArmorState& target, float dt, float revivePerSec) {
    if (!target.alive || !target.downed) {
        return false;
    }
    target.reviveProgress = std::clamp(target.reviveProgress + revivePerSec * dt, 0.0f, 1.0f);
    if (target.reviveProgress >= 1.0f) {
        target.downed = false;
        target.reviveProgress = 0.0f;
        target.health = std::clamp(target.maxHealth * 0.45f, std::min(25.0f, target.maxHealth), target.maxHealth);
        target.bleedOutRemainingSec = 0.0f;
        target.downedDamageCarry = 0.0f;
        target.spawnProtectionTimer = 1.2f;
        return true;
    }
    return false;
}

bool CombatSystem::TickBleedOut(HealthArmorState& target, float dt) {
    if (!target.alive || !target.downed) {
        return false;
    }
    target.bleedOutRemainingSec = std::max(0.0f, target.bleedOutRemainingSec - dt);
    return target.bleedOutRemainingSec <= 0.0f;
}

void CombatSystem::ApplySuppression(HealthArmorState& target, float strength, float durationSec) {
    target.suppressionStrength = std::clamp(
        std::max(target.suppressionStrength, strength), 0.0f, 1.0f);
    target.suppressionTimer = std::max(target.suppressionTimer, durationSec);
}

float CombatSystem::SuppressionAccuracyMultiplier(const HealthArmorState& target) {
    if (target.suppressionTimer <= 0.0f) {
        return 1.0f;
    }
    // Up to +160% spread at full suppression, recovering linearly with the timer.
    const float envelope = std::clamp(target.suppressionTimer / 1.8f, 0.0f, 1.0f);
    return 1.0f + 1.6f * target.suppressionStrength * envelope;
}

float CombatSystem::SuppressionIntensity(const HealthArmorState& target) {
    if (target.suppressionTimer <= 0.0f) {
        return 0.0f;
    }
    return std::clamp(target.suppressionStrength * std::clamp(target.suppressionTimer / 1.8f, 0.0f, 1.0f), 0.0f, 1.0f);
}

float CombatSystem::FinisherDamageMultiplier(bool behindTarget, bool targetSuppressed) {
    float mult = 1.0f;
    if (behindTarget) mult += 2.5f;
    if (targetSuppressed) mult += 0.75f;
    return mult;
}

void CombatSystem::EquipArmor(HealthArmorState& target, ArmorTier tier) {
    target.armorTier = tier;
    switch (tier) {
    case ArmorTier::None:
        target.maxArmor = 0.0f;
        target.armor = 0.0f;
        break;
    case ArmorTier::LightKevlar:
        target.maxArmor = 50.0f;
        target.armor = 50.0f;
        break;
    case ArmorTier::TacticalHelmet:
        target.maxArmor = 100.0f;
        target.armor = 100.0f;
        break;
    case ArmorTier::HeavyJuggernaut:
        target.maxArmor = 150.0f;
        target.armor = 150.0f;
        break;
    }
}

const char* CombatSystem::ArmorTierName(ArmorTier tier) {
    switch (tier) {
    case ArmorTier::None: return "Unarmored";
    case ArmorTier::LightKevlar: return "Light Kevlar";
    case ArmorTier::TacticalHelmet: return "Vest + Helmet";
    case ArmorTier::HeavyJuggernaut: return "Juggernaut Suit";
    }
    return "Armor";
}

void CombatSystem::UpdateTimers(float dt) {
    for (auto it = m_killFeed.begin(); it != m_killFeed.end();) {
        it->ageSeconds += dt;
        if (it->ageSeconds > 7.0f) {
            it = m_killFeed.erase(it);
        } else {
            ++it;
        }
    }
}

} // namespace gameplay::combat
