#include "gameplay/game_modes/ServerMatchSession.hpp"
#include "server_match/ServerMatchHelpers.hpp"

#include "engine/core/Log.hpp"

#include <algorithm>
#include <cmath>
#include <nlohmann/json.hpp>

namespace gameplay::game_modes {

namespace {
void PopulateActorSpecFromOperator(
    const gameplay::player::OperatorDefinition& op,
    RemoteHumanActorSpec& spec) {
    spec.operatorId = op.id;
    spec.skinIndex = op.skinIndex;
    spec.maxHealth = op.maxHealth;
    spec.maxArmor = op.maxArmor;
    spec.speedMult = op.speedMult;
    spec.reloadMult = op.reloadMult;
    spec.creditMult = op.creditMult;
    spec.headshotMult = op.headshotBonusMult;
    spec.ability = static_cast<uint8_t>(op.ability);
    spec.abilityCooldown = op.abilityCooldownSec;
    spec.reviveSpeedMult = op.reviveSpeedMult;
    spec.suppressionResistMult = op.suppressionResistMult;
    spec.hazardImmune = op.hazardImmune;
    spec.blastResistMult = op.blastResistMult;
    spec.silentMovement = op.silentMovement;
    spec.gadgetDamageMult = op.gadgetDamageMult;
}
} // namespace

bool ServerMatchSession::ValidateClientInput(
    const engine::input::PlayerInputCmd& raw,
    engine::input::PlayerInputCmd& out) {
    if (!std::isfinite(raw.moveForward) || !std::isfinite(raw.moveRight) ||
        !std::isfinite(raw.lookYawDelta) || !std::isfinite(raw.lookPitchDelta)) {
        return false;
    }
    out = raw;
    out.moveForward = std::clamp(raw.moveForward, -1.0f, 1.0f);
    out.moveRight = std::clamp(raw.moveRight, -1.0f, 1.0f);
    out.lookYawDelta = std::clamp(raw.lookYawDelta, -90.0f, 90.0f);
    out.lookPitchDelta = std::clamp(raw.lookPitchDelta, -90.0f, 90.0f);
    return true;
}

void ServerMatchSession::PollNetwork(float fixedDt) {
    for (auto& [peerId, client] : m_clients) {
        client.rateWindowTimer += fixedDt;
        if (client.rateWindowTimer >= 1.0f) {
            client.rateWindowTimer = 0.0f;
            client.packetsInCurrentSecond = 0;
        }
        client.chatWindowTimer += fixedDt;
        if (client.chatWindowTimer >= 4.0f) {
            client.chatWindowTimer = 0.0f;
            client.chatMsgsInWindow = 0;
        }
    }

    std::vector<engine::networking::NetEvent> events;
    m_transport->PollEvents(events);
    for (const auto& ev : events) {
        switch (ev.type) {
        case engine::networking::NetEventType::Connected: {
            ClientSessionState cs;
            cs.peerId = ev.peerId;
            m_clients[ev.peerId] = std::move(cs);
            ENGINE_INFO("Server: peer {} connected", ev.peerId);
            break;
        }
        case engine::networking::NetEventType::Disconnected:
            HandleClientDisconnect(ev.peerId);
            break;
        case engine::networking::NetEventType::PacketReceived:
            HandlePacket(ev);
            break;
        }
    }
}

void ServerMatchSession::HandleClientDisconnect(engine::networking::PeerId peerId) {
    auto it = m_clients.find(peerId);
    if (it == m_clients.end()) return;
    const uint32_t actorId = it->second.actorId;
    const std::string savedAccountId = it->second.accountId;
    m_clients.erase(it);

    if (const SimActor* actor = m_sim.FindActor(actorId)) {
        if (!actor->isBot && (actor->kills > 0 || actor->deaths > 0 || actor->score > 0 || !savedAccountId.empty())) {
            m_disconnectedParticipants.push_back(DisconnectedParticipant{
                savedAccountId,
                actor->combat.displayName,
                actor->teamId,
                actor->kills,
                actor->deaths,
                actor->score
            });
        }
    }
    m_sim.RemoveActor(actorId);
    ENGINE_INFO("Server: peer {} (actor {}) disconnected", peerId, actorId);
}

void ServerMatchSession::RecordAuditEvent(
    engine::networking::PeerId peerId,
    uint32_t actorId,
    engine::core::AuditSeverity severity,
    const std::string& category,
    const std::string& detail) {
    if (m_auditLogs.size() >= engine::core::TelemetryReporter::kMaxEvents) {
        m_auditLogs.erase(m_auditLogs.begin());
    }
    m_auditLogs.push_back(ServerAuditEntry{
        m_serverTick,
        peerId,
        actorId,
        severity,
        category,
        detail
    });
    m_telemetry.RecordEvent(severity, category, detail, m_serverTick, peerId, actorId);
    if (severity != engine::core::AuditSeverity::Info) {
        ENGINE_WARN("Audit [{} peer={} actor={} tick={}]: {}", category, peerId, actorId, m_serverTick, detail);
    }

    if (peerId != engine::networking::kInvalidPeerId && m_config.auditKickThreshold > 0) {
        auto cit = m_clients.find(peerId);
        if (cit != m_clients.end() && severity != engine::core::AuditSeverity::Info) {
            ++cit->second.auditViolations;
            if (cit->second.auditViolations >= m_config.auditKickThreshold && m_transport) {
                ENGINE_ERROR("Audit: disconnecting peer {} after {} anti-cheat violations", peerId, cit->second.auditViolations);
                m_transport->DisconnectPeer(peerId);
            }
        }
    }
}

void ServerMatchSession::HandleClientCommand(
    ClientSessionState& client,
    const engine::networking::ClientCommandPacket& cmd) {
    using engine::networking::ClientCommandType;
    switch (cmd.type) {
    case ClientCommandType::BuyWeapon:
        m_sim.TryBuyWeaponForActor(client.actorId, cmd.strArg);
        break;
    case ClientCommandType::BuyArmor:
        if (cmd.u8Arg <= static_cast<uint8_t>(gameplay::combat::ArmorTier::HeavyJuggernaut)) {
            m_sim.TryBuyArmorForActor(client.actorId, static_cast<gameplay::combat::ArmorTier>(cmd.u8Arg));
        }
        break;
    case ClientCommandType::BuyThrowable:
        if (cmd.u8Arg < 6) {
            m_sim.TryBuyThrowableForActor(client.actorId, static_cast<ThrowableKind>(cmd.u8Arg));
        }
        break;
    case ClientCommandType::BuyAttachment:
        m_sim.TryBuyAttachmentForActor(client.actorId, cmd.strArg);
        break;
    case ClientCommandType::BuyArmorPlate:
        m_sim.TryBuyArmorPlateForActor(client.actorId);
        break;
    case ClientCommandType::BuyC4:
        m_sim.TryBuyC4SatchelForActor(client.actorId);
        break;
    case ClientCommandType::BuyBallisticShield:
        m_sim.TryBuyBallisticShieldForActor(client.actorId);
        break;
    case ClientCommandType::BuyGadget:
        if (cmd.u8Arg <= static_cast<uint8_t>(GadgetKind::TrophyPod)) {
            m_sim.TryBuyGadgetForActor(client.actorId, static_cast<GadgetKind>(cmd.u8Arg));
        }
        break;
    case ClientCommandType::SetWeapon:
        if (m_sim.IsBuyAllowedForActor(client.actorId)) {
            m_sim.SetActorWeapon(client.actorId, cmd.strArg);
        }
        break;
    case ClientCommandType::SetAttachments: {
        gameplay::weapons::EquippedAttachments att;
        att.opticId = cmd.attachmentIds[0];
        att.barrelId = cmd.attachmentIds[1];
        att.magazineId = cmd.attachmentIds[2];
        att.gripId = cmd.attachmentIds[3];
        att.laserId = cmd.attachmentIds[4];
        att.ammoId = cmd.attachmentIds[5];
        m_sim.SetActorAttachments(client.actorId, att);
        break;
    }
    case ClientCommandType::SetOperator: {
        const auto* op = m_operatorDb.Find(cmd.strArg);
        RemoteHumanActorSpec spec;
        if (op) {
            PopulateActorSpecFromOperator(*op, spec);
        } else {
            spec.operatorId = cmd.strArg.empty() ? "vanguard" : cmd.strArg;
            spec.skinIndex = cmd.u32Arg;
        }
        m_sim.SetActorOperator(spec, client.actorId);
        break;
    }
    case ClientCommandType::SetPerks:
        m_sim.SetActorPerks(client.actorId, cmd.u8Arg);
        break;
    }
}

void ServerMatchSession::HandlePacket(const engine::networking::NetEvent& ev) {
    auto cit = m_clients.find(ev.peerId);
    if (cit == m_clients.end()) return;

    auto& client = cit->second;
    ++client.packetsInCurrentSecond;
    if (client.packetsInCurrentSecond > m_config.maxPacketsPerSecondPerClient) {
        ++client.rateViolations;
        if (client.rateViolations == 1 || client.rateViolations % 50 == 0) {
            RecordAuditEvent(
                ev.peerId, client.actorId, engine::core::AuditSeverity::Warning,
                "RateLimitExceeded",
                "pkts/s=" + std::to_string(client.packetsInCurrentSecond));
        }
        if (m_config.rateViolationKickThreshold > 0 &&
            client.rateViolations >= m_config.rateViolationKickThreshold && m_transport) {
            RecordAuditEvent(
                ev.peerId, client.actorId, engine::core::AuditSeverity::Critical,
                "RateFloodKick",
                "Exceeded rate kick threshold (" + std::to_string(client.rateViolations) + ")");
            m_transport->DisconnectPeer(ev.peerId);
        }
        return;
    }

    engine::networking::PacketType pType{};
    if (!engine::networking::NetProtocol::PeekPacketType(ev.payload.data(), ev.payload.size(), pType)) {
        RecordAuditEvent(ev.peerId, client.actorId, engine::core::AuditSeverity::Warning,
            "MalformedPacket", "Failed NetProtocol header parse (size=" + std::to_string(ev.payload.size()) + ")");
        return;
    }

    if (pType == engine::networking::PacketType::ClientHello && !client.welcomed) {
        engine::networking::ClientHelloPacket hello;
        if (!engine::networking::NetProtocol::DecodeClientHello(ev.payload.data(), ev.payload.size(), hello)) {
            RecordAuditEvent(ev.peerId, client.actorId, engine::core::AuditSeverity::Warning,
                "InvalidHello", "Invalid ClientHello payload");
            return;
        }

        const uint8_t team = m_sim.PickBalancedTeam();
        const std::string pName = hello.playerName.empty() ? ("Player-" + std::to_string(ev.peerId)) : hello.playerName;
        RemoteHumanActorSpec spec;
        spec.displayName = pName;
        spec.teamId = team;
        spec.weaponId = hello.weaponId.empty() ? "ar_m4" : hello.weaponId;
        if (const auto* op = m_operatorDb.Find(hello.operatorId)) {
            PopulateActorSpecFromOperator(*op, spec);
        } else {
            spec.operatorId = hello.operatorId.empty() ? "vanguard" : hello.operatorId;
            spec.skinIndex = hello.skinIndex;
        }
        spec.attachments.opticId = hello.opticId;
        spec.attachments.barrelId = hello.barrelId;
        spec.attachments.magazineId = hello.magazineId;
        spec.attachments.gripId = hello.gripId;
        spec.attachments.laserId = hello.laserId;
        spec.attachments.ammoId = hello.ammoId;
        spec.perkMask = hello.perkMask;

        client.actorId = m_sim.AddRemoteHumanActor(spec);
        client.welcomed = true;

        engine::networking::ServerWelcomePacket welcome;
        welcome.assignedActorId = client.actorId;
        welcome.assignedTeamId = team;
        welcome.tickRateHz = m_config.tickRateHz;
        welcome.mapConfigPath = m_config.mapConfigPath;
        welcome.modeId = m_mode.id;
        welcome.modeDisplayName = m_mode.displayName;
        welcome.teamBased = m_mode.teamBased;
        welcome.allowPerspectiveSwitch = m_mode.allowPerspectiveSwitch;
        welcome.scoreLimit = m_mode.scoreLimit;
        welcome.mutatorFlags = m_config.mutatorFlags;
        welcome.mutatorGravityScale = m_config.mutatorGravityScale;
        welcome.mutatorSpeedScale = m_config.mutatorSpeedScale;
        welcome.mutatorDamageScale = m_config.mutatorDamageScale;
        const auto bytes = engine::networking::NetProtocol::EncodeServerWelcome(welcome);
        m_transport->Send(ev.peerId, bytes.data(), bytes.size(), engine::networking::DeliveryMode::ReliableOrdered, 1);

        ENGINE_INFO("Server welcomed peer {} as actor {} ('{}', team={}, mode='{}')",
            ev.peerId, client.actorId, pName, team, m_mode.id);

        if (!m_config.backendUrl.empty() && !hello.authToken.empty() && hello.authToken != "dev-local-session") {
            VerifyClientTokenAsync(ev.peerId, hello.authToken);
        }
    } else if (pType == engine::networking::PacketType::ClientInput && client.welcomed) {
        engine::networking::ClientInputPacket inPkt;
        if (!engine::networking::NetProtocol::DecodeClientInput(ev.payload.data(), ev.payload.size(), inPkt)) {
            RecordAuditEvent(ev.peerId, client.actorId, engine::core::AuditSeverity::Warning,
                "InvalidClientInput", "DecodeClientInput failed");
            return;
        }
        if (inPkt.cmd.sequenceId <= client.lastAckedInputSeq && client.lastAckedInputSeq != 0) {
            RecordAuditEvent(ev.peerId, client.actorId, engine::core::AuditSeverity::Info,
                "StaleSequence",
                "seq=" + std::to_string(inPkt.cmd.sequenceId) + " <= ack=" + std::to_string(client.lastAckedInputSeq));
            return;
        }
        if (std::abs(inPkt.cmd.lookYawDelta) > 180.0f || std::abs(inPkt.cmd.lookPitchDelta) > 180.0f) {
            RecordAuditEvent(ev.peerId, client.actorId, engine::core::AuditSeverity::Warning,
                "ExtremeInputClamp",
                "Abnormal look delta clamped");
        }
        engine::input::PlayerInputCmd cleanCmd;
        if (!ValidateClientInput(inPkt.cmd, cleanCmd)) {
            RecordAuditEvent(ev.peerId, client.actorId, engine::core::AuditSeverity::Critical,
                "NonFiniteInput", "Rejected NaN/Inf movement or look input");
            return;
        }
        client.lastAckedInputSeq = cleanCmd.sequenceId;
        client.lastReceivedClientTick = inPkt.clientTick;
        const uint32_t rttMs = m_transport->GetPeerStats(ev.peerId).roundTripTimeMs;
        m_sim.SubmitActorInput(client.actorId, cleanCmd, rttMs > 0 ? rttMs : inPkt.clientRttMs);
    } else if (pType == engine::networking::PacketType::ClientCommand && client.welcomed) {
        engine::networking::ClientCommandPacket cmdPkt;
        if (!engine::networking::NetProtocol::DecodeClientCommand(ev.payload.data(), ev.payload.size(), cmdPkt)) {
            RecordAuditEvent(ev.peerId, client.actorId, engine::core::AuditSeverity::Warning,
                "InvalidClientCommand", "DecodeClientCommand failed");
            return;
        }
        HandleClientCommand(client, cmdPkt);
    } else if (pType == engine::networking::PacketType::ChatMessage && client.welcomed) {
        engine::networking::ChatMessagePacket chatPkt;
        if (!engine::networking::NetProtocol::DecodeChatMessage(ev.payload.data(), ev.payload.size(), chatPkt)) {
            RecordAuditEvent(ev.peerId, client.actorId, engine::core::AuditSeverity::Warning,
                "InvalidChatMessage", "DecodeChatMessage failed");
            return;
        }
        HandleChatPacket(client, std::move(chatPkt));
    } else if (pType == engine::networking::PacketType::VoiceFrame && client.welcomed) {
        engine::networking::VoiceFramePacket voicePkt;
        if (!engine::networking::NetProtocol::DecodeVoiceFrame(ev.payload.data(), ev.payload.size(), voicePkt)) {
            RecordAuditEvent(ev.peerId, client.actorId, engine::core::AuditSeverity::Warning,
                "InvalidVoiceFrame", "DecodeVoiceFrame failed");
            return;
        }
        HandleVoicePacket(client, std::move(voicePkt));
    }
}

void ServerMatchSession::BroadcastSystemChat(const std::string& text) {
    if (!m_transport || text.empty()) return;
    engine::networking::ChatMessagePacket pkt;
    pkt.senderActorId = 0;
    pkt.senderTeamId = 0;
    pkt.channel = engine::networking::ChatChannel::System;
    pkt.senderName = "SYSTEM";
    pkt.text = text.substr(0, 180);
    if (m_chatHistory.size() >= 32) {
        m_chatHistory.erase(m_chatHistory.begin());
    }
    m_chatHistory.push_back(pkt);

    const auto bytes = engine::networking::NetProtocol::EncodeChatMessage(pkt);
    for (const auto& [peerId, client] : m_clients) {
        if (!client.welcomed) continue;
        m_transport->Send(peerId, bytes.data(), bytes.size(), engine::networking::DeliveryMode::ReliableOrdered, 1);
    }
}

void ServerMatchSession::HandleChatPacket(
    ClientSessionState& client,
    engine::networking::ChatMessagePacket pkt) {
    if (!m_transport) return;
    ++client.chatMsgsInWindow;
    if (client.chatMsgsInWindow > 6) {
        RecordAuditEvent(client.peerId, client.actorId, engine::core::AuditSeverity::Warning,
            "ChatSpam", "Exceeded 6 messages per 4s window");
        return;
    }

    std::string sanitized;
    sanitized.reserve(std::min<size_t>(pkt.text.size(), 180));
    for (unsigned char ch : pkt.text) {
        if (ch >= 32 && ch != 127) {
            sanitized.push_back(static_cast<char>(ch));
            if (sanitized.size() >= 180) break;
        }
    }
    while (!sanitized.empty() && sanitized.front() == ' ') sanitized.erase(sanitized.begin());
    while (!sanitized.empty() && sanitized.back() == ' ') sanitized.pop_back();
    if (sanitized.empty()) return;

    const SimActor* sender = m_sim.FindActor(client.actorId);
    pkt.senderActorId = client.actorId;
    pkt.senderTeamId = sender ? sender->teamId : 0u;
    pkt.senderName = sender ? sender->combat.displayName : ("Player-" + std::to_string(client.actorId));
    pkt.text = std::move(sanitized);
    if (pkt.channel == engine::networking::ChatChannel::System ||
        (!m_mode.teamBased && pkt.channel == engine::networking::ChatChannel::Team)) {
        pkt.channel = engine::networking::ChatChannel::All;
    }

    if (m_chatHistory.size() >= 32) {
        m_chatHistory.erase(m_chatHistory.begin());
    }
    m_chatHistory.push_back(pkt);

    const auto bytes = engine::networking::NetProtocol::EncodeChatMessage(pkt);
    for (const auto& [peerId, dstClient] : m_clients) {
        if (!dstClient.welcomed) continue;
        if (pkt.channel == engine::networking::ChatChannel::Team) {
            const SimActor* dstActor = m_sim.FindActor(dstClient.actorId);
            if (!dstActor || dstActor->teamId != pkt.senderTeamId) {
                continue;
            }
        }
        m_transport->Send(peerId, bytes.data(), bytes.size(), engine::networking::DeliveryMode::ReliableOrdered, 1);
    }
}

void ServerMatchSession::HandleVoicePacket(
    ClientSessionState& client,
    engine::networking::VoiceFramePacket pkt) {
    if (!m_transport || pkt.encodedAudio.empty() || pkt.encodedAudio.size() > 384) {
        return;
    }
    const SimActor* speaker = m_sim.FindActor(client.actorId);
    if (!speaker) return;

    const glm::vec3 speakerPos = speaker->controller.Position();
    pkt.speakerActorId = client.actorId;
    pkt.speakerTeamId = speaker->teamId;
    pkt.worldPos = speakerPos + glm::vec3(0.0f, speaker->controller.CurrentEyeHeight(), 0.0f);

    const bool squadTeamOnly = (pkt.scope == engine::networking::VoiceScope::Squad) && m_mode.teamBased;
    constexpr float kMaxProxMeters = 32.0f;
    const auto bytes = engine::networking::NetProtocol::EncodeVoiceFrame(pkt);

    for (const auto& [peerId, dstClient] : m_clients) {
        if (!dstClient.welcomed || peerId == client.peerId) continue;
        const SimActor* listener = m_sim.FindActor(dstClient.actorId);
        if (!listener) continue;
        if (squadTeamOnly) {
            if (listener->teamId != speaker->teamId) continue;
        } else {
            if (glm::length(listener->controller.Position() - speakerPos) > kMaxProxMeters) {
                continue;
            }
        }
        m_transport->Send(peerId, bytes.data(), bytes.size(), engine::networking::DeliveryMode::UnreliableSequenced, 2);
    }
}

void ServerMatchSession::BroadcastSnapshots() {
    if (m_clients.empty()) return;

    const auto& actors = m_sim.Actors();
    const MatchWorldView wv = m_sim.BuildWorldView();

    std::vector<engine::networking::NetActorState> currentStates;
    currentStates.reserve(actors.size());
    for (const auto& a : actors) {
        engine::networking::NetActorState st;
        st.actorId = a->actorId;
        st.teamId = a->teamId;
        st.isBot = a->isBot;
        st.alive = a->combat.alive;
        st.isCrouching = a->controller.IsCrouching();
        st.isSprinting = a->controller.IsSprinting();
        st.isReloading = a->weapon.IsReloading();
        st.isFiring = a->recentFireTimer > 0.35f;
        st.hasBallisticShield = a->hasBallisticShield && a->ballisticShieldHp > 0.0f;
        st.isProne = a->controller.IsProne();
        st.isDowned = a->combat.downed;
        st.isWallRunning = a->controller.IsWallRunning();
        st.isMantling = a->controller.IsMantling();
        st.isCookingGrenade = a->isCookingGrenade;
        st.isAds = a->isAds;
        st.buyAllowed = m_sim.IsBuyAllowedForActor(a->actorId);
        st.isCloaked = (a->cloakTimer > 0.0f);
        st.isCorroded = (a->corrosiveSlowTimer > 0.0f);
        st.isInfected = a->isInfected;
        st.isVip = a->isVip;
        st.waveArchetype = a->waveArchetype;
        st.livesRemaining = a->livesRemaining;
        st.activeFireMode = static_cast<uint8_t>(a->weapon.ActiveFireMode());
        st.isBipodBraced = a->isBipodBraced;
        st.sensorRevealed = (a->sensorRevealTimer > 0.0f);
        st.weaponCategory = static_cast<uint8_t>(a->weapon.Def().category);
        st.skinIndex = static_cast<uint8_t>(a->characterSkinIndex % 10u);
        st.leanAlpha = a->leanAlpha;
        st.grenadeCookRatio = a->isCookingGrenade
            ? std::clamp(a->grenadeCookTimer / std::max(0.1f, a->grenadeCookFuseSec), 0.0f, 1.0f)
            : 0.0f;
        st.suppression = gameplay::combat::CombatSystem::SuppressionIntensity(a->combat);
        st.reviveProgress = a->combat.reviveProgress;
        st.bleedOutRemainingSec = a->combat.bleedOutRemainingSec;
        st.displayName = a->combat.displayName;
        st.position = a->controller.Position();
        st.velocity = a->controller.Velocity();
        st.yawDeg = a->controller.YawDeg();
        st.pitchDeg = a->controller.PitchDeg();
        st.health = a->combat.health;
        st.maxHealth = a->combat.maxHealth;
        st.armor = a->combat.armor;
        st.maxArmor = a->combat.maxArmor;
        st.armorTier = static_cast<uint8_t>(a->combat.armorTier);
        st.flashBlindTimer = a->flashBlindTimer;
        st.recentDamageTimer = a->combat.recentDamageIndicatorTimer;
        st.lastAttackerPos = a->combat.lastDamageOrigin;
        st.ammoInMag = a->weapon.AmmoInMag();
        st.reserveAmmo = a->weapon.ReserveAmmo();
        st.magazineSize = a->weapon.Def().magazineSize;
        st.reloadProgress = a->weapon.ReloadProgress();
        st.kills = a->kills;
        st.deaths = a->deaths;
        st.score = a->score;
        st.activeSlot = a->activeSlot;
        st.weaponId = a->weapon.Def().id;
        st.credits = a->credits;
        st.selectedThrowable = a->selectedThrowable;
        for (size_t i = 0; i < 6; ++i) {
            st.throwableCounts[i] = static_cast<uint8_t>(std::min<uint32_t>(255u, a->throwableCounts[i]));
        }
        st.spareArmorPlates = static_cast<uint8_t>(std::min<uint32_t>(255u, a->spareArmorPlates));
        st.c4Charges = static_cast<uint8_t>(std::min<uint32_t>(255u, a->c4Charges));
        st.heldGadget = static_cast<uint8_t>(a->heldGadget);
        st.gadgetCharges = static_cast<uint8_t>(std::min<uint32_t>(255u, a->gadgetCharges));
        uint8_t streakMask = 0;
        if (a->scorestreaksAvailable[0]) streakMask |= 1u << 0;
        if (a->scorestreaksAvailable[1]) streakMask |= 1u << 1;
        if (a->scorestreaksAvailable[2]) streakMask |= 1u << 2;
        if (a->scorestreaksAvailable[3]) streakMask |= 1u << 3;
        st.scorestreakAvailMask = streakMask;
        st.uavRemainingSec = m_sim.ActorUavRemainingSec(*a);
        st.perkMask = a->perkMask;
        st.tacticalBattery = a->tacticalBattery;
        st.abilityCooldown = a->abilityCooldown;
        st.operatorAbility = a->operatorAbility;
        st.abilityActiveTimer = std::max(a->abilityActiveTimer, std::max(a->abilityShieldTimer, a->cloakTimer));
        st.flowMomentum = a->flowMomentum;
        st.stimOverdriveTimer = a->stimOverdriveTimer;
        st.empDisruptedTimer = a->empDisruptedTimer;
        st.killstreak = a->killstreak;
        st.respawnTimer = a->respawnTimer;
        currentStates.push_back(std::move(st));
    }

    const MatchSnapshot simSnap = m_sim.BuildSnapshot();
    engine::networking::WorldSnapshotPacket sharedPkt;
    sharedPkt.serverTick = m_serverTick;
    sharedPkt.remainingTimeSec = simSnap.remainingTimeSeconds;
    sharedPkt.teamScores[0] = simSnap.teamScores[0];
    sharedPkt.teamScores[1] = simSnap.teamScores[1];
    sharedPkt.matchPhase = static_cast<uint8_t>(simSnap.phase);
    sharedPkt.winningTeam = simSnap.winningTeam;
    sharedPkt.winnerActorId = simSnap.winnerActorId;
    sharedPkt.hardpointZoneIndex = simSnap.hardpointZoneIndex;
    sharedPkt.hardpointRotateRemainingSec = simSnap.hardpointRotateRemainingSec;
    sharedPkt.hardpointContested = simSnap.hardpointContested;
    sharedPkt.currentWave = wv.currentWave;
    sharedPkt.buyPhaseRemainingSec = m_sim.BuyPhaseRemainingSec();
    sharedPkt.roundFreezeRemainingSec = m_sim.RoundFreezeRemainingSec();
    sharedPkt.extractionProgress = m_sim.ExtractionProgress();
    sharedPkt.blackoutRemainingSec = wv.blackoutRemainingSec;
    sharedPkt.weatherSquallRemainingSec = wv.weatherSquallRemainingSec;
    sharedPkt.weatherSquallKind = wv.weatherSquallKind;
    sharedPkt.powerSwitchReady = wv.powerSwitchReady;
    sharedPkt.bountyActive = wv.bounty.active;
    sharedPkt.bountyTargetActorId = wv.bounty.targetActorId;
    sharedPkt.bountyRemainingSec = wv.bounty.remainingSec;
    sharedPkt.bountyRewardCredits = wv.bounty.rewardCredits;
    sharedPkt.bannerText = wv.bannerText;
    sharedPkt.bannerTimer = wv.bannerTimer;
    sharedPkt.reconDroneActive = wv.reconDroneActive;
    sharedPkt.reconDronePos = wv.reconDronePos;
    sharedPkt.reconDroneYawDeg = wv.reconDroneYawDeg;
    sharedPkt.reconDroneTeam = wv.reconDroneTeam;

    for (const auto& st : currentStates) {
        sharedPkt.actorDeltas.emplace_back(engine::networking::ActorDeltaMask::All, st);
    }
    for (const auto& kf : simSnap.killFeed) {
        sharedPkt.recentKills.push_back(engine::networking::NetKillFeedEvent{
            kf.killerName, kf.victimName, kf.weaponName, kf.headshot
        });
    }
    sharedPkt.recentVfx = m_pendingVfx;
    sharedPkt.recentAudio = m_pendingAudio;

    for (const auto& z : wv.domZones) {
        sharedPkt.domZones.push_back(engine::networking::NetDomZone{
            z.id, z.name, z.position, z.radius, z.ownerTeam, z.captureProgress
        });
    }
    for (int f = 0; f < 2; ++f) {
        sharedPkt.flags[f] = engine::networking::NetFlagState{
            wv.flags[f].teamId, wv.flags[f].homePosition, wv.flags[f].worldPosition,
            wv.flags[f].carrierActorId, wv.flags[f].atHome
        };
    }
    sharedPkt.sndBomb = engine::networking::NetSndBomb{
        wv.sndBomb.planted, wv.sndBomb.siteIndex, wv.sndBomb.position,
        wv.sndBomb.fuseRemainingSec, wv.sndBomb.plantProgress, wv.sndBomb.defuseProgress
    };
    sharedPkt.tacticalPing = engine::networking::NetTacticalPing{
        wv.tacticalPing.active, wv.tacticalPing.isEnemySpot, wv.tacticalPing.position,
        wv.tacticalPing.remainingSec, wv.tacticalPing.label
    };
    for (const auto& p : wv.worldPickups) {
        sharedPkt.pickups.push_back(engine::networking::NetWorldPickup{
            p.id, static_cast<uint8_t>(p.kind), p.position, p.available, p.oneShotDrop,
            p.weaponId, p.displayName, p.ammoInMag, p.reserveAmmo
        });
    }
    for (const auto& d : wv.destructibles) {
        sharedPkt.destructibles.push_back(engine::networking::NetDestructible{
            d.id, d.kind, d.position, d.halfExtents, d.destroyed, d.doorOpen
        });
    }
    for (const auto& g : wv.deployableGadgets) {
        sharedPkt.deployableGadgets.push_back(engine::networking::NetDeployableGadget{
            g.id, g.ownerActorId, g.ownerTeam, static_cast<uint8_t>(g.kind),
            g.position, g.yawDeg, g.hp, g.maxHp, g.remainingSec, g.empDisabledSec, g.firing
        });
    }
    for (const auto& pr : wv.projectiles) {
        sharedPkt.projectiles.push_back(engine::networking::NetProjectile{
            static_cast<uint8_t>(pr.throwableKind), pr.isStickyC4, pr.stuck, pr.isCrossbowBolt, pr.isRocket, pr.position, pr.forward
        });
    }
    for (const auto& b : wv.activeBullets) {
        sharedPkt.bullets.push_back(engine::networking::NetBullet{
            b.position, b.velocity, static_cast<uint8_t>(b.category), b.rollRad
        });
    }

    for (auto& [peerId, client] : m_clients) {
        if (!client.welcomed) continue;

        engine::networking::WorldSnapshotPacket pkt = sharedPkt;
        pkt.baselineTick = client.lastSentBaseline.empty() ? 0 : (m_serverTick - 1);
        pkt.lastAckedInputSeq = client.lastAckedInputSeq;
        pkt.localFeedback = client.pendingFeedback;

        const auto* basePtr = client.lastSentBaseline.empty() ? nullptr : &client.lastSentBaseline;
        const auto bytes = engine::networking::NetProtocol::EncodeWorldSnapshot(pkt, basePtr);
        m_transport->Send(peerId, bytes.data(), bytes.size(), engine::networking::DeliveryMode::UnreliableSequenced, 0);
        client.lastSentBaseline = currentStates;
        client.pendingFeedback = engine::networking::NetLocalFeedback{};
    }

    m_pendingVfx.clear();
    m_pendingAudio.clear();
}

void ServerMatchSession::VerifyClientTokenAsync(engine::networking::PeerId peerId, const std::string& token) {
    if (m_config.backendUrl.empty() || token.empty()) return;
    const std::string url = engine::networking::HttpClient::JoinUrl(m_config.backendUrl, "/auth/verify");
    nlohmann::json body;
    body["token"] = token;
    const std::vector<std::pair<std::string, std::string>> headers = {
        {"x-server-secret", m_config.serverSecret}
    };
    m_httpClient.PostJsonAsync(url, body.dump(), [this, peerId](engine::networking::HttpResponse resp) {
        if (!resp.Ok()) {
            ENGINE_WARN("Server: token verification HTTP error (status={}): {}", resp.statusCode, resp.error);
            return;
        }
        try {
            const auto j = nlohmann::json::parse(resp.body);
            auto cit = m_clients.find(peerId);
            if (!j.value("valid", false)) {
                RecordAuditEvent(peerId, cit != m_clients.end() ? cit->second.actorId : 0u,
                    engine::core::AuditSeverity::Critical,
                    "InvalidAuthToken",
                    "Backend /auth/verify rejected token");
                return;
            }
            const std::string accountId = j.value("accountId", std::string{});
            const std::string username = j.value("username", std::string{});
            if (cit != m_clients.end() && !accountId.empty()) {
                cit->second.accountId = accountId;
                if (!username.empty()) {
                    if (SimActor* actor = m_sim.FindActor(cit->second.actorId)) {
                        actor->combat.displayName = username;
                    }
                }
                ENGINE_INFO("Server: verified backend account '{}' ({}) for peer {}", username, accountId, peerId);
            }
        } catch (const std::exception& e) {
            ENGINE_WARN("Server: failed to parse /auth/verify response: {}", e.what());
        }
    }, headers, 3000);
}

} // namespace gameplay::game_modes
