#include "gameplay/game_modes/LocalMatchSession.hpp"
#include <algorithm>
#include <ctime>

namespace gameplay::game_modes {

MatchMvpSummary LocalMatchSession::ComputeMvpSummary() const {
    MatchMvpSummary out;
    if (m_actors.empty()) return out;

    const SimActor* best = m_actors.front().get();
    for (const auto& a : m_actors) {
        if (a->score > best->score ||
            (a->score == best->score && a->kills > best->kills) ||
            (a->score == best->score && a->kills == best->kills && a->deaths < best->deaths)) {
            best = a.get();
        }
    }

    out.valid = true;
    out.mvpName = best->combat.displayName;
    out.mvpTeamId = best->teamId;
    out.kills = best->kills;
    out.deaths = best->deaths;
    out.score = best->score;
    out.bestKillstreak = best->bestKillstreak;
    out.headshots = best->isBot ? 0u : m_localTelemetry.headshots;
    out.potg = m_potg;
    const bool isObjectiveMode = (m_mode.id == "hardpoint" || m_mode.id == "domination" || m_mode.id == "ctf");
    if (isObjectiveMode && out.bestKillstreak < 8u && out.score > 0u) {
        out.highlightBadge = "OBJECTIVE ANCHOR";
    } else if (out.bestKillstreak >= 4u) {
        out.highlightBadge = "UNSTOPPABLE STREAK";
    } else if (out.headshots >= 3u) {
        out.highlightBadge = "DEADEYE SHARPSHOOTER";
    } else if (isObjectiveMode) {
        out.highlightBadge = "OBJECTIVE ANCHOR";
    } else if (out.kills >= 3u) {
        out.highlightBadge = "LETHAL FRAGGER";
    } else {
        out.highlightBadge = "MATCH MVP";
    }
    return out;
}

MatchSnapshot LocalMatchSession::BuildSnapshot() const {
    MatchSnapshot snap;
    snap.modeId = m_mode.id;
    snap.modeName = m_mode.displayName;
    snap.mapName = m_mapConfig.displayName;
    snap.teamBased = m_mode.teamBased;
    snap.allowPerspectiveSwitch = m_mode.allowPerspectiveSwitch;
    snap.phase = m_phase;
    snap.remainingTimeSeconds = m_remainingTimeSec;
    snap.scoreLimit = m_mode.scoreLimit;
    snap.teamScores[0] = m_teamScores[0];
    snap.teamScores[1] = m_teamScores[1];
    snap.winningTeam = m_winningTeam;
    snap.winnerActorId = m_winnerActorId;
    snap.hardpointZoneIndex = HardpointZoneIndex();
    snap.hardpointRotateRemainingSec = m_hardpointRotateRemainingSec;
    snap.hardpointContested = m_hardpointContested;
    snap.roundFreezeRemainingSec = m_roundFreezeRemainingSec;
    snap.extractionProgress = m_extractionProgress;
    snap.killFeed = m_combat.KillFeed();

    snap.actors.reserve(m_actors.size());
    for (const auto& a : m_actors) {
        ActorSnapshot as;
        as.actorId = a->actorId;
        as.teamId = a->teamId;
        as.isLocalPlayer = IsLocalActorId(a->actorId);
        as.isBot = a->isBot;
        as.alive = a->combat.alive;
        as.isCrouching = a->controller.IsCrouching();
        as.displayName = a->combat.displayName;
        as.position = a->controller.Position();
        as.yawDeg = a->controller.YawDeg();
        as.pitchDeg = a->controller.PitchDeg();
        as.health = a->combat.health;
        as.maxHealth = a->combat.maxHealth;
        as.armor = a->combat.armor;
        as.maxArmor = a->combat.maxArmor;
        as.armorTier = static_cast<uint8_t>(a->combat.armorTier);
        as.weaponId = a->weapon.Def().id;
        as.weaponModelPath = a->weapon.Def().modelPath;
        as.weaponCategory = static_cast<uint8_t>(a->weapon.Def().category);
        as.stridePhase = a->anim.CurrentPose().stridePhase;
        as.planarSpeed = a->controller.PlanarSpeed();
        as.isMoving = a->controller.PlanarSpeed() > 0.35f;
        as.isSprinting = a->controller.IsSprinting();
        as.isFiring = a->recentFireTimer > 0.35f;
        as.isReloading = a->weapon.IsReloading();
        as.characterSkinIndex = a->characterSkinIndex;
        as.leanAlpha = a->leanAlpha;
        as.deathElapsedSec = a->deathElapsedSec;
        as.lastAttackerPos = a->combat.lastDamageOrigin;
        as.recentDamageTimer = a->combat.recentDamageIndicatorTimer;
        as.hasBallisticShield = a->hasBallisticShield && a->ballisticShieldHp > 0.0f;
        if (!a->combat.alive) {
            engine::physics::RagdollPoseSnapshot rpose;
            if (m_ragdolls.TryGetPose(m_physics, a->actorId, rpose) && rpose.active) {
                as.hasRagdollPose = true;
                as.ragdollPosition = rpose.chestPosition;
                as.ragdollRotation = rpose.chestRotation;
            }
        }
        as.isProne = a->controller.IsProne();
        as.isWallRunning = a->controller.IsWallRunning();
        as.isMantling = a->controller.IsMantling();
        as.isDowned = a->combat.downed;
        as.isCloaked = (a->cloakTimer > 0.0f);
        as.isCorroded = (a->corrosiveSlowTimer > 0.0f);
        as.isInfected = a->isInfected;
        as.isVip = a->isVip;
        as.waveArchetype = a->waveArchetype;
        as.livesRemaining = a->livesRemaining;
        as.isBipodBraced = a->isBipodBraced;
        as.sensorRevealed = (a->sensorRevealTimer > 0.0f);
        as.perkMask = a->perkMask;
        as.suppression = gameplay::combat::CombatSystem::SuppressionIntensity(a->combat);
        as.reviveProgress = a->combat.reviveProgress;
        as.bleedOutRemainingSec = a->combat.bleedOutRemainingSec;
        as.kills = a->kills;
        as.deaths = a->deaths;
        as.score = a->score;
        as.credits = a->credits;
        snap.actors.push_back(std::move(as));
    }

    return snap;
}

MatchWorldView LocalMatchSession::BuildWorldView() const {
    MatchWorldView wv;
    wv.activeMutatorFlags = m_activeMutatorFlags;
    wv.currentWave = m_currentWave;
    wv.bannerText = m_bannerText;
    wv.bannerTimer = m_bannerTimer;
    wv.lastHit = m_localHitNotice;
    wv.lastPickupNotice = m_localPickupNotice;
    wv.damagePopups = m_damagePopups;
    wv.tacticalPing = m_tacticalPing;
    wv.sndBomb = m_sndBomb;
    wv.domZones = m_domZones;
    wv.flags[0] = m_flags[0];
    wv.flags[1] = m_flags[1];
    wv.worldPickups = m_worldPickups;
    wv.ladders = m_ladders;
    wv.jumpPads = m_jumpPads;
    wv.ziplines = m_ziplines;
    wv.powerSwitchPos = m_powerSwitchPos;
    wv.hasPowerSwitch = m_hasPowerSwitch;
    wv.powerSwitchReady = (m_powerSwitchCooldownSec <= 0.0f);
    wv.blackoutRemainingSec = m_blackoutRemainingSec;
    wv.weatherSquallRemainingSec = m_weatherSquallRemainingSec;
    wv.weatherSquallKind = m_weatherSquallKind;
    wv.bounty = m_fieldBounty;
    wv.bounty.localIsTarget = (m_fieldBounty.active && m_fieldBounty.targetActorId == m_localActorId);
    wv.reconDroneActive = m_reconDroneActive;
    wv.reconDronePos = m_reconDronePos;
    wv.reconDroneTeam = m_reconDroneTeam;
    wv.reconDroneYawDeg = m_reconDroneYawDeg;
    wv.firingRange = m_rangeTelemetry;
    wv.rangeTargets.reserve(m_rangeTargets.size());
    for (const auto& t : m_rangeTargets) {
        wv.rangeTargets.push_back(RangeTargetVisualState{
            t.id, t.position, t.yawDeg, t.laneDistanceMeters, t.hp, t.maxHp,
            t.knockedDown, t.moving, t.knockAngleDeg
        });
    }

    wv.destructibles.reserve(m_destructibles.size());
    for (const auto& p : m_destructibles) {
        wv.destructibles.push_back(PropVisualState{
            p.id, static_cast<uint8_t>(p.kind), p.position, p.halfExtents, p.destroyed, p.doorOpen
        });
    }
    wv.deployableGadgets.reserve(m_gadgets.size());
    for (const auto& g : m_gadgets) {
        wv.deployableGadgets.push_back(DeployableGadgetVisualState{
            g.id, g.ownerActorId, g.ownerTeam, g.kind, g.position, g.yawDeg,
            g.hp, g.maxHp, g.remainingSec, g.empDisabledSec, g.firingFlashTimer > 0.0f
        });
    }
    wv.projectiles.reserve(m_projectiles.size());
    for (const auto& pr : m_projectiles) {
        wv.projectiles.push_back(ProjectileVisualState{
            pr.throwableKind, pr.isStickyC4, pr.stuck, pr.isCrossbowBolt, pr.isRocket, pr.position, pr.forward
        });
    }
    wv.activeBullets.reserve(m_bullets.size());
    for (const auto& b : m_bullets) {
        wv.activeBullets.push_back(BulletVisualState{
            b.position, b.velocity, b.category, b.rollRad
        });
    }

    if (const SimActor* lp = LocalPlayer()) {
        auto& loc = wv.local;
        loc.valid = true;
        loc.alive = lp->combat.alive;
        loc.activeSlot = lp->activeSlot;
        loc.weaponId = lp->weapon.Def().id;
        loc.weaponDisplayName = lp->weapon.Def().displayName;
        loc.weaponModelPath = lp->weapon.Def().modelPath;
        for (size_t sIdx = 0; sIdx < 3; ++sIdx) {
            const auto& slotInst = (sIdx == lp->activeSlot) ? lp->weapon : lp->slotWeapons[sIdx];
            loc.slotWeaponIds[sIdx] = slotInst.Def().id;
            loc.slotWeaponNames[sIdx] = slotInst.Def().displayName;
        }
        loc.weaponCategory = lp->weapon.Def().category;
        loc.ammoInMag = lp->weapon.AmmoInMag();
        loc.magazineSize = lp->weapon.Def().magazineSize;
        loc.reserveAmmo = lp->weapon.ReserveAmmo();
        loc.isReloading = lp->weapon.IsReloading();
        loc.reloadProgress = lp->weapon.ReloadProgress();
        loc.isAds = lp->isAds;
        loc.adsFovDeg = lp->weapon.Def().adsFovDeg;
        loc.scopeMaxZoomX = lp->weapon.Def().scopeMaxZoomX;
        loc.recentFireTimer = lp->recentFireTimer;
        loc.respawnTimer = lp->respawnTimer;
        loc.lastDamageOrigin = lp->combat.lastDamageOrigin;
        loc.recentDamageIndicatorTimer = lp->combat.recentDamageIndicatorTimer;
        loc.isCookingGrenade = lp->isCookingGrenade;
        loc.grenadeCookRatio = lp->isCookingGrenade
            ? std::clamp(lp->grenadeCookTimer / std::max(0.1f, lp->grenadeCookFuseSec), 0.0f, 1.0f)
            : 0.0f;
        loc.throwableCounts = lp->throwableCounts;
        loc.selectedThrowable = lp->selectedThrowable;
        loc.spareArmorPlates = lp->spareArmorPlates;
        loc.c4Charges = lp->c4Charges;
        loc.heldGadget = lp->heldGadget;
        loc.gadgetCharges = lp->gadgetCharges;
        loc.abilityCooldown = lp->abilityCooldown;
        loc.operatorAbility = lp->operatorAbility;
        loc.abilityActiveRemainingSec = std::max(lp->abilityActiveTimer, std::max(lp->abilityShieldTimer, lp->cloakTimer));
        loc.isCloaked = (lp->cloakTimer > 0.0f);
        loc.isCorroded = (lp->corrosiveSlowTimer > 0.0f);
        loc.isInfected = lp->isInfected;
        loc.isVip = lp->isVip;
        loc.livesRemaining = lp->livesRemaining;
        loc.isBipodBraced = lp->isBipodBraced;
        loc.sensorRevealed = (lp->sensorRevealTimer > 0.0f);
        loc.activeFireMode = static_cast<uint8_t>(lp->weapon.ActiveFireMode());
        {
            const glm::vec3 lpPos = lp->controller.Position();
            float bestD = 2.4f;
            for (const auto& p : m_worldPickups) {
                if (!p.available || p.kind != WorldPickupKind::DroppedWeapon || p.weaponId.empty()) continue;
                const float d = glm::length(glm::vec2(lpPos.x - p.position.x, lpPos.z - p.position.z));
                if (d <= bestD && std::abs(lpPos.y - p.position.y) <= 1.9f) {
                    bestD = d;
                    loc.interactPromptText = "[F] SWAP " + p.displayName +
                        " (" + std::to_string(p.ammoInMag) + "/" + std::to_string(p.reserveAmmo) + ")";
                }
            }
            if (loc.interactPromptText.empty() && m_hasPowerSwitch && m_powerSwitchCooldownSec <= 0.0f &&
                glm::length(glm::vec2(lpPos.x - m_powerSwitchPos.x, lpPos.z - m_powerSwitchPos.z)) <= 2.4f) {
                loc.interactPromptText = "[F] CUT ARENA POWER (BLACKOUT)";
            }
            if (loc.interactPromptText.empty() && !lp->onZipline) {
                for (const auto& z : m_ziplines) {
                    if (glm::length(glm::vec2(lpPos.x - z.startPos.x, lpPos.z - z.startPos.z)) <= z.radius ||
                        glm::length(glm::vec2(lpPos.x - z.endPos.x, lpPos.z - z.endPos.z)) <= z.radius) {
                        loc.interactPromptText = "[F] RIDE ZIPLINE";
                        break;
                    }
                }
            }
        }
        loc.flowMomentum = lp->flowMomentum;
        loc.stimOverdriveTimer = lp->stimOverdriveTimer;
        loc.empDisruptedTimer = lp->empDisruptedTimer;
        loc.flashAlpha = LocalFlashAlpha();
        loc.killstreak = lp->killstreak;
        loc.scorestreaks = m_scorestreaks;
        loc.scorestreaks.uavRemainingSec = ActorUavRemainingSec(*lp);
        loc.scorestreaks.reconDroneRemainingSec = m_reconDroneRemainingSec;
        loc.tacticalBattery = lp->tacticalBattery;
        loc.tacticalBatteryLocked = lp->tacticalBatteryLocked;
        loc.perkMask = lp->perkMask;
        loc.buyAllowed = IsBuyAllowedForActor(lp->actorId);
        loc.buyPhaseRemainingSec = m_buyPhaseRemainingSec;
    }

    return wv;
}

void LocalMatchSession::RecordTheaterEvent(
    const std::string& kind,
    uint32_t actorId,
    uint32_t targetId,
    const std::string& label) {
    if (m_theaterClip.events.size() >= 1024u) {
        return;
    }
    TheaterReplayEvent ev;
    ev.tick = m_simTick;
    ev.timeSec = static_cast<float>(m_simTick) / 60.0f;
    ev.kind = kind;
    ev.actorId = actorId;
    ev.targetId = targetId;
    ev.label = label;
    m_theaterClip.events.push_back(std::move(ev));
}

TheaterReplayClip LocalMatchSession::BuildTheaterReplayClip() const {
    TheaterReplayClip clip = m_theaterClip;
    clip.matchId = "match_" + std::to_string(m_simTick) + "_" + m_mode.id;
    clip.modeId = m_mode.id;
    clip.mapConfigPath = m_settings.mapConfigPath;
    clip.mapName = m_mapConfig.displayName.empty() ? m_mapConfig.id : m_mapConfig.displayName;
    clip.totalTicks = m_simTick;
    clip.durationSec = clip.frames.empty()
        ? (static_cast<float>(m_simTick) / 60.0f)
        : std::max(clip.frames.back().timeSec, static_cast<float>(m_simTick) / 60.0f);

    std::time_t now = std::time(nullptr);
    std::tm tmBuf{};
#if defined(_WIN32)
    localtime_s(&tmBuf, &now);
#else
    localtime_r(&now, &tmBuf);
#endif
    char timeBuf[32] = {};
    std::strftime(timeBuf, sizeof(timeBuf), "%Y-%m-%d %H:%M", &tmBuf);
    clip.recordedAt = timeBuf;

    clip.actors.clear();
    clip.actors.reserve(m_actors.size());
    for (const auto& a : m_actors) {
        TheaterActorMeta meta;
        meta.actorId = a->actorId;
        meta.teamId = a->teamId;
        meta.isLocalPlayer = IsLocalActorId(a->actorId);
        meta.displayName = a->combat.displayName;
        meta.operatorId = a->operatorId;
        clip.actors.push_back(std::move(meta));
    }
    return clip;
}

} // namespace gameplay::game_modes
