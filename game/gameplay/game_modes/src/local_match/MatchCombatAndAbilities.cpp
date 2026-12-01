#include "gameplay/game_modes/LocalMatchSession.hpp"
#include "gameplay/player/OperatorCatalog.hpp"
#include "engine/physics/PhysicsLayers.hpp"
#include "local_match/LocalMatchTags.hpp"

#include <algorithm>
#include <cmath>

namespace gameplay::game_modes {

void LocalMatchSession::EmitActorHitFeedback(
    uint32_t attackerActorId,
    const glm::vec3& worldPos,
    float damage,
    float distance,
    bool headshot,
    bool armorBroken,
    bool killed,
    gameplay::weapons::WeaponCategory /*category*/) {
    const float lateral = static_cast<float>(static_cast<int>(m_nextPopupId % 3u) - 1) * 0.16f;
    FloatingDamagePopup pop;
    pop.id = m_nextPopupId++;
    pop.worldPos = worldPos + glm::vec3(lateral, 0.30f, 0.0f);
    pop.damage = damage;
    pop.headshot = headshot;
    pop.armorBroken = armorBroken;
    pop.killed = killed;
    pop.ageSec = 0.0f;
    pop.maxAgeSec = killed ? 1.05f : 0.85f;

    if (SimActor* attacker = FindActor(attackerActorId); attacker && !attacker->isBot) {
        attacker->lastHitNotice.timer = 0.40f;
        attacker->lastHitNotice.damage = damage;
        attacker->lastHitNotice.distance = distance;
        attacker->lastHitNotice.headshot = headshot;
        attacker->lastHitNotice.armorBroken = armorBroken;
        attacker->lastHitNotice.killed = killed;
        ++attacker->hitNoticeSeq;
        if (killed) {
            attacker->pendingKillImpact = true;
            if (headshot && !m_theaterClip.events.empty() &&
                m_theaterClip.events.back().tick == m_simTick &&
                m_theaterClip.events.back().kind == "kill") {
                m_theaterClip.events.back().kind = "headshot";
                m_theaterClip.events.back().label += " [HEADSHOT]";
            }
        }
        if (attacker->damagePopups.size() >= 24) {
            attacker->damagePopups.erase(attacker->damagePopups.begin());
        }
        attacker->damagePopups.push_back(pop);
    }

    if (IsLocalActorId(attackerActorId)) {
        m_localHitNotice.timer = 0.40f;
        m_localHitNotice.damage = damage;
        m_localHitNotice.distance = distance;
        m_localHitNotice.headshot = headshot;
        m_localHitNotice.armorBroken = armorBroken;
        m_localHitNotice.killed = killed;
        if (killed) {
            m_pendingKillImpact = true;
        }
        if (m_damagePopups.size() >= 24) {
            m_damagePopups.erase(m_damagePopups.begin());
        }
        m_damagePopups.push_back(pop);
    }
}

void LocalMatchSession::HandleActorDeath(
    SimActor* killer,
    SimActor& victim,
    uint32_t creditReward,
    bool awardTeamScore) {
    ++victim.deaths;
    victim.deathElapsedSec = 0.0f;
    victim.killstreak = 0;
    victim.stimOverdriveTimer = 0.0f;
    victim.empDisruptedTimer = 0.0f;
    victim.cloakTimer = 0.0f;
    victim.corrosiveSlowTimer = 0.0f;
    victim.abilityActiveTimer = 0.0f;
    victim.abilityShieldTimer = 0.0f;
    if (m_mode.id == "one_in_chamber") {
        if (victim.livesRemaining > 0) --victim.livesRemaining;
        if (killer && killer->actorId != victim.actorId) {
            if (killer->activeSlot < 2) {
                killer->weapon.AddAmmoInMag(1u);
            }
            killer->slotWeapons[0].AddAmmoInMag(1u);
            killer->slotWeapons[1].AddAmmoInMag(1u);
        }
    } else if (m_mode.id == "infection" && victim.teamId == 0 && !victim.isInfected) {
        victim.teamId = 1;
        victim.isInfected = true;
        victim.isAlphaInfected = false;
        m_bannerText = victim.combat.displayName + " WAS INFECTED!";
        m_bannerTimer = 2.2f;
    } else if (m_mode.id == "extraction" && m_flags[0].carrierActorId == victim.actorId) {
        m_flags[0].carrierActorId = 0;
        m_flags[0].worldPosition = victim.controller.Position() + glm::vec3(0.0f, 0.35f, 0.0f);
        m_flags[0].atHome = false;
        m_extractionDropTimer = 14.0f;
        m_extractionProgress = 0.0f;
    } else if (m_mode.id == "vip_escort" && victim.actorId == m_flags[0].carrierActorId) {
        m_bannerText = "VIP ELIMINATED!";
        m_bannerTimer = 2.4f;
    }
    if (IsLocalActorId(victim.actorId)) {
        m_scorestreaks.currentKillstreak = 0;
    }
    if (!IsRoundBasedMode()) {
        victim.respawnTimer = m_mode.respawnDelaySeconds;
        SpawnCashDropAt(victim.controller.Position());
    }
    if (m_mode.id != "one_in_chamber" && m_mode.id != "gungame" && m_mode.id != "infection") {
        const auto& dropWep = (victim.activeSlot < 2) ? victim.weapon : victim.slotWeapons[0];
        SpawnWeaponDropAt(victim.controller.Position() + glm::vec3(0.35f, 0.0f, 0.0f), dropWep);
    }
    m_ragdolls.SpawnForActor(m_physics, victim.actorId, victim.controller.Position(),
                             victim.combat.lastDamageOrigin, 8.5f);
    SyncHitboxBodies(victim);
    {
        const std::string killerLabel = killer ? killer->combat.displayName : "Environment";
        const std::string wepLabel = killer ? killer->weapon.Def().displayName : "Hazard";
        RecordTheaterEvent(
            "kill",
            killer ? killer->actorId : victim.actorId,
            victim.actorId,
            killerLabel + " -> " + victim.combat.displayName + " (" + wepLabel + ")");
    }

    if (IsLocalActorId(victim.actorId) && killer && killer->actorId != victim.actorId && !m_replayHistory.empty()) {
        m_lastKillcamClip.valid = true;
        m_lastKillcamClip.killerActorId = killer->actorId;
        m_lastKillcamClip.victimActorId = victim.actorId;
        m_lastKillcamClip.killerName = killer->combat.displayName;
        m_lastKillcamClip.weaponName = killer->weapon.Def().displayName;
        m_lastKillcamClip.frames.assign(m_replayHistory.begin(), m_replayHistory.end());
    }

    if (!killer || killer->actorId == victim.actorId) {
        return;
    }

    ++killer->kills;
    ++killer->killstreak;
    killer->bestKillstreak = std::max(killer->bestKillstreak, killer->killstreak);
    killer->flowMomentum = std::min(1.0f, killer->flowMomentum + 0.35f);
    killer->flowDecayDelayTimer = 2.8f;

    const bool isNemesis = (killer->nemesisActorId == victim.actorId);
    const bool isRevenge = !isNemesis && (killer->lastKilledByActorId == victim.actorId);
    const uint32_t bonusScore = isNemesis ? 125u : (isRevenge ? 75u : 0u);
    if (isNemesis || isRevenge) {
        killer->nemesisActorId = 0;
        killer->lastKilledByActorId = 0;
        if (!killer->isBot) {
            const std::string msg = std::string(isNemesis ? "NEMESIS SLAIN  //  " : "REVENGE  //  ") +
                victim.combat.displayName + " +" + std::to_string(bonusScore);
            EmitActorPickupNotice(*killer, WorldPickupKind::Overdrive, msg, 2.4f);
            if (IsLocalActorId(killer->actorId)) {
                m_bannerText = msg;
                m_bannerTimer = 2.4f;
            }
        }
    }
    if (victim.lastKilledByActorId == killer->actorId) {
        victim.nemesisActorId = killer->actorId;
    } else {
        victim.lastKilledByActorId = killer->actorId;
    }

    killer->score += 100u + bonusScore;
    if (m_fieldBounty.active && victim.actorId == m_fieldBounty.targetActorId) {
        killer->credits = std::min(16000, killer->credits + static_cast<int32_t>(m_fieldBounty.rewardCredits));
        killer->score += 200u;
        m_bannerText = killer->combat.displayName + " CLAIMED FIELD BOUNTY (+$" +
            std::to_string(m_fieldBounty.rewardCredits) + ")";
        m_bannerTimer = 2.8f;
        m_audioEvents.push_back(GameplayAudioEvent{
            GameplayAudioEventType::Buy, killer->weapon.Def().category,
            victim.controller.Position(), IsLocalActorId(killer->actorId), false, 0, killer->actorId
        });
        m_fieldBounty.active = false;
        m_bountySpawnCooldown = 28.0f;
    }
    {
        const float killTime = static_cast<float>(m_simTick) / 60.0f;
        m_potgSamples.push_back(PotgKillSample{
            killTime, killer->actorId, killer->combat.displayName,
            killer->weapon.Def().displayName, 100u + bonusScore
        });
        uint32_t winKills = 0;
        uint32_t winPts = 0;
        float firstT = killTime;
        for (const auto& s : m_potgSamples) {
            if (s.actorId == killer->actorId && (killTime - s.timeSec) <= 5.5f) {
                ++winKills;
                winPts += s.points;
                firstT = std::min(firstT, s.timeSec);
            }
        }
        if (!m_potg.valid || winKills > m_potg.multiKills ||
            (winKills == m_potg.multiKills && winPts > m_potg.pointsInWindow)) {
            m_potg.valid = true;
            m_potg.actorId = killer->actorId;
            m_potg.playerName = killer->combat.displayName;
            m_potg.weaponName = killer->weapon.Def().displayName;
            m_potg.multiKills = winKills;
            m_potg.pointsInWindow = winPts;
            m_potg.startSec = std::max(0.0f, firstT - 1.5f);
            m_potg.endSec = killTime + 1.5f;
        }
    }
    const float creditMult = killer->isBot ? 1.0f : std::max(0.1f, killer->operatorCreditMult);
    killer->credits = std::min(16000, killer->credits + static_cast<int32_t>(static_cast<float>(creditReward) * creditMult));
    ApplyKillProgression(*killer);
    if (awardTeamScore && m_mode.teamBased && m_mode.id != "domination" &&
        m_mode.id != "hardpoint" && m_mode.id != "ctf" && m_mode.id != "kill_confirmed" &&
        m_mode.id != "infection" && m_mode.id != "extraction" &&
        m_mode.id != "payload" &&
        !IsRoundBasedMode() && killer->teamId < 2) {
        ++m_teamScores[killer->teamId];
    }
}

std::vector<GameplayAudioEvent> LocalMatchSession::DrainAudioEvents() {
    std::vector<GameplayAudioEvent> out;
    out.swap(m_audioEvents);
    return out;
}

std::vector<GameplayVfxEvent> LocalMatchSession::DrainVfxEvents() {
    std::vector<GameplayVfxEvent> out;
    out.swap(m_vfxEvents);
    return out;
}

void LocalMatchSession::TryMeleeOrFinisher(SimActor& attacker, bool pressed) {
    if (!pressed || !attacker.combat.alive || attacker.combat.downed) {
        return;
    }
    const glm::vec3 attackerPos = attacker.controller.Position();
    const glm::vec3 fwd = attacker.controller.PlanarForward();
    const bool hasBreacher = (attacker.equippedAttachments.gripId == "grip_underbarrel_breacher");
    if (hasBreacher) {
        // Bayonet/Breacher strikes shatter nearby destructible cover & doors directly in front.
        const auto coverHit = m_physics.Raycast(
            attackerPos + glm::vec3(0.0f, 1.0f, 0.0f), fwd, 2.75f,
            (1u << engine::physics::Layers::StaticWorld) | (1u << engine::physics::Layers::DynamicProp));
        uint32_t propId = 0;
        if (coverHit.hit && detail::TryExtractPropId(coverHit.userData, propId)) {
            DamageDestructible(propId, 110.0f, attacker.actorId, attacker.teamId, attacker.combat.displayName);
        }
    }

    SimActor* best = nullptr;
    float bestDist = hasBreacher ? 3.15f : 2.7f;
    for (auto& candidate : m_actors) {
        SimActor* target = candidate.get();
        if (target == &attacker || !target->combat.alive) continue;
        if (m_mode.teamBased && target->teamId == attacker.teamId && attacker.teamId < 2) continue;
        const glm::vec3 delta = target->controller.Position() - attackerPos;
        const float planarDist = glm::length(glm::vec2(delta.x, delta.z));
        if (planarDist > bestDist || std::abs(delta.y) > 2.0f) continue;
        const glm::vec3 toTarget = glm::normalize(glm::vec3(delta.x, 0.0f, delta.z));
        if (glm::dot(toTarget, fwd) < 0.1f) continue;
        best = target;
        bestDist = planarDist;
    }
    if (!best) return;

    const glm::vec3 fromTarget = glm::normalize(glm::vec3(
        attackerPos.x - best->controller.Position().x,
        0.0f,
        attackerPos.z - best->controller.Position().z));
    const bool behind = glm::dot(best->controller.PlanarForward(), fromTarget) < -0.35f;
    const bool suppressed = gameplay::combat::CombatSystem::SuppressionIntensity(best->combat) > 0.35f;
    const bool isMeleeWeapon = attacker.weapon.Def().category == gameplay::weapons::WeaponCategory::Melee;
    float dmg = attacker.weapon.Def().baseDamage * (isMeleeWeapon ? 1.0f : (hasBreacher ? 1.35f : 0.8f)) *
        gameplay::combat::CombatSystem::FinisherDamageMultiplier(behind, suppressed);
    if (m_mode.id == "one_in_chamber") {
        dmg = 250.0f;
    }

    const auto outcome = m_combat.ApplyDamage(
        best->combat,
        attacker.actorId,
        attacker.teamId,
        attacker.combat.displayName,
        behind ? "TAKEDOWN" : "MELEE",
        dmg,
        gameplay::combat::HitZone::Torso,
        attackerPos,
        m_friendlyFire,
        IsReviveEnabled(),
        12.0f);

    uint8_t meleeSfx = 0u;
    if (attacker.isInfected) {
        meleeSfx = 6u;
    } else if (attacker.weapon.Def().id == "melee_katana" || attacker.weapon.Def().id == "melee_hatchet") {
        meleeSfx = 5u;
    }
    m_audioEvents.push_back(GameplayAudioEvent{
        GameplayAudioEventType::MeleeSlash,
        attacker.weapon.Def().category,
        best->controller.Position(),
        IsLocalActorId(attacker.actorId),
        false,
        meleeSfx,
        attacker.actorId
    });
    m_vfxEvents.push_back(GameplayVfxEvent{
        GameplayVfxType::BloodMist,
        best->controller.Position() + glm::vec3(0.0f, 1.1f, 0.0f),
        best->controller.Position() + glm::vec3(0.0f, 1.1f, 0.0f),
        IsLocalActorId(attacker.actorId),
        false,
        false,
        false,
        1.0f,
        4,
        glm::vec3(0.0f, 0.0f, -1.0f),
        attacker.weapon.Def().category,
        0,
        attacker.actorId
    });
    if (outcome.applied && !attacker.isBot) {
        EmitActorHitFeedback(
            attacker.actorId,
            best->controller.Position() + glm::vec3(0.0f, 1.1f, 0.0f),
            outcome.finalHealthDamage + outcome.finalArmorDamage,
            bestDist, false, outcome.armorBroken, outcome.killed, attacker.weapon.Def().category);
    }

    if (!outcome.killed || outcome.downed) return;
    if (behind) {
        attacker.score += 75;
    }
    HandleActorDeath(&attacker, *best, 150u, true);
}

void LocalMatchSession::StepDownedAndRevive(SimActor& actor, float fixedDt) {
    if (!actor.combat.alive || !actor.combat.downed) return;

    if (gameplay::combat::CombatSystem::TickBleedOut(actor.combat, fixedDt)) {
        actor.combat.downed = false;
        actor.combat.health = 0.0f;
        const auto outcome = m_combat.ApplyDamage(
            actor.combat,
            actor.combat.lastAttackerId,
            255,
            "Bleed Out",
            "BLEED OUT",
            9999.0f,
            gameplay::combat::HitZone::Torso,
            actor.combat.lastDamageOrigin,
            true,
            false);
        if (outcome.killed) {
            SimActor* killerPtr = FindActor(actor.combat.lastAttackerId);
            HandleActorDeath(killerPtr, actor, 200u, true);
        }
    }
}

void LocalMatchSession::TryActivateAbility(SimActor& actor) {
    using gameplay::player::OperatorAbility;
    if (!actor.combat.alive || actor.combat.downed || actor.abilityCooldown > 0.0f) return;
    const auto ability = static_cast<OperatorAbility>(actor.operatorAbility);
    if (ability == OperatorAbility::None) return;

    actor.abilityCooldown = std::max(6.0f, actor.operatorAbilityCooldown);
    m_audioEvents.push_back(GameplayAudioEvent{
        GameplayAudioEventType::ScorestreakReady,
        actor.weapon.Def().category,
        actor.controller.Position(),
        IsLocalActorId(actor.actorId),
        false,
        0,
        actor.actorId
    });

    switch (ability) {
    case OperatorAbility::ShieldWall:
        actor.hasBallisticShield = true;
        actor.ballisticShieldHp = std::max(actor.ballisticShieldHp, 130.0f);
        actor.abilityShieldTimer = 6.0f;
        EmitActorPickupNotice(actor, WorldPickupKind::ArmorPlate, "SHIELD WALL DEPLOYED", 1.8f);
        if (IsLocalActorId(actor.actorId)) {
            m_bannerText = "SHIELD WALL DEPLOYED";
            m_bannerTimer = 1.8f;
        }
        break;
    case OperatorAbility::TacticalDash:
        actor.controller.ApplyImpulse(
            actor.controller.PlanarForward() * 11.0f + glm::vec3(0.0f, 1.6f, 0.0f));
        EmitActorPickupNotice(actor, WorldPickupKind::Overdrive, "TACTICAL DASH", 1.2f);
        if (IsLocalActorId(actor.actorId)) {
            m_bannerText = "TACTICAL DASH";
            m_bannerTimer = 1.2f;
        }
        break;
    case OperatorAbility::FieldMedic:
        actor.abilityActiveTimer = 8.0f;
        EmitActorPickupNotice(actor, WorldPickupKind::Medkit, "FIELD MEDIC  //  REVIVE SPEED BOOST", 2.0f);
        if (IsLocalActorId(actor.actorId)) {
            m_bannerText = "FIELD MEDIC  //  REVIVE SPEED BOOST";
            m_bannerTimer = 2.0f;
        }
        break;
    case OperatorAbility::ReconPulse:
        actor.uavPersonalRemainingSec = std::max(actor.uavPersonalRemainingSec, 8.0f);
        if (m_mode.teamBased && actor.teamId < 2) {
            m_teamUavRemainingSec[actor.teamId] = std::max(m_teamUavRemainingSec[actor.teamId], 8.0f);
        }
        if (IsLocalActorId(actor.actorId)) {
            m_scorestreaks.uavRemainingSec = std::max(m_scorestreaks.uavRemainingSec, 8.0f);
            m_bannerText = "RECON PULSE  //  ENEMIES REVEALED";
            m_bannerTimer = 2.0f;
        }
        m_tacticalPing.active = true;
        m_tacticalPing.isEnemySpot = true;
        m_tacticalPing.position = actor.controller.Position() + glm::vec3(0.0f, 0.5f, 0.0f);
        m_tacticalPing.remainingSec = 8.0f;
        m_tacticalPing.label = "RECON PULSE";
        EmitActorPickupNotice(actor, WorldPickupKind::Overdrive, "RECON PULSE  //  ENEMIES REVEALED", 2.0f);
        break;
    case OperatorAbility::CorrosiveCloud: {
        const glm::vec3 fwd = actor.controller.PlanarForward();
        glm::vec3 cloudPos = actor.controller.Position() + fwd * 3.0f;
        cloudPos.x = std::clamp(cloudPos.x, m_mapConfig.boundsMin.x + 1.5f, m_mapConfig.boundsMax.x - 1.5f);
        cloudPos.z = std::clamp(cloudPos.z, m_mapConfig.boundsMin.z + 1.5f, m_mapConfig.boundsMax.z - 1.5f);
        const auto groundHit = m_physics.Raycast(
            cloudPos + glm::vec3(0.0f, 1.5f, 0.0f),
            glm::vec3(0.0f, -1.0f, 0.0f),
            3.5f,
            1u << engine::physics::Layers::StaticWorld);
        cloudPos.y = groundHit.hit ? groundHit.point.y : actor.controller.Position().y;

        ActiveHazardZone haz;
        haz.kind = ActiveHazardZone::Kind::Corrosive;
        haz.position = cloudPos;
        haz.radius = 4.8f;
        haz.remainingSec = 7.5f;
        haz.ownerActorId = actor.actorId;
        haz.ownerTeam = actor.teamId;
        haz.ownerName = actor.combat.displayName;
        m_hazards.push_back(std::move(haz));

        m_audioEvents.push_back(GameplayAudioEvent{
            GameplayAudioEventType::SmokeDeploy, gameplay::weapons::WeaponCategory::Grenade,
            cloudPos, IsLocalActorId(actor.actorId), false, 0, actor.actorId
        });
        m_vfxEvents.push_back(GameplayVfxEvent{
            GameplayVfxType::SmokePlume, cloudPos, cloudPos, IsLocalActorId(actor.actorId),
            false, false, false, 4.8f, 0, glm::vec3(0.0f, 1.0f, 0.0f),
            gameplay::weapons::WeaponCategory::Grenade, 9u, actor.actorId
        });
        EmitActorPickupNotice(actor, WorldPickupKind::SmokeCanister, "CORROSIVE CLOUD DEPLOYED", 1.8f);
        if (IsLocalActorId(actor.actorId)) {
            m_bannerText = "CORROSIVE CLOUD DEPLOYED";
            m_bannerTimer = 1.8f;
        }
        break;
    }
    case OperatorAbility::ActiveCloak:
        actor.cloakTimer = 6.0f;
        actor.abilityActiveTimer = 6.0f;
        EmitActorPickupNotice(actor, WorldPickupKind::Overdrive, "ACTIVE CLOAK ENGAGED (6s)", 1.8f);
        if (IsLocalActorId(actor.actorId)) {
            m_bannerText = "ACTIVE CLOAK ENGAGED";
            m_bannerTimer = 1.8f;
        }
        break;
    case OperatorAbility::HoloDecoyDash: {
        const glm::vec3 originPos = actor.controller.Position();
        ActiveHazardZone decoy;
        decoy.kind = ActiveHazardZone::Kind::Decoy;
        decoy.position = originPos;
        decoy.radius = 30.0f;
        decoy.remainingSec = 6.5f;
        decoy.decoyIntervalSec = 0.45f;
        decoy.ownerActorId = actor.actorId;
        decoy.ownerTeam = actor.teamId;
        decoy.ownerName = actor.combat.displayName;
        m_hazards.push_back(std::move(decoy));

        actor.controller.ApplyImpulse(
            actor.controller.PlanarForward() * 11.4f + glm::vec3(0.0f, 1.6f, 0.0f));
        m_vfxEvents.push_back(GameplayVfxEvent{
            GameplayVfxType::ImpactSpark, originPos + glm::vec3(0.0f, 0.8f, 0.0f),
            glm::vec3(0.0f, 1.0f, 0.0f), IsLocalActorId(actor.actorId), false, false, false, 1.5f
        });
        EmitActorPickupNotice(actor, WorldPickupKind::Overdrive, "HOLO-DECOY DASH", 1.5f);
        if (IsLocalActorId(actor.actorId)) {
            m_bannerText = "HOLO-DECOY DASH";
            m_bannerTimer = 1.5f;
        }
        break;
    }
    case OperatorAbility::BreachCharge: {
        const glm::vec3 origin = actor.controller.Position() + glm::vec3(0.0f, 1.0f, 0.0f);
        const glm::vec3 fwd = actor.controller.PlanarForward();
        const glm::vec3 blastCenter = origin + fwd * 2.4f;
        m_audioEvents.push_back(GameplayAudioEvent{
            GameplayAudioEventType::Explosion, gameplay::weapons::WeaponCategory::Launcher,
            blastCenter, IsLocalActorId(actor.actorId), false, 0, actor.actorId
        });
        m_vfxEvents.push_back(GameplayVfxEvent{
            GameplayVfxType::Explosion, blastCenter, blastCenter, IsLocalActorId(actor.actorId),
            false, false, false, 4.2f, 0, fwd, gameplay::weapons::WeaponCategory::Launcher, 0, actor.actorId
        });

        std::vector<uint32_t> hitGadgets;
        for (const auto& g : m_gadgets) {
            const glm::vec3 delta = (g.position + glm::vec3(0.0f, g.halfExtents.y, 0.0f)) - origin;
            const float dist = glm::length(delta);
            if (dist > 6.5f || dist < 0.05f) continue;
            if (glm::dot(delta / dist, fwd) >= 0.35f) {
                hitGadgets.push_back(g.id);
            }
        }
        for (uint32_t gid : hitGadgets) {
            DamageDeployableGadget(gid, 320.0f, actor.actorId, actor.teamId, actor.combat.displayName);
        }

        std::vector<uint32_t> hitProps;
        for (auto& p : m_destructibles) {
            if (p.destroyed) continue;
            const glm::vec3 delta = p.position - origin;
            const float dist = glm::length(delta);
            if (dist > 5.5f || dist < 0.05f) continue;
            if (glm::dot(delta / dist, fwd) < 0.35f) continue;
            if (p.kind == DestructiblePropState::Kind::BunkerDoor || p.kind != DestructiblePropState::Kind::BunkerDoor) {
                hitProps.push_back(p.id);
            }
        }
        for (uint32_t pid : hitProps) {
            DamageDestructible(pid, 240.0f, actor.actorId, actor.teamId, actor.combat.displayName);
        }

        for (auto& target : m_actors) {
            if (!target->combat.alive || target->actorId == actor.actorId) continue;
            if (!m_friendlyFire && m_mode.teamBased && target->teamId == actor.teamId && actor.teamId < 2) continue;
            const glm::vec3 tPos = target->controller.Position() + glm::vec3(0.0f, 0.9f, 0.0f);
            const glm::vec3 delta = tPos - origin;
            const float dist = glm::length(delta);
            if (dist > 6.5f || dist < 0.05f) continue;
            const glm::vec3 dir = delta / dist;
            if (glm::dot(dir, fwd) < 0.35f) continue;

            const bool hadShield = target->hasBallisticShield;
            target->hasBallisticShield = false;
            target->ballisticShieldHp = 0.0f;
            target->abilityShieldTimer = 0.0f;
            gameplay::combat::CombatSystem::ApplySuppression(target->combat, 0.95f, 3.0f);
            target->controller.ApplyImpulse(glm::normalize(glm::vec3(dir.x, 0.0f, dir.z) + glm::vec3(0.0f, 0.0f, 0.001f)) * 8.5f + glm::vec3(0.0f, 2.8f, 0.0f));
            const auto outcome = m_combat.ApplyDamage(
                target->combat, actor.actorId, actor.teamId, actor.combat.displayName,
                "BREACH CHARGE", 42.0f, gameplay::combat::HitZone::Torso, origin,
                m_friendlyFire, IsReviveEnabled(), 12.0f);
            if (!actor.isBot && (outcome.applied || hadShield)) {
                EmitActorHitFeedback(
                    actor.actorId, tPos,
                    outcome.finalHealthDamage + outcome.finalArmorDamage,
                    dist, false, hadShield || outcome.armorBroken, outcome.killed,
                    gameplay::weapons::WeaponCategory::Launcher);
            }
            if (outcome.killed) {
                HandleActorDeath(&actor, *target, 250u, true);
            }
        }
        EmitActorPickupNotice(actor, WorldPickupKind::FragSatchel, "BREACH CHARGE DETONATED", 1.8f);
        if (IsLocalActorId(actor.actorId)) {
            m_bannerText = "BREACH CHARGE DETONATED";
            m_bannerTimer = 1.8f;
        }
        break;
    }
    default:
        break;
    }
}

void LocalMatchSession::ApplyKillProgression(SimActor& killer) {
    if (!killer.isBot) {
        if ((killer.perkMask & PerkBits::kScavenger) != 0) {
            const uint32_t magBonus = std::max(4u, killer.weapon.Def().magazineSize);
            killer.weapon.SetAmmo(killer.weapon.AmmoInMag(), killer.weapon.ReserveAmmo() + magBonus);
            if (killer.activeSlot != 0 && killer.slotWeapons[0].Def().magazineSize > 0) {
                const uint32_t primMag = killer.slotWeapons[0].Def().magazineSize;
                killer.slotWeapons[0].SetAmmo(killer.slotWeapons[0].AmmoInMag(), killer.slotWeapons[0].ReserveAmmo() + primMag);
            }
            if (killer.throwableCounts[0] < 2u) {
                ++killer.throwableCounts[0];
                killer.grenadesRemaining = killer.throwableCounts[0];
            } else if (killer.spareArmorPlates < 2u) {
                ++killer.spareArmorPlates;
            }
            EmitActorPickupNotice(killer, WorldPickupKind::AmmoCrate, "SCAVENGER RESUPPLY (+AMMO/UTILITY)", 1.5f);
        }

        if (IsLocalActorId(killer.actorId)) {
            m_scorestreaks.currentKillstreak = killer.killstreak;
            ++m_multiKillCount;
            m_multiKillWindowTimer = 4.2f;
            if (m_multiKillCount == 2) {
                m_bannerText = "DOUBLE KILL!";
                m_bannerTimer = 2.0f;
            } else if (m_multiKillCount == 3) {
                m_bannerText = "TRIPLE KILL!";
                m_bannerTimer = 2.2f;
            } else if (m_multiKillCount >= 4) {
                m_bannerText = "RAMPAGE  (" + std::to_string(m_multiKillCount) + "x)";
                m_bannerTimer = 2.4f;
            }
        }

        const uint32_t off = ((killer.perkMask & PerkBits::kHardline) != 0) ? 1u : 0u;
        const uint32_t uavReq = 3u - off;
        const uint32_t droneReq = 4u - off;
        const uint32_t careReq = 5u - off;
        const uint32_t airReq = 7u - off;

        auto notifyStreak = [&]() {
            m_audioEvents.push_back(GameplayAudioEvent{
                GameplayAudioEventType::ScorestreakReady, killer.weapon.Def().category,
                killer.controller.Position(), IsLocalActorId(killer.actorId), false, 0, killer.actorId
            });
        };
        if (killer.killstreak == uavReq) {
            killer.scorestreaksAvailable[0] = true;
            EmitActorPickupNotice(killer, WorldPickupKind::Overdrive, "HOT STREAK: [9] UAV RADAR READY", 2.2f);
            if (IsLocalActorId(killer.actorId)) {
                m_scorestreaks.available[0] = true;
                if (m_bannerTimer <= 0.1f) {
                    m_bannerText = "HOT STREAK  //  PASSIVE REGEN + UAV";
                    m_bannerTimer = 2.2f;
                }
            }
            notifyStreak();
        }
        if (killer.killstreak == droneReq) {
            killer.scorestreaksAvailable[3] = true;
            EmitActorPickupNotice(killer, WorldPickupKind::Overdrive, "KILLSTREAK: []] RECON DRONE READY", 2.2f);
            if (IsLocalActorId(killer.actorId)) {
                m_scorestreaks.available[3] = true;
            }
            notifyStreak();
        }
        if (killer.killstreak == careReq) {
            killer.scorestreaksAvailable[1] = true;
            EmitActorPickupNotice(killer, WorldPickupKind::Overdrive, "KILLSTREAK: [0] CARE PACKAGE READY", 2.2f);
            if (IsLocalActorId(killer.actorId)) {
                m_scorestreaks.available[1] = true;
            }
            notifyStreak();
        }
        if (killer.killstreak == airReq) {
            killer.scorestreaksAvailable[2] = true;
            EmitActorPickupNotice(killer, WorldPickupKind::FragSatchel, "KILLSTREAK: [H] PRECISION AIRSTRIKE READY", 2.2f);
            if (IsLocalActorId(killer.actorId)) {
                m_scorestreaks.available[2] = true;
            }
            notifyStreak();
        }
    }
    if (m_mode.id != "gungame" || !m_weaponDb) return;
    ++killer.gunGameTier;
    if (killer.gunGameTier < m_gunGameLadder.size()) {
        if (const auto* nextWep = m_weaponDb->Find(m_gunGameLadder[killer.gunGameTier])) {
            killer.weapon.Initialize(*nextWep);
            killer.weapon.StartEquip();
        }
    }
}

} // namespace gameplay::game_modes
