#include "gameplay/game_modes/LocalMatchSession.hpp"
#include "engine/physics/PhysicsLayers.hpp"

#include <algorithm>

namespace gameplay::game_modes {

void LocalMatchSession::EmitActorPickupNotice(
    SimActor& actor,
    WorldPickupKind kind,
    const std::string& text,
    float durationSec) {
    actor.lastPickupNotice.timer = durationSec;
    actor.lastPickupNotice.kind = kind;
    actor.lastPickupNotice.text = text;
    ++actor.pickupNoticeSeq;
    if (IsLocalActorId(actor.actorId)) {
        m_localPickupNotice = actor.lastPickupNotice;
    }
}

bool LocalMatchSession::SetActorWeapon(uint32_t actorId, const std::string& weaponId) {
    if (!m_weaponDb || m_mode.id == "gungame") return false;
    const auto* def = m_weaponDb->Find(weaponId);
    if (!def) return false;
    SimActor* a = FindActor(actorId);
    if (!a || a->isBot) return false;

    auto modified = m_attachmentDb
        ? m_attachmentDb->ApplyToWeapon(*def, a->equippedAttachments)
        : *def;
    if (a->operatorReloadMult > 0.01f) {
        modified.reloadTimeSec /= a->operatorReloadMult;
    }
    const uint8_t targetSlot = (def->category == gameplay::weapons::WeaponCategory::Pistol)
        ? 1u
        : (def->category == gameplay::weapons::WeaponCategory::Melee ? 2u : 0u);
    a->slotWeapons[targetSlot].Initialize(modified);
    a->activeSlot = targetSlot;
    a->weapon = a->slotWeapons[targetSlot];
    a->weapon.StartEquip();
    return true;
}

void LocalMatchSession::SetLocalWeapon(const std::string& weaponId) {
    SetActorWeapon(m_localActorId, weaponId);
}

void LocalMatchSession::SwitchLoadoutSlot(SimActor& actor, uint8_t slotIndex) {
    if (slotIndex >= 3 || slotIndex == actor.activeSlot || m_mode.id == "gungame") {
        return;
    }
    actor.slotWeapons[actor.activeSlot] = actor.weapon;
    actor.activeSlot = slotIndex;
    actor.weapon = actor.slotWeapons[actor.activeSlot];
    actor.weapon.StartEquip();
}

void LocalMatchSession::ThrowQuickGrenade(SimActor& actor, float cookedElapsedSec) {
    if (!m_weaponDb) return;
    uint8_t kindIdx = std::min<uint8_t>(actor.selectedThrowable, 5);
    if (actor.throwableCounts[kindIdx] == 0) {
        for (uint8_t i = 0; i < 6; ++i) {
            if (actor.throwableCounts[i] > 0) {
                kindIdx = i;
                actor.selectedThrowable = i;
                break;
            }
        }
    }
    if (actor.throwableCounts[kindIdx] == 0) {
        return;
    }

    static constexpr const char* kThrowableIds[6] = {
        "frag_grenade", "smoke_grenade", "flash_grenade", "molotov_grenade", "flash_grenade", "smoke_grenade"
    };
    const auto* def = m_weaponDb->Find(kThrowableIds[kindIdx]);
    if (!def) def = m_weaponDb->Find("frag_grenade");
    if (!def) return;

    --actor.throwableCounts[kindIdx];
    actor.grenadesRemaining = actor.throwableCounts[0];

    const glm::vec3 eyeOrigin = actor.controller.Position() + glm::vec3(0.0f, actor.controller.CurrentEyeHeight(), 0.0f);
    const glm::vec3 fwd = actor.controller.ViewForward();

    m_audioEvents.push_back(GameplayAudioEvent{
        GameplayAudioEventType::PinPull, gameplay::weapons::WeaponCategory::Grenade,
        eyeOrigin, IsLocalActorId(actor.actorId), false, 0, actor.actorId
    });

    const auto* throwableDef = m_throwableDb ? m_throwableDb->FindByKind(kindIdx) : nullptr;
    const float baseFuse = throwableDef ? throwableDef->fuseSec
        : (kindIdx == 2 ? 1.0f : (kindIdx == 1 ? 1.15f : 2.2f));
    ExplosiveProjectile proj;
    proj.ownerActorId = actor.actorId;
    proj.ownerTeam = actor.teamId;
    proj.ownerName = actor.combat.displayName;
    proj.weaponName = throwableDef ? throwableDef->name : def->displayName;
    proj.throwableKind = static_cast<ThrowableKind>(kindIdx);
    proj.explodeOnImpact = throwableDef
        ? throwableDef->explodeOnImpact
        : (proj.throwableKind == ThrowableKind::Molotov || proj.throwableKind == ThrowableKind::Emp);
    proj.fuseRemainingSec = std::max(0.12f, baseFuse - cookedElapsedSec);
    proj.position = eyeOrigin + fwd * 0.55f;
    proj.velocity = fwd * def->projectileSpeedMps + glm::vec3(0.0f, 3.6f, 0.0f);
    proj.maxDamage = throwableDef ? throwableDef->damage : def->baseDamage;
    proj.innerRadius = throwableDef ? throwableDef->radiusMeters * 0.30f : def->damageFalloffStartMeters;
    proj.outerRadius = throwableDef ? throwableDef->radiusMeters : def->damageFalloffEndMeters;
    m_projectiles.push_back(std::move(proj));
}

void LocalMatchSession::CycleThrowableForActor(SimActor& actor) {
    actor.selectedThrowable = static_cast<uint8_t>((actor.selectedThrowable + 1) % 6);
    static constexpr const char* kNames[6] = {
        "M67 FRAG GRENADE", "M18 SMOKE GRENADE", "M84 FLASHBANG", "THERMITE INCENDIARY",
        "M84 DECOY GRENADE", "M9 EMP PULSE"
    };
    const auto* tDef = m_throwableDb ? m_throwableDb->FindByKind(actor.selectedThrowable) : nullptr;
    const std::string tName = tDef ? tDef->name : kNames[actor.selectedThrowable];
    EmitActorPickupNotice(
        actor,
        WorldPickupKind::FragSatchel,
        "EQUIPPED: " + tName + " (" + std::to_string(actor.throwableCounts[actor.selectedThrowable]) + ")",
        1.4f);
}

void LocalMatchSession::CycleThrowableForLocal() {
    if (SimActor* a = FindActor(m_localActorId)) {
        CycleThrowableForActor(*a);
    }
}

bool LocalMatchSession::IsBuyAllowedForActor(uint32_t actorId) const {
    if (m_mode.id == "gungame" || m_mode.id == "one_in_chamber" || m_mode.id == "gunfight") return false;
    if (IsFiringRange()) return true;
    const SimActor* a = FindActor(actorId);
    if (m_mode.id == "infection" && a && a->isInfected) return false;
    if (m_buyPhaseRemainingSec > 0.0f) return true;
    if (!a || !a->combat.alive) return !IsRoundBasedMode();
    if (IsRoundBasedMode()) return false;
    return true;
}

bool LocalMatchSession::IsBuyAllowedForLocal() const {
    return IsBuyAllowedForActor(m_localActorId);
}

bool LocalMatchSession::TryBuyWeaponForActor(uint32_t actorId, const std::string& weaponId) {
    if (!m_weaponDb || !IsBuyAllowedForActor(actorId)) return false;
    const auto* def = m_weaponDb->Find(weaponId);
    if (!def) return false;
    SimActor* a = FindActor(actorId);
    const uint32_t effectiveCost = IsFiringRange() ? 0u : def->buyCost;
    if (!a || a->isBot || a->credits < static_cast<int32_t>(effectiveCost)) return false;

    a->credits -= static_cast<int32_t>(effectiveCost);
    auto modified = m_attachmentDb
        ? m_attachmentDb->ApplyToWeapon(*def, a->equippedAttachments)
        : *def;
    if (a->operatorReloadMult > 0.01f) {
        modified.reloadTimeSec /= a->operatorReloadMult;
    }
    const uint8_t targetSlot = (def->category == gameplay::weapons::WeaponCategory::Pistol)
        ? 1
        : (def->category == gameplay::weapons::WeaponCategory::Melee ? 2 : 0);
    a->slotWeapons[targetSlot].Initialize(modified);
    if (targetSlot == 0 && m_mode.id == "tactical_econ") {
        a->boughtPrimaryId = def->id;
    }
    a->activeSlot = targetSlot;
    a->weapon = a->slotWeapons[targetSlot];
    a->weapon.StartEquip();
    m_audioEvents.push_back(GameplayAudioEvent{
        GameplayAudioEventType::Buy, def->category, a->controller.Position(),
        IsLocalActorId(a->actorId), false, 0, a->actorId
    });
    EmitActorPickupNotice(
        *a,
        WorldPickupKind::AmmoCrate,
        "PURCHASED " + def->displayName + " (-$" + std::to_string(effectiveCost) + ")");
    return true;
}

bool LocalMatchSession::TryBuyWeapon(const std::string& weaponId) {
    return TryBuyWeaponForActor(m_localActorId, weaponId);
}

bool LocalMatchSession::TryBuyArmorForActor(uint32_t actorId, gameplay::combat::ArmorTier tier) {
    if (!IsBuyAllowedForActor(actorId)) return false;
    uint32_t cost = 400;
    if (tier == gameplay::combat::ArmorTier::TacticalHelmet) cost = 850;
    else if (tier == gameplay::combat::ArmorTier::HeavyJuggernaut) cost = 1400;
    else if (tier == gameplay::combat::ArmorTier::None) cost = 0;
    if (IsFiringRange()) cost = 0;

    SimActor* a = FindActor(actorId);
    if (!a || a->isBot || a->credits < static_cast<int32_t>(cost)) return false;
    a->credits -= static_cast<int32_t>(cost);
    gameplay::combat::CombatSystem::EquipArmor(a->combat, tier);
    m_audioEvents.push_back(GameplayAudioEvent{
        GameplayAudioEventType::Buy, gameplay::weapons::WeaponCategory::AssaultRifle,
        a->controller.Position(), IsLocalActorId(a->actorId), false, 0, a->actorId
    });
    EmitActorPickupNotice(
        *a,
        WorldPickupKind::ArmorPlate,
        std::string("EQUIPPED ") + gameplay::combat::CombatSystem::ArmorTierName(tier) + " (-$" + std::to_string(cost) + ")");
    return true;
}

bool LocalMatchSession::TryBuyArmor(gameplay::combat::ArmorTier tier) {
    return TryBuyArmorForActor(m_localActorId, tier);
}

bool LocalMatchSession::TryBuyThrowableForActor(uint32_t actorId, ThrowableKind kind) {
    if (!IsBuyAllowedForActor(actorId)) return false;
    const uint8_t idx = static_cast<uint8_t>(kind);
    if (idx >= 6) return false;
    static constexpr uint32_t kCosts[6] = {300, 300, 250, 450, 200, 400};
    static constexpr const char* kNames[6] = {"M67 Frag", "M18 Smoke", "M84 Flash", "Thermite", "M84 Decoy", "M9 EMP"};
    const auto* throwableDef = m_throwableDb ? m_throwableDb->FindByKind(idx) : nullptr;
    const uint32_t cost = IsFiringRange() ? 0u : (throwableDef ? throwableDef->buyCost : kCosts[idx]);
    const uint32_t maxCarry = throwableDef ? throwableDef->maxCarry : 3u;
    const std::string name = throwableDef ? throwableDef->name : kNames[idx];

    SimActor* a = FindActor(actorId);
    if (!a || a->isBot || a->throwableCounts[idx] >= maxCarry || a->credits < static_cast<int32_t>(cost)) {
        return false;
    }
    a->credits -= static_cast<int32_t>(cost);
    ++a->throwableCounts[idx];
    a->grenadesRemaining = a->throwableCounts[0];
    a->selectedThrowable = idx;
    m_audioEvents.push_back(GameplayAudioEvent{
        GameplayAudioEventType::Buy, gameplay::weapons::WeaponCategory::Grenade,
        a->controller.Position(), IsLocalActorId(a->actorId), false, 0, a->actorId
    });
    EmitActorPickupNotice(
        *a,
        WorldPickupKind::FragSatchel,
        std::string("PURCHASED ") + name + " (-$" + std::to_string(cost) + ")",
        1.6f);
    return true;
}

bool LocalMatchSession::TryBuyThrowable(ThrowableKind kind) {
    return TryBuyThrowableForActor(m_localActorId, kind);
}

bool LocalMatchSession::TryBuyAttachmentForActor(uint32_t actorId, const std::string& attachmentId) {
    if (!m_attachmentDb || !IsBuyAllowedForActor(actorId)) return false;
    const auto* att = m_attachmentDb->Find(attachmentId);
    if (!att) return false;
    SimActor* a = FindActor(actorId);
    const uint32_t attCost = IsFiringRange() ? 0u : att->buyCost;
    if (!a || a->isBot || a->credits < static_cast<int32_t>(attCost)) return false;

    a->credits -= static_cast<int32_t>(attCost);
    switch (att->slot) {
    case gameplay::weapons::AttachmentSlot::Optic: a->equippedAttachments.opticId = att->id; break;
    case gameplay::weapons::AttachmentSlot::Barrel: a->equippedAttachments.barrelId = att->id; break;
    case gameplay::weapons::AttachmentSlot::Magazine: a->equippedAttachments.magazineId = att->id; break;
    case gameplay::weapons::AttachmentSlot::Grip: a->equippedAttachments.gripId = att->id; break;
    case gameplay::weapons::AttachmentSlot::Laser: a->equippedAttachments.laserId = att->id; break;
    case gameplay::weapons::AttachmentSlot::Ammo: a->equippedAttachments.ammoId = att->id; break;
    }
    if (IsLocalActorId(a->actorId)) {
        m_settings.attachments = a->equippedAttachments;
    }
    if (m_weaponDb) {
        if (const auto* base = m_weaponDb->Find(a->slotWeapons[0].Def().id)) {
            auto modified = m_attachmentDb->ApplyToWeapon(*base, a->equippedAttachments);
            if (a->operatorReloadMult > 0.01f) {
                modified.reloadTimeSec /= a->operatorReloadMult;
            }
            a->slotWeapons[0].Initialize(modified);
            if (a->activeSlot == 0) {
                a->weapon = a->slotWeapons[0];
            }
        }
    }
    m_audioEvents.push_back(GameplayAudioEvent{
        GameplayAudioEventType::Buy, a->weapon.Def().category,
        a->controller.Position(), IsLocalActorId(a->actorId), false, 0, a->actorId
    });
    EmitActorPickupNotice(*a, WorldPickupKind::AmmoCrate, "EQUIPPED " + att->displayName, 1.6f);
    return true;
}

bool LocalMatchSession::TryBuyAttachment(const std::string& attachmentId) {
    return TryBuyAttachmentForActor(m_localActorId, attachmentId);
}

bool LocalMatchSession::TryBuyArmorPlateForActor(uint32_t actorId) {
    if (!IsBuyAllowedForActor(actorId)) return false;
    const int32_t kCost = IsFiringRange() ? 0 : 150;
    SimActor* a = FindActor(actorId);
    if (!a || a->isBot || a->spareArmorPlates >= 3 || a->credits < kCost) return false;
    a->credits -= kCost;
    ++a->spareArmorPlates;
    m_audioEvents.push_back(GameplayAudioEvent{
        GameplayAudioEventType::Buy, gameplay::weapons::WeaponCategory::AssaultRifle,
        a->controller.Position(), IsLocalActorId(a->actorId), false, 0, a->actorId
    });
    return true;
}

bool LocalMatchSession::TryBuyArmorPlate() {
    return TryBuyArmorPlateForActor(m_localActorId);
}

bool LocalMatchSession::TryBuyC4SatchelForActor(uint32_t actorId) {
    if (!IsBuyAllowedForActor(actorId)) return false;
    const int32_t kCost = IsFiringRange() ? 0 : 450;
    SimActor* a = FindActor(actorId);
    if (!a || a->isBot || a->c4Charges >= 2 || a->credits < kCost) return false;
    a->credits -= kCost;
    ++a->c4Charges;
    m_audioEvents.push_back(GameplayAudioEvent{
        GameplayAudioEventType::Buy, gameplay::weapons::WeaponCategory::Grenade,
        a->controller.Position(), IsLocalActorId(a->actorId), false, 0, a->actorId
    });
    EmitActorPickupNotice(*a, WorldPickupKind::FragSatchel, "PURCHASED C4 SATCHEL ([F] PLANT / DETONATE)", 1.6f);
    return true;
}

bool LocalMatchSession::TryBuyC4Satchel() {
    return TryBuyC4SatchelForActor(m_localActorId);
}

bool LocalMatchSession::TryBuyBallisticShieldForActor(uint32_t actorId) {
    if (!IsBuyAllowedForActor(actorId)) return false;
    const int32_t kCost = IsFiringRange() ? 0 : 550;
    SimActor* a = FindActor(actorId);
    if (!a || a->isBot) return false;
    if (a->hasBallisticShield && a->ballisticShieldHp >= 220.0f) return false;
    if (a->credits < kCost) return false;
    a->credits -= kCost;
    a->hasBallisticShield = true;
    a->ballisticShieldHp = 240.0f;
    m_audioEvents.push_back(GameplayAudioEvent{
        GameplayAudioEventType::Buy, gameplay::weapons::WeaponCategory::Shotgun,
        a->controller.Position(), IsLocalActorId(a->actorId), false, 0, a->actorId
    });
    EmitActorPickupNotice(*a, WorldPickupKind::ArmorPlate, "EQUIPPED BALLISTIC RIOT SHIELD (240 HP FRONT GUARD)");
    return true;
}

bool LocalMatchSession::TryBuyBallisticShield() {
    return TryBuyBallisticShieldForActor(m_localActorId);
}

bool LocalMatchSession::TryPlantC4ForActor(SimActor& a) {
    if (a.isBot || !a.combat.alive || a.c4Charges == 0) return false;
    --a.c4Charges;
    const glm::vec3 eye = a.controller.Position() + glm::vec3(0.0f, a.controller.CurrentEyeHeight(), 0.0f);
    const glm::vec3 fwd = a.controller.ViewForward();
    ExplosiveProjectile c4;
    c4.ownerActorId = a.actorId;
    c4.ownerTeam = a.teamId;
    c4.ownerName = a.combat.displayName;
    c4.weaponName = "C4 Breaching Satchel";
    c4.throwableKind = ThrowableKind::Frag;
    c4.isStickyC4 = true;
    c4.stuck = false;
    c4.fuseRemainingSec = 180.0f;
    c4.position = eye + fwd * 0.65f;
    c4.velocity = fwd * 12.0f + glm::vec3(0.0f, 1.5f, 0.0f);
    c4.maxDamage = 175.0f;
    c4.innerRadius = 2.8f;
    c4.outerRadius = 9.0f;
    m_projectiles.push_back(std::move(c4));
    EmitActorPickupNotice(a, WorldPickupKind::FragSatchel, "C4 PLANTED - PRESS [F] TO DETONATE", 1.6f);
    return true;
}

bool LocalMatchSession::TryPlantC4ForLocal() {
    SimActor* a = FindActor(m_localActorId);
    return a ? TryPlantC4ForActor(*a) : false;
}

bool LocalMatchSession::TryDetonateC4ForActor(SimActor& actor) {
    bool triggered = false;
    for (auto it = m_projectiles.begin(); it != m_projectiles.end();) {
        if (it->isStickyC4 && it->ownerActorId == actor.actorId) {
            const ExplosiveProjectile copy = *it;
            it = m_projectiles.erase(it);
            DetonateProjectile(copy);
            triggered = true;
        } else {
            ++it;
        }
    }
    return triggered;
}

bool LocalMatchSession::TryDetonateC4ForLocal() {
    SimActor* a = FindActor(m_localActorId);
    return a ? TryDetonateC4ForActor(*a) : false;
}

bool LocalMatchSession::ActivateScorestreakForActor(SimActor& actor, uint8_t slot) {
    if (slot < 1 || slot > 4) return false;
    const uint8_t idx = static_cast<uint8_t>(slot - 1);
    if (!actor.scorestreaksAvailable[idx]) return false;
    actor.scorestreaksAvailable[idx] = false;
    if (IsLocalActorId(actor.actorId)) {
        m_scorestreaks.available[idx] = false;
    }

    const glm::vec3 pos = actor.controller.Position();
    if (slot == 1) {
        actor.uavPersonalRemainingSec = 18.0f;
        if (m_mode.teamBased && actor.teamId < 2) {
            m_teamUavRemainingSec[actor.teamId] = std::max(m_teamUavRemainingSec[actor.teamId], 18.0f);
        }
        if (IsLocalActorId(actor.actorId)) {
            m_scorestreaks.uavRemainingSec = 18.0f;
        }
        EmitActorPickupNotice(actor, WorldPickupKind::Overdrive, "UAV RADAR ONLINE (18s ENEMY REVEAL)", 2.2f);
        m_bannerText = "UAV RECON ONLINE";
        m_bannerTimer = 2.2f;
        m_audioEvents.push_back(GameplayAudioEvent{
            GameplayAudioEventType::UavSweep, gameplay::weapons::WeaponCategory::AssaultRifle,
            pos, IsLocalActorId(actor.actorId), false, 0, actor.actorId
        });
    } else if (slot == 2) {
        WorldPickupState drop;
        drop.id = m_nextPickupId++;
        drop.kind = WorldPickupKind::Overdrive;
        drop.position = pos + glm::vec3(1.6f, 0.55f, 0.0f);
        drop.available = true;
        drop.oneShotDrop = true;
        m_worldPickups.push_back(drop);
        EmitActorPickupNotice(actor, WorldPickupKind::Overdrive, "SUPPLY CARE PACKAGE DROPPED NEARBY", 2.2f);
        m_audioEvents.push_back(GameplayAudioEvent{
            GameplayAudioEventType::Pickup, gameplay::weapons::WeaponCategory::AssaultRifle,
            drop.position, IsLocalActorId(actor.actorId), false, 0, actor.actorId
        });
    } else if (slot == 4) {
        m_reconDroneActive = true;
        m_reconDroneOwnerId = actor.actorId;
        m_reconDroneTeam = actor.teamId;
        m_reconDronePos = pos + glm::vec3(0.0f, 6.5f, 0.0f);
        m_reconDroneYawDeg = actor.controller.YawDeg();
        m_reconDroneRemainingSec = 22.0f;
        m_reconDroneScanAccum = 0.0f;
        m_scorestreaks.reconDroneRemainingSec = 22.0f;
        EmitActorPickupNotice(actor, WorldPickupKind::Overdrive, "RECON DRONE DEPLOYED (22s PATROL SWEEP)", 2.2f);
        m_bannerText = "RECON DRONE PATROLLING SECTOR";
        m_bannerTimer = 2.2f;
        m_audioEvents.push_back(GameplayAudioEvent{
            GameplayAudioEventType::UavSweep, gameplay::weapons::WeaponCategory::AssaultRifle,
            m_reconDronePos, IsLocalActorId(actor.actorId), false, 0, actor.actorId
        });
    } else {
        glm::vec3 strikeCenter = pos + actor.controller.PlanarForward() * 14.0f;
        for (const auto& a : m_actors) {
            if (!a->combat.alive) continue;
            if (a->actorId != actor.actorId && (a->teamId != actor.teamId || a->teamId == 255)) {
                strikeCenter = a->controller.Position();
                break;
            }
        }
        for (int k = 0; k < 4; ++k) {
            const float ox = (static_cast<float>(k) - 1.5f) * 3.2f;
            ApplyRadialBlast(
                strikeCenter + glm::vec3(ox, 0.35f, (k % 2 == 0 ? 1.4f : -1.4f)),
                2.5f, 7.5f, 130.0f,
                actor.actorId,
                actor.teamId,
                actor.combat.displayName,
                "Precision Airstrike");
        }
        EmitActorPickupNotice(actor, WorldPickupKind::FragSatchel, "PRECISION AIRSTRIKE IMPACT!", 2.4f);
    }
    return true;
}

bool LocalMatchSession::ActivateScorestreak(uint8_t slot) {
    SimActor* a = FindActor(m_localActorId);
    return a ? ActivateScorestreakForActor(*a, slot) : false;
}

void LocalMatchSession::IssueSquadOrderForActor(SimActor& actor, gameplay::ai::BotSquadOrder order) {
    if (IsLocalActorId(actor.actorId)) {
        m_activeSquadOrder = order;
    }
    glm::vec3 anchor = actor.controller.Position();
    if (order == gameplay::ai::BotSquadOrder::RushObjective) {
        if (!m_domZones.empty()) {
            anchor = m_domZones[m_hardpointIndex % m_domZones.size()].position;
        } else if (m_mode.id == "extraction") {
            anchor = (m_flags[0].carrierActorId == actor.actorId && !m_domZones.empty())
                ? m_domZones[m_hardpointIndex % m_domZones.size()].position
                : m_flags[0].worldPosition;
        } else if (m_mode.id == "ctf") {
            anchor = m_flags[actor.teamId == 0 ? 1 : 0].worldPosition;
        }
    }
    for (auto& a : m_actors) {
        if (a->isBot && a->botBrain && m_mode.teamBased && a->teamId == actor.teamId) {
            a->botBrain->SetSquadOrder(order, anchor);
        }
    }
    static constexpr const char* kOrderNames[5] = {
        "AUTONOMOUS", "FOLLOW ME", "HOLD POSITION", "RUSH OBJECTIVE", "COVER ME"
    };
    EmitActorPickupNotice(
        actor,
        WorldPickupKind::Overdrive,
        std::string("SQUAD ORDER: ") + kOrderNames[static_cast<size_t>(order)]);
}

void LocalMatchSession::IssueSquadOrder(gameplay::ai::BotSquadOrder order) {
    if (SimActor* a = FindActor(m_localActorId)) {
        IssueSquadOrderForActor(*a, order);
    }
}

bool LocalMatchSession::TryUseArmorPlateForActor(SimActor& a) {
    if (!a.combat.alive) return false;
    if (a.spareArmorPlates == 0 || a.combat.armor >= a.combat.maxArmor - 0.5f) return false;
    if (a.combat.maxArmor < 50.0f) {
        gameplay::combat::CombatSystem::EquipArmor(a.combat, gameplay::combat::ArmorTier::LightKevlar);
        a.combat.armor = 0.0f;
    }
    --a.spareArmorPlates;
    a.combat.armor = std::min(a.combat.maxArmor, a.combat.armor + 50.0f);
    m_audioEvents.push_back(GameplayAudioEvent{
        GameplayAudioEventType::Pickup, gameplay::weapons::WeaponCategory::AssaultRifle,
        a.controller.Position(), IsLocalActorId(a.actorId), false, 0, a.actorId
    });
    EmitActorPickupNotice(a, WorldPickupKind::ArmorPlate, "INSERTED BALLISTIC PLATE (+50 ARMOR)");
    return true;
}

bool LocalMatchSession::TryUseArmorPlateForLocal() {
    SimActor* a = FindActor(m_localActorId);
    return a ? TryUseArmorPlateForActor(*a) : false;
}

float LocalMatchSession::LocalFlashAlpha() const {
    if (const auto* lp = LocalPlayer()) {
        return std::clamp(lp->flashBlindTimer / 2.2f, 0.0f, 0.96f);
    }
    return 0.0f;
}

bool LocalMatchSession::SetActorAttachments(uint32_t actorId, const gameplay::weapons::EquippedAttachments& attachments) {
    SimActor* a = FindActor(actorId);
    if (!a || a->isBot) return false;
    a->equippedAttachments = attachments;
    if (IsLocalActorId(actorId)) {
        m_settings.attachments = attachments;
    }
    if (m_mode.id != "gungame" && m_weaponDb) {
        if (const auto* base = m_weaponDb->Find(a->slotWeapons[0].Def().id)) {
            auto modified = m_attachmentDb
                ? m_attachmentDb->ApplyToWeapon(*base, attachments)
                : *base;
            if (a->operatorReloadMult > 0.01f) {
                modified.reloadTimeSec /= a->operatorReloadMult;
            }
            a->slotWeapons[0].Initialize(modified);
            if (a->activeSlot == 0) {
                a->weapon = a->slotWeapons[0];
            }
        }
    }
    return true;
}

void LocalMatchSession::SetLocalAttachments(const gameplay::weapons::EquippedAttachments& attachments) {
    m_settings.attachments = attachments;
    SetActorAttachments(m_localActorId, attachments);
}

void LocalMatchSession::SetLocalPerks(uint8_t perkMask) {
    m_settings.perkMask = perkMask;
    SetActorPerks(m_localActorId, perkMask);
}

bool LocalMatchSession::SetActorPerks(uint32_t actorId, uint8_t perkMask) {
    SimActor* a = FindActor(actorId);
    if (!a || a->isBot) return false;
    a->perkMask = perkMask;
    return true;
}

void LocalMatchSession::SetLocalBatteryUsage(bool flashlightOn, bool thermalOn) {
    SimActor* a = FindActor(m_localActorId);
    if (!a) return;
    a->batteryDrainRate = (flashlightOn ? 0.045f : 0.0f) + (thermalOn ? 0.085f : 0.0f);
}

bool LocalMatchSession::SetActorOperator(const RemoteHumanActorSpec& spec, uint32_t actorId) {
    SimActor* a = FindActor(actorId);
    if (!a || a->isBot) return false;
    a->operatorId = spec.operatorId;
    a->characterSkinIndex = spec.skinIndex % 7u;
    a->operatorMaxHealth = spec.maxHealth;
    a->operatorMaxArmor = spec.maxArmor;
    a->operatorSpeedMult = spec.speedMult;
    a->operatorReloadMult = spec.reloadMult;
    a->operatorCreditMult = spec.creditMult;
    a->operatorHeadshotMult = spec.headshotMult;
    a->operatorAbility = spec.ability;
    a->operatorAbilityCooldown = spec.abilityCooldown;
    a->operatorReviveSpeedMult = spec.reviveSpeedMult;
    a->operatorSuppressionResistMult = spec.suppressionResistMult;
    a->operatorHazardImmune = spec.hazardImmune;
    a->operatorBlastResistMult = std::clamp(spec.blastResistMult, 0.25f, 1.5f);
    a->operatorSilentMovement = spec.silentMovement;
    a->operatorGadgetDamageMult = std::clamp(spec.gadgetDamageMult, 0.5f, 3.0f);

    a->combat.maxHealth = spec.maxHealth;
    a->combat.health = std::min(a->combat.health, spec.maxHealth);
    a->combat.maxArmor = spec.maxArmor;
    a->combat.armor = std::min(a->combat.armor, a->combat.maxArmor);
    auto cfg = m_moveCfg;
    cfg.walkSpeed *= spec.speedMult;
    cfg.sprintSpeed *= spec.speedMult;
    cfg.crouchSpeed *= spec.speedMult;
    a->controller.SetMovementConfig(cfg);
    return true;
}

void LocalMatchSession::SetLocalOperator(
    const std::string& operatorId,
    uint32_t skinIndex,
    float maxHealth,
    float maxArmor,
    float speedMult,
    float reloadMult,
    float creditMult,
    float headshotMult,
    uint8_t ability,
    float abilityCooldown,
    float reviveSpeedMult,
    float suppressionResistMult,
    bool hazardImmune,
    float blastResistMult,
    bool silentMovement,
    float gadgetDamageMult) {
    m_settings.operatorId = operatorId;
    m_settings.operatorSkinIndex = skinIndex;
    m_settings.operatorMaxHealth = maxHealth;
    m_settings.operatorMaxArmor = maxArmor;
    m_settings.operatorSpeedMult = speedMult;
    m_settings.operatorReloadMult = reloadMult;
    m_settings.operatorCreditMult = creditMult;
    m_settings.operatorHeadshotMult = headshotMult;
    m_settings.operatorAbility = ability;
    m_settings.operatorAbilityCooldown = abilityCooldown;
    m_settings.operatorReviveSpeedMult = reviveSpeedMult;
    m_settings.operatorSuppressionResistMult = suppressionResistMult;
    m_settings.operatorHazardImmune = hazardImmune;
    m_settings.operatorBlastResistMult = blastResistMult;
    m_settings.operatorSilentMovement = silentMovement;
    m_settings.operatorGadgetDamageMult = gadgetDamageMult;
    RemoteHumanActorSpec spec;
    spec.operatorId = operatorId;
    spec.skinIndex = skinIndex;
    spec.maxHealth = maxHealth;
    spec.maxArmor = maxArmor;
    spec.speedMult = speedMult;
    spec.reloadMult = reloadMult;
    spec.creditMult = creditMult;
    spec.headshotMult = headshotMult;
    spec.ability = ability;
    spec.abilityCooldown = abilityCooldown;
    spec.reviveSpeedMult = reviveSpeedMult;
    spec.suppressionResistMult = suppressionResistMult;
    spec.hazardImmune = hazardImmune;
    spec.blastResistMult = blastResistMult;
    spec.silentMovement = silentMovement;
    spec.gadgetDamageMult = gadgetDamageMult;
    SetActorOperator(spec, m_localActorId);
}

const SimActor* LocalMatchSession::LocalPlayer() const {
    if (m_settings.headlessServer) return nullptr;
    return FindActor(m_localActorId);
}

bool LocalMatchSession::ConsumeLocalShotShake() {
    const bool s = m_pendingShotShake;
    m_pendingShotShake = false;
    return s;
}

float LocalMatchSession::ConsumeLocalLandingImpact() {
    const float v = m_pendingLandingImpact;
    m_pendingLandingImpact = 0.0f;
    return v;
}

bool LocalMatchSession::ConsumeLocalKillImpact() {
    const bool hit = m_pendingKillImpact;
    m_pendingKillImpact = false;
    return hit;
}

float LocalMatchSession::LocalFlowMomentum() const {
    const auto* lp = LocalPlayer();
    return lp ? lp->flowMomentum : 0.0f;
}

void LocalMatchSession::IssueQuickCalloutForActor(SimActor& actor, uint8_t slot) {
    if (slot < 1 || slot > 6) {
        return;
    }
    struct CalloutEntry {
        const char* label;
        bool isEnemySpot;
        gameplay::ai::BotSquadOrder order;
    };
    static constexpr CalloutEntry kEntries[6] = {
        {"ATTACK / PUSH",  true,  gameplay::ai::BotSquadOrder::RushObjective},
        {"DEFEND SITE",    false, gameplay::ai::BotSquadOrder::HoldPosition},
        {"REGROUP ON ME",  false, gameplay::ai::BotSquadOrder::FollowMe},
        {"ENEMY SPOTTED",  true,  gameplay::ai::BotSquadOrder::RushObjective},
        {"NEED COVER",     false, gameplay::ai::BotSquadOrder::CoverMe},
        {"WATCH FLANK",    true,  gameplay::ai::BotSquadOrder::HoldPosition},
    };
    const CalloutEntry& entry = kEntries[slot - 1u];

    const glm::vec3 eyePos = actor.controller.Position() + glm::vec3(0.0f, actor.controller.CurrentEyeHeight(), 0.0f);
    const glm::vec3 fwd = actor.controller.ViewForward();
    const uint32_t pingMask =
        (1u << engine::physics::Layers::StaticWorld) |
        (1u << engine::physics::Layers::DynamicProp) |
        (1u << engine::physics::Layers::PlayerHitbox);
    const auto pHit = m_physics.Raycast(eyePos, fwd, 120.0f, pingMask);
    const glm::vec3 pingPos = pHit.hit
        ? (pHit.point + glm::vec3(0.0f, 0.25f, 0.0f))
        : (actor.controller.Position() + fwd * 14.0f + glm::vec3(0.0f, 0.5f, 0.0f));

    m_tacticalPing.active = true;
    m_tacticalPing.isEnemySpot = entry.isEnemySpot;
    m_tacticalPing.position = (slot == 3) ? (actor.controller.Position() + glm::vec3(0.0f, 0.5f, 0.0f)) : pingPos;
    m_tacticalPing.remainingSec = 8.0f;
    m_tacticalPing.label = entry.label;
    if (IsLocalActorId(actor.actorId)) {
        m_activeSquadOrder = entry.order;
    }

    m_audioEvents.push_back(GameplayAudioEvent{
        GameplayAudioEventType::Ping, actor.weapon.Def().category, m_tacticalPing.position,
        IsLocalActorId(actor.actorId), false, 0, actor.actorId
    });
    EmitActorPickupNotice(actor, WorldPickupKind::Overdrive, std::string("SQUAD RADIO: ") + entry.label, 1.6f);

    for (auto& a : m_actors) {
        if (a->isBot && a->botBrain && m_mode.teamBased && a->teamId == actor.teamId) {
            a->botBrain->SetSquadOrder(entry.order, m_tacticalPing.position);
        }
    }
}

void LocalMatchSession::IssueQuickCallout(uint8_t slot) {
    if (SimActor* a = FindActor(m_localActorId)) {
        IssueQuickCalloutForActor(*a, slot);
    }
}

} // namespace gameplay::game_modes
