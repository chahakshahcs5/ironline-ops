#include "gameplay/game_modes/RemoteClientAuthority.hpp"
#include "gameplay/game_modes/MutatorsCatalog.hpp"
#include "local_match/LocalMatchTags.hpp"
#include "engine/audio/AudioEngine.hpp"
#include "engine/audio/VoiceCodec.hpp"
#include "engine/core/Log.hpp"
#include "engine/physics/PhysicsLayers.hpp"

#include <algorithm>
#include <cmath>

namespace gameplay::game_modes {

using detail::ExtractStaticSurfaceType;
using detail::kStaticSurfaceTag;

bool RemoteClientAuthority::Connect(
    const std::string& host,
    uint16_t port,
    const std::string& playerName,
    const std::string& weaponId,
    const engine::scene::MapConfig& mapConfig,
    const engine::assets::ModelData& mapModel,
    std::unique_ptr<engine::networking::INetworkTransport> transport,
    const std::string& authToken) {
    Disconnect();

    m_playerName = playerName;
    m_weaponId = weaponId;
    m_authToken = authToken;
    m_mapName = mapConfig.displayName;
    m_transport = std::move(transport);

    if (!m_physics.Init()) {
        return false;
    }
    m_physics.CreateStaticCollidersFromModel(mapModel);

    // Register matching static cover boxes and perimeter ladders so prediction & occlusion align with server
    {
        const glm::vec3 center = (mapConfig.boundsMin + mapConfig.boundsMax) * 0.5f;
        const glm::vec3 span = mapConfig.boundsMax - mapConfig.boundsMin;
        const float hx = std::max(20.0f, span.x * 0.5f);
        const float hz = std::max(20.0f, span.z * 0.5f);
        const float rx = std::max(3.5f, span.x * 0.28f);
        const float rz = std::max(3.5f, span.z * 0.25f);

        auto addCoverBox = [&](const glm::vec3& halfExt, const glm::vec3& pos, float yawDeg, uint8_t surfType) {
            const glm::quat q = glm::angleAxis(glm::radians(yawDeg), glm::vec3(0.0f, 1.0f, 0.0f));
            m_physics.CreateBoxBody(
                halfExt, pos, q, engine::physics::Layers::StaticWorld, true,
                kStaticSurfaceTag | static_cast<uint64_t>(surfType));
        };
        addCoverBox(glm::vec3(1.05f, 0.82f, 2.15f), glm::vec3(-hx + 2.6f, 0.82f, 9.2f), 4.0f, 1);
        addCoverBox(glm::vec3(1.05f, 0.88f, 2.15f), glm::vec3(hx - 2.6f, 0.88f, -9.2f), 184.0f, 1);
        addCoverBox(glm::vec3(1.05f, 0.78f, 2.15f), glm::vec3(hx - 2.8f, 0.78f, 10.5f), 174.0f, 1);
        addCoverBox(glm::vec3(0.70f, 0.70f, 1.05f), glm::vec3(-hx + 2.8f, 0.70f, -11.5f), 90.0f, 1);

        const float bx = hx - 4.8f;
        const float bz = hz - 6.2f;
        addCoverBox(glm::vec3(1.15f, 0.52f, 0.45f), glm::vec3(-bx + 4.5f, 0.52f, -bz), 0.0f, 0);
        addCoverBox(glm::vec3(1.15f, 0.52f, 0.45f), glm::vec3(bx - 4.5f, 0.52f, -bz), 180.0f, 0);
        addCoverBox(glm::vec3(1.15f, 0.52f, 0.45f), glm::vec3(-bx + 4.5f, 0.52f, bz), 0.0f, 0);
        addCoverBox(glm::vec3(1.15f, 0.52f, 0.45f), glm::vec3(bx - 4.5f, 0.52f, bz), 180.0f, 0);
        addCoverBox(glm::vec3(0.36f, 0.50f, 0.36f), glm::vec3(-bx, 0.50f, -bz - 1.2f), 20.0f, 1);
        addCoverBox(glm::vec3(0.36f, 0.50f, 0.36f), glm::vec3(bx, 0.50f, -bz - 1.2f), 115.0f, 1);
        addCoverBox(glm::vec3(0.55f, 0.42f, 0.42f), glm::vec3(-bx, 0.42f, bz + 1.1f), 18.0f, 2);
        addCoverBox(glm::vec3(0.55f, 0.42f, 0.42f), glm::vec3(bx, 0.42f, bz + 1.1f), -32.0f, 2);

        const float wallPad = 0.75f;
        const float wallH = std::max(3.2f, mapConfig.boundsMax.y * 0.88f);
        m_ladders.push_back(ClimbableLadder{
            glm::vec3(mapConfig.boundsMin.x + wallPad, 0.05f, center.z - rz * 0.35f),
            glm::vec3(mapConfig.boundsMin.x + wallPad, wallH, center.z - rz * 0.35f),
            glm::vec3(1.0f, 0.0f, 0.0f),
            1.25f
        });
        m_ladders.push_back(ClimbableLadder{
            glm::vec3(mapConfig.boundsMax.x - wallPad, 0.05f, center.z + rz * 0.35f),
            glm::vec3(mapConfig.boundsMax.x - wallPad, wallH, center.z + rz * 0.35f),
            glm::vec3(-1.0f, 0.0f, 0.0f),
            1.25f
        });
        m_jumpPads.push_back(JumpPadState{1u, glm::vec3(center.x - rx * 0.86f, 0.05f, center.z), glm::vec3(4.5f, 11.8f, 0.0f), 1.45f});
        m_jumpPads.push_back(JumpPadState{2u, glm::vec3(center.x + rx * 0.86f, 0.05f, center.z), glm::vec3(-4.5f, 11.8f, 0.0f), 1.45f});
        m_ziplines.push_back(ZiplineState{
            1u,
            glm::vec3(center.x - rx * 0.88f, 0.35f, center.z + rz * 0.22f),
            glm::vec3(center.x + rx * 0.88f, 2.95f, center.z - rz * 0.22f),
            2.1f
        });
        m_hasPowerSwitch = true;
        m_powerSwitchPos = glm::vec3(center.x, 0.05f, center.z - rz * 0.72f);
    }

    m_baseMoveCfg = gameplay::player::CharacterMovementConfig::LoadFromVfs("config/movement.json");
    auto initMoveCfg = m_baseMoveCfg;
    const float opSpeed = std::clamp(m_joinLoadout.operatorSpeedMult, 0.5f, 2.0f);
    initMoveCfg.walkSpeed *= opSpeed;
    initMoveCfg.sprintSpeed *= opSpeed;
    initMoveCfg.crouchSpeed *= opSpeed;
    const glm::vec3 initPos = mapConfig.spawnPoints.empty()
        ? glm::vec3(0.0f, 0.2f, 15.0f)
        : mapConfig.spawnPoints.front().position;
    m_predictedController.Init(m_physics, initPos, initMoveCfg);

    if (!m_transport || !m_transport->Connect(host, port)) {
        Disconnect();
        return false;
    }

    m_helloSent = false;
    m_welcomed = false;
    m_wasLocalAlive = false;
    m_localActorId = 0;
    m_clientTick = 0;
    m_lastServerTick = 0;
    m_elapsedTimeSec = 0.0;
    m_mutatorFlags = 0;
    m_mutatorGravityScale = 1.0f;
    m_mutatorSpeedScale = 1.0f;
    m_mutatorDamageScale = 1.0f;
    m_accumulatedActors.clear();
    m_deathElapsedByActor.clear();
    m_reconciler.Clear();
    m_interpolator.Clear();
    m_pendingNetVfx.clear();
    m_pendingVfxEvents.clear();
    m_pendingAudioEvents.clear();
    m_damagePopups.clear();
    m_localHitNotice = LocalHitNotice{};
    m_localPickupNotice = LocalPickupNotice{};
    m_pendingRecoilPitch = 0.0f;
    m_pendingRecoilYaw = 0.0f;
    m_pendingShotShake = false;
    m_pendingKillImpact = false;
    m_pendingLandingImpact = 0.0f;
    m_voiceTxSeq = 0;
    m_chatHistory.clear();
    m_activeSpeakers.clear();
    m_decodedVoiceEvents.clear();

    ENGINE_INFO("RemoteClientAuthority connecting to {}:{}...", host, port);
    return true;
}

void RemoteClientAuthority::Disconnect() {
    if (m_transport) {
        m_transport->Shutdown();
        m_transport.reset();
    }
    m_predictedController.Shutdown();
    m_physics.Shutdown();
    m_helloSent = false;
    m_welcomed = false;
    m_wasLocalAlive = false;
    m_ladders.clear();
    m_jumpPads.clear();
    m_ziplines.clear();
    m_hasPowerSwitch = false;
    m_accumulatedActors.clear();
    m_deathElapsedByActor.clear();
    m_reconciler.Clear();
    m_interpolator.Clear();
    m_pendingNetVfx.clear();
    m_pendingVfxEvents.clear();
    m_pendingAudioEvents.clear();
    m_damagePopups.clear();
    m_localHitNotice = LocalHitNotice{};
    m_localPickupNotice = LocalPickupNotice{};
    m_pendingRecoilPitch = 0.0f;
    m_pendingRecoilYaw = 0.0f;
    m_pendingShotShake = false;
    m_pendingKillImpact = false;
    m_pendingLandingImpact = 0.0f;
    m_voiceTxSeq = 0;
    m_chatHistory.clear();
    m_activeSpeakers.clear();
    m_decodedVoiceEvents.clear();
}

void RemoteClientAuthority::SubmitLocalInput(const engine::input::PlayerInputCmd& cmd) {
    m_pendingCmd = cmd;
}

uint32_t RemoteClientAuthority::RoundTripTimeMs() const {
    if (!m_transport) return 0;
    return m_transport->GetPeerStats(engine::networking::kInvalidPeerId).roundTripTimeMs;
}

const engine::networking::NetActorState* RemoteClientAuthority::LocalNetState() const {
    for (const auto& a : m_accumulatedActors) {
        if (a.actorId == m_localActorId) return &a;
    }
    return nullptr;
}

bool RemoteClientAuthority::LocalIsAds() const {
    const auto* st = LocalNetState();
    if (!st) return m_pendingCmd.adsHeld;
    if (!st->alive || st->isReloading || st->isDowned) return false;
    return st->isAds || m_pendingCmd.adsHeld;
}

std::vector<engine::networking::NetVfxEvent> RemoteClientAuthority::DrainNetVfxEvents() {
    std::vector<engine::networking::NetVfxEvent> out;
    out.swap(m_pendingNetVfx);
    return out;
}

std::vector<GameplayAudioEvent> RemoteClientAuthority::DrainAudioEvents() {
    std::vector<GameplayAudioEvent> out;
    out.swap(m_pendingAudioEvents);
    return out;
}

std::vector<GameplayVfxEvent> RemoteClientAuthority::DrainVfxEvents() {
    std::vector<GameplayVfxEvent> out;
    out.swap(m_pendingVfxEvents);
    return out;
}

bool RemoteClientAuthority::ConsumeLocalShotShake() {
    const bool s = m_pendingShotShake;
    m_pendingShotShake = false;
    return s;
}

float RemoteClientAuthority::ConsumeLocalLandingImpact() {
    const float v = m_pendingLandingImpact;
    m_pendingLandingImpact = 0.0f;
    return v;
}

bool RemoteClientAuthority::ConsumeLocalKillImpact() {
    const bool k = m_pendingKillImpact;
    m_pendingKillImpact = false;
    return k;
}

bool RemoteClientAuthority::SendCommandPacket(const engine::networking::ClientCommandPacket& pkt) {
    if (!m_transport || !m_welcomed) return false;
    const auto bytes = engine::networking::NetProtocol::EncodeClientCommand(pkt);
    m_transport->Send(
        engine::networking::kInvalidPeerId,
        bytes.data(),
        bytes.size(),
        engine::networking::DeliveryMode::ReliableOrdered,
        1);
    return true;
}

bool RemoteClientAuthority::SendBuyWeapon(const std::string& weaponId) {
    engine::networking::ClientCommandPacket pkt;
    pkt.type = engine::networking::ClientCommandType::BuyWeapon;
    pkt.strArg = weaponId;
    return SendCommandPacket(pkt);
}

bool RemoteClientAuthority::SendBuyArmor(gameplay::combat::ArmorTier tier) {
    engine::networking::ClientCommandPacket pkt;
    pkt.type = engine::networking::ClientCommandType::BuyArmor;
    pkt.u8Arg = static_cast<uint8_t>(tier);
    return SendCommandPacket(pkt);
}

bool RemoteClientAuthority::SendBuyThrowable(ThrowableKind kind) {
    engine::networking::ClientCommandPacket pkt;
    pkt.type = engine::networking::ClientCommandType::BuyThrowable;
    pkt.u8Arg = static_cast<uint8_t>(kind);
    return SendCommandPacket(pkt);
}

bool RemoteClientAuthority::SendBuyAttachment(const std::string& attachmentId) {
    engine::networking::ClientCommandPacket pkt;
    pkt.type = engine::networking::ClientCommandType::BuyAttachment;
    pkt.strArg = attachmentId;
    return SendCommandPacket(pkt);
}

bool RemoteClientAuthority::SendBuyArmorPlate() {
    engine::networking::ClientCommandPacket pkt;
    pkt.type = engine::networking::ClientCommandType::BuyArmorPlate;
    return SendCommandPacket(pkt);
}

bool RemoteClientAuthority::SendBuyC4Satchel() {
    engine::networking::ClientCommandPacket pkt;
    pkt.type = engine::networking::ClientCommandType::BuyC4;
    return SendCommandPacket(pkt);
}

bool RemoteClientAuthority::SendBuyBallisticShield() {
    engine::networking::ClientCommandPacket pkt;
    pkt.type = engine::networking::ClientCommandType::BuyBallisticShield;
    return SendCommandPacket(pkt);
}

bool RemoteClientAuthority::SendBuyGadget(GadgetKind kind) {
    engine::networking::ClientCommandPacket pkt;
    pkt.type = engine::networking::ClientCommandType::BuyGadget;
    pkt.u8Arg = static_cast<uint8_t>(kind);
    return SendCommandPacket(pkt);
}

bool RemoteClientAuthority::SendSetWeapon(const std::string& weaponId) {
    engine::networking::ClientCommandPacket pkt;
    pkt.type = engine::networking::ClientCommandType::SetWeapon;
    pkt.strArg = weaponId;
    return SendCommandPacket(pkt);
}

bool RemoteClientAuthority::SendSetAttachments(const gameplay::weapons::EquippedAttachments& attachments) {
    m_joinLoadout.attachments = attachments;
    engine::networking::ClientCommandPacket pkt;
    pkt.type = engine::networking::ClientCommandType::SetAttachments;
    pkt.attachmentIds = {
        attachments.opticId,
        attachments.barrelId,
        attachments.magazineId,
        attachments.gripId,
        attachments.laserId,
        attachments.ammoId
    };
    return SendCommandPacket(pkt);
}

bool RemoteClientAuthority::SendSetOperator(const std::string& operatorId, uint32_t skinIndex, float speedMult) {
    m_joinLoadout.operatorId = operatorId;
    m_joinLoadout.skinIndex = skinIndex;
    m_joinLoadout.operatorSpeedMult = speedMult;

    auto cfg = m_baseMoveCfg;
    if (HasMutator(m_mutatorFlags, MatchMutatorFlags::LowGravity)) {
        cfg.gravity *= std::clamp(m_mutatorGravityScale < 0.99f ? m_mutatorGravityScale : 0.48f, 0.25f, 1.0f);
        cfg.jumpVelocity *= 1.15f;
    } else if (m_mutatorGravityScale > 0.25f && m_mutatorGravityScale != 1.0f) {
        cfg.gravity *= m_mutatorGravityScale;
    }
    const float opSpeed = std::clamp(m_joinLoadout.operatorSpeedMult, 0.5f, 2.0f);
    cfg.walkSpeed *= opSpeed;
    cfg.sprintSpeed *= opSpeed;
    cfg.crouchSpeed *= opSpeed;
    m_predictedController.SetMovementConfig(cfg);

    engine::networking::ClientCommandPacket pkt;
    pkt.type = engine::networking::ClientCommandType::SetOperator;
    pkt.strArg = operatorId;
    pkt.u32Arg = skinIndex;
    return SendCommandPacket(pkt);
}

bool RemoteClientAuthority::SendSetPerks(uint8_t perkMask) {
    m_joinLoadout.perkMask = perkMask;
    engine::networking::ClientCommandPacket pkt;
    pkt.type = engine::networking::ClientCommandType::SetPerks;
    pkt.u8Arg = perkMask;
    return SendCommandPacket(pkt);
}

void RemoteClientAuthority::ApplyPredictedControllerMultipliers(const engine::networking::NetActorState* localSt) {
    float mult = 1.0f + 0.14f * (localSt ? localSt->flowMomentum : 0.0f);
    if (m_mutatorSpeedScale != 1.0f) {
        mult *= std::clamp(m_mutatorSpeedScale, 0.5f, 2.0f);
    } else if (HasMutator(m_mutatorFlags, MatchMutatorFlags::HyperSpeed)) {
        mult *= 1.38f;
    }
    if (localSt && localSt->stimOverdriveTimer > 0.0f) {
        mult *= 1.18f;
    }
    if (localSt && localSt->empDisruptedTimer > 0.0f) {
        mult *= 0.88f;
    }
    if (localSt && localSt->isCorroded) {
        mult *= 0.78f;
    }
    if (localSt && localSt->isInfected) {
        mult *= 1.22f;
    }
    if (m_latestSnapshot.roundFreezeRemainingSec > 0.0f) {
        mult = 0.0f;
    }
    m_predictedController.SetSpeedMultiplier(mult);
}

void RemoteClientAuthority::PollNetwork() {
    if (!m_transport) return;
    std::vector<engine::networking::NetEvent> events;
    m_transport->PollEvents(events);

    for (const auto& ev : events) {
        if (ev.type == engine::networking::NetEventType::Connected && !m_helloSent) {
            engine::networking::ClientHelloPacket hello;
            hello.playerName = m_playerName;
            hello.authToken = m_authToken.empty() ? "dev-local-session" : m_authToken;
            hello.weaponId = m_weaponId;
            hello.operatorId = m_joinLoadout.operatorId;
            hello.skinIndex = m_joinLoadout.skinIndex;
            hello.opticId = m_joinLoadout.attachments.opticId;
            hello.barrelId = m_joinLoadout.attachments.barrelId;
            hello.magazineId = m_joinLoadout.attachments.magazineId;
            hello.gripId = m_joinLoadout.attachments.gripId;
            hello.laserId = m_joinLoadout.attachments.laserId;
            hello.ammoId = m_joinLoadout.attachments.ammoId;
            hello.perkMask = m_joinLoadout.perkMask;
            const auto bytes = engine::networking::NetProtocol::EncodeClientHello(hello);
            m_transport->Send(engine::networking::kInvalidPeerId, bytes.data(), bytes.size(),
                engine::networking::DeliveryMode::ReliableOrdered, 1);
            m_helloSent = true;
        } else if (ev.type == engine::networking::NetEventType::Disconnected) {
            m_welcomed = false;
            ENGINE_WARN("RemoteClientAuthority: disconnected from server");
        } else if (ev.type == engine::networking::NetEventType::PacketReceived) {
            engine::networking::PacketType pt{};
            if (!engine::networking::NetProtocol::PeekPacketType(ev.payload.data(), ev.payload.size(), pt)) {
                continue;
            }
            if (pt == engine::networking::PacketType::ServerWelcome) {
                engine::networking::ServerWelcomePacket welcome;
                if (engine::networking::NetProtocol::DecodeServerWelcome(ev.payload.data(), ev.payload.size(), welcome)) {
                    m_localActorId = welcome.assignedActorId;
                    m_localTeamId = welcome.assignedTeamId;
                    m_modeId = welcome.modeId;
                    m_modeDisplayName = welcome.modeDisplayName;
                    m_teamBased = welcome.teamBased;
                    m_allowPerspectiveSwitch = welcome.allowPerspectiveSwitch;
                    m_scoreLimit = welcome.scoreLimit;
                    m_mutatorFlags = welcome.mutatorFlags;
                    m_mutatorGravityScale = welcome.mutatorGravityScale;
                    m_mutatorSpeedScale = welcome.mutatorSpeedScale;
                    m_mutatorDamageScale = welcome.mutatorDamageScale;

                    auto cfg = m_baseMoveCfg;
                    if (HasMutator(m_mutatorFlags, MatchMutatorFlags::LowGravity)) {
                        cfg.gravity *= std::clamp(m_mutatorGravityScale < 0.99f ? m_mutatorGravityScale : 0.48f, 0.25f, 1.0f);
                        cfg.jumpVelocity *= 1.15f;
                    } else if (m_mutatorGravityScale > 0.25f && m_mutatorGravityScale != 1.0f) {
                        cfg.gravity *= m_mutatorGravityScale;
                    }
                    const float opSpeed = std::clamp(m_joinLoadout.operatorSpeedMult, 0.5f, 2.0f);
                    cfg.walkSpeed *= opSpeed;
                    cfg.sprintSpeed *= opSpeed;
                    cfg.crouchSpeed *= opSpeed;
                    m_predictedController.SetMovementConfig(cfg);
                    ApplyPredictedControllerMultipliers(nullptr);

                    m_welcomed = true;
                    ENGINE_INFO("Joined server as actor {} (team={}, mode='{}')",
                        m_localActorId, m_localTeamId, m_modeId);
                }
            } else if (pt == engine::networking::PacketType::WorldSnapshot) {
                engine::networking::WorldSnapshotPacket snap;
                if (engine::networking::NetProtocol::DecodeWorldSnapshot(
                        ev.payload.data(), ev.payload.size(), snap, &m_accumulatedActors)) {
                    m_lastServerTick = snap.serverTick;
                    m_latestSnapshot = snap;
                    m_interpolator.PushSnapshot(m_elapsedTimeSec, snap.serverTick, m_accumulatedActors);

                    for (const auto& nv : snap.recentVfx) {
                        if (m_pendingNetVfx.size() < 128) {
                            m_pendingNetVfx.push_back(nv);
                        }
                        if (m_pendingVfxEvents.size() < 128) {
                            GameplayVfxEvent gv;
                            gv.type = static_cast<GameplayVfxType>(nv.type);
                            gv.weaponCategory = static_cast<gameplay::weapons::WeaponCategory>(nv.weaponCategory);
                            gv.isLocal = (nv.actorId != 0 && nv.actorId == m_localActorId);
                            gv.headshot = nv.headshot;
                            gv.armorHit = nv.armorHit;
                            gv.silenced = nv.silenced;
                            gv.surfaceType = nv.surfaceType;
                            gv.ammoKind = nv.ammoKind;
                            gv.actorId = nv.actorId;
                            gv.start = nv.start;
                            gv.end = nv.end;
                            gv.incomingDir = nv.incomingDir;
                            gv.radius = nv.radius;
                            m_pendingVfxEvents.push_back(gv);
                        }
                    }

                    for (const auto& na : snap.recentAudio) {
                        const auto aType = static_cast<GameplayAudioEventType>(na.type);
                        // Local movement audio is predicted zero-latency in Step() so skip server self-echoes
                        if (na.actorId != 0 && na.actorId == m_localActorId &&
                            (aType == GameplayAudioEventType::Footstep ||
                             aType == GameplayAudioEventType::Land ||
                             aType == GameplayAudioEventType::Slide ||
                             aType == GameplayAudioEventType::Jump)) {
                            continue;
                        }
                        if (m_pendingAudioEvents.size() < 128) {
                            GameplayAudioEvent ga;
                            ga.type = aType;
                            ga.weaponCategory = static_cast<gameplay::weapons::WeaponCategory>(na.weaponCategory);
                            ga.surfaceType = na.surfaceType;
                            ga.silenced = na.silenced;
                            ga.actorId = na.actorId;
                            ga.isLocal = (na.actorId != 0 && na.actorId == m_localActorId);
                            ga.position = na.position;
                            m_pendingAudioEvents.push_back(ga);
                        }
                    }

                    const auto& fb = snap.localFeedback;
                    m_pendingRecoilPitch += fb.recoilPitchDeg;
                    m_pendingRecoilYaw += fb.recoilYawDeg;
                    m_pendingShotShake = m_pendingShotShake || fb.shotShake;
                    m_pendingKillImpact = m_pendingKillImpact || fb.killImpact;
                    m_pendingLandingImpact = std::max(m_pendingLandingImpact, fb.landingImpact);

                    if (fb.hasHitNotice) {
                        m_localHitNotice.timer = 0.40f;
                        m_localHitNotice.damage = fb.hitDamage;
                        m_localHitNotice.distance = fb.hitDistance;
                        m_localHitNotice.headshot = fb.hitHeadshot;
                        m_localHitNotice.armorBroken = fb.hitArmorBroken;
                        m_localHitNotice.killed = fb.hitKilled;
                    }
                    if (fb.hasPickupNotice) {
                        m_localPickupNotice.timer = 1.80f;
                        m_localPickupNotice.kind = static_cast<WorldPickupKind>(fb.pickupNoticeKind);
                        m_localPickupNotice.text = fb.pickupNoticeText;
                    }
                    for (const auto& np : fb.newPopups) {
                        if (m_damagePopups.size() >= 24) {
                            m_damagePopups.erase(m_damagePopups.begin());
                        }
                        FloatingDamagePopup pop;
                        pop.id = m_nextPopupId++;
                        pop.worldPos = np.worldPos;
                        pop.damage = np.damage;
                        pop.headshot = np.headshot;
                        pop.armorBroken = np.armorBroken;
                        pop.killed = np.killed;
                        pop.ageSec = 0.0f;
                        pop.maxAgeSec = np.killed ? 1.05f : 0.85f;
                        m_damagePopups.push_back(pop);
                    }

                    // Reconcile local player prediction against server authority
                    if (const auto* localSt = LocalNetState()) {
                        ApplyPredictedControllerMultipliers(localSt);
                        if (!localSt->alive) {
                            m_wasLocalAlive = false;
                            m_predictedController.SetPosition(localSt->position);
                            m_reconciler.Clear();
                        } else if (!m_wasLocalAlive) {
                            m_wasLocalAlive = true;
                            m_predictedController.SetPosition(localSt->position);
                            m_predictedController.SetOrientation(localSt->yawDeg, localSt->pitchDeg);
                            m_reconciler.Clear();
                        } else {
                            m_reconciler.Reconcile(
                                snap.lastAckedInputSeq,
                                localSt->position,
                                localSt->velocity,
                                0.25f,
                                [&](const glm::vec3& pos, const glm::vec3& /*vel*/) {
                                    m_predictedController.SetPosition(pos);
                                },
                                [&](const engine::input::PlayerInputCmd& cmd, glm::vec3& outPos, glm::vec3& outVel) {
                                    m_predictedController.Step(m_physics, cmd, 1.0f / 60.0f);
                                    outPos = m_predictedController.Position();
                                    outVel = m_predictedController.Velocity();
                                });
                        }
                    }
                }
            } else if (pt == engine::networking::PacketType::ChatMessage) {
                engine::networking::ChatMessagePacket cp;
                if (engine::networking::NetProtocol::DecodeChatMessage(ev.payload.data(), ev.payload.size(), cp)) {
                    if (m_chatHistory.size() >= 40) {
                        m_chatHistory.erase(m_chatHistory.begin());
                    }
                    m_chatHistory.push_back(CommChatEntry{
                        cp.senderActorId,
                        cp.senderTeamId,
                        cp.channel,
                        cp.senderName,
                        cp.text,
                        0.0f,
                        cp.senderActorId != 0 && cp.senderActorId == m_localActorId
                    });
                }
            } else if (pt == engine::networking::PacketType::VoiceFrame) {
                engine::networking::VoiceFramePacket vp;
                if (engine::networking::NetProtocol::DecodeVoiceFrame(ev.payload.data(), ev.payload.size(), vp)) {
                    if (m_voiceMuted ||
                        (vp.scope == engine::networking::VoiceScope::Proximity && !m_voiceProximityEnabled)) {
                        continue;
                    }
                    std::vector<int16_t> pcm;
                    if (engine::audio::VoiceCodec::DecodeAdpcmFrame(
                            vp.encodedAudio.data(), vp.encodedAudio.size(), pcm) && !pcm.empty()) {
                        const float rms = engine::audio::VoiceCodec::ComputeRmsLevel(pcm.data(), pcm.size());
                        std::string speakerName = "Player-" + std::to_string(vp.speakerActorId);
                        for (const auto& a : m_accumulatedActors) {
                            if (a.actorId == vp.speakerActorId && !a.displayName.empty()) {
                                speakerName = a.displayName;
                                break;
                            }
                        }
                        bool foundSpeaker = false;
                        for (auto& sp : m_activeSpeakers) {
                            if (sp.actorId == vp.speakerActorId) {
                                sp.teamId = vp.speakerTeamId;
                                sp.displayName = speakerName;
                                sp.scope = vp.scope;
                                sp.remainingSec = 0.40f;
                                sp.rmsLevel = rms;
                                foundSpeaker = true;
                                break;
                            }
                        }
                        if (!foundSpeaker && m_activeSpeakers.size() < 16) {
                            m_activeSpeakers.push_back(ActiveSpeakerInfo{
                                vp.speakerActorId, vp.speakerTeamId, std::move(speakerName), vp.scope, 0.40f, rms
                            });
                        }
                        if (m_audio) {
                            m_audio->PushVoiceFrame(
                                vp.speakerActorId,
                                pcm.data(),
                                pcm.size(),
                                vp.scope == engine::networking::VoiceScope::Proximity,
                                vp.worldPos,
                                1.0f);
                        }
                        if (m_decodedVoiceEvents.size() < 64) {
                            m_decodedVoiceEvents.push_back(DecodedVoiceEvent{
                                vp.speakerActorId,
                                vp.speakerTeamId,
                                vp.scope,
                                vp.sequence,
                                vp.worldPos,
                                std::move(pcm)
                            });
                        }
                    }
                }
            }
        }
    }
}

bool RemoteClientAuthority::SendChatMessage(engine::networking::ChatChannel channel, const std::string& text) {
    if (!m_transport || !m_welcomed || text.empty()) return false;
    engine::networking::ChatMessagePacket pkt;
    pkt.senderActorId = m_localActorId;
    pkt.senderTeamId = m_localTeamId;
    pkt.channel = (channel == engine::networking::ChatChannel::System)
        ? engine::networking::ChatChannel::All
        : channel;
    pkt.senderName = m_playerName;
    pkt.text = text.substr(0, 180);
    const auto bytes = engine::networking::NetProtocol::EncodeChatMessage(pkt);
    m_transport->Send(
        engine::networking::kInvalidPeerId,
        bytes.data(),
        bytes.size(),
        engine::networking::DeliveryMode::ReliableOrdered,
        1);
    return true;
}

bool RemoteClientAuthority::SendVoiceFrame(
    engine::networking::VoiceScope scope,
    const int16_t* pcmSamples,
    size_t sampleCount) {
    if (!m_transport || !m_welcomed || !pcmSamples || sampleCount == 0) return false;
    engine::networking::VoiceFramePacket pkt;
    pkt.speakerActorId = m_localActorId;
    pkt.speakerTeamId = m_localTeamId;
    pkt.scope = scope;
    pkt.sequence = ++m_voiceTxSeq;
    pkt.worldPos = m_predictedController.Position() + glm::vec3(0.0f, m_predictedController.CurrentEyeHeight(), 0.0f);
    if (!engine::audio::VoiceCodec::EncodeAdpcmFrame(pcmSamples, sampleCount, pkt.encodedAudio)) {
        return false;
    }
    const auto bytes = engine::networking::NetProtocol::EncodeVoiceFrame(pkt);
    return m_transport->Send(
        engine::networking::kInvalidPeerId,
        bytes.data(),
        bytes.size(),
        engine::networking::DeliveryMode::UnreliableSequenced,
        2);
}

std::vector<DecodedVoiceEvent> RemoteClientAuthority::DrainDecodedVoiceEvents() {
    std::vector<DecodedVoiceEvent> out;
    out.swap(m_decodedVoiceEvents);
    return out;
}

void RemoteClientAuthority::Step(float fixedDt) {
    ++m_clientTick;
    m_elapsedTimeSec += static_cast<double>(fixedDt);

    for (auto& msg : m_chatHistory) {
        msg.ageSec += fixedDt;
    }
    for (auto it = m_activeSpeakers.begin(); it != m_activeSpeakers.end();) {
        it->remainingSec -= fixedDt;
        if (it->remainingSec <= 0.0f) it = m_activeSpeakers.erase(it);
        else ++it;
    }

    m_pendingRecoilPitch = 0.0f;
    m_pendingRecoilYaw = 0.0f;
    if (m_localHitNotice.timer > 0.0f) {
        m_localHitNotice.timer = std::max(0.0f, m_localHitNotice.timer - fixedDt);
    }
    if (m_localPickupNotice.timer > 0.0f) {
        m_localPickupNotice.timer = std::max(0.0f, m_localPickupNotice.timer - fixedDt);
    }
    for (auto pIt = m_damagePopups.begin(); pIt != m_damagePopups.end();) {
        pIt->ageSec += fixedDt;
        if (pIt->ageSec >= pIt->maxAgeSec) pIt = m_damagePopups.erase(pIt);
        else ++pIt;
    }

    PollNetwork();

    if (!m_welcomed || !m_transport) {
        return;
    }

    const auto* localSt = LocalNetState();
    const bool localAlive = (localSt == nullptr) || localSt->alive;
    if (localAlive) {
        ApplyPredictedControllerMultipliers(localSt);
        engine::input::PlayerInputCmd predCmd = m_pendingCmd;
        predCmd.sprintBlocked = predCmd.fireHeld || predCmd.throwGrenadeHeld || predCmd.firePressed ||
            (localSt && (localSt->isReloading || localSt->isDowned));
        m_localJumpPadCooldown = std::max(0.0f, m_localJumpPadCooldown - fixedDt);
        const auto simEv = m_predictedController.Step(m_physics, predCmd, fixedDt);
        if (m_localJumpPadCooldown <= 0.0f) {
            const glm::vec3 curP = m_predictedController.Position();
            for (const auto& pad : m_jumpPads) {
                const float d = glm::length(glm::vec2(curP.x - pad.position.x, curP.z - pad.position.z));
                if (d <= pad.radius && std::abs(curP.y - pad.position.y) <= 1.3f) {
                    m_localJumpPadCooldown = 0.85f;
                    m_predictedController.ApplyImpulse(pad.launchVelocity);
                    break;
                }
            }
        }

        if (predCmd.moveForward > 0.25f) {
            for (const auto& lad : m_ladders) {
                const glm::vec3 curP = m_predictedController.Position();
                const float horizDist = glm::length(glm::vec2(curP.x - lad.bottomPos.x, curP.z - lad.bottomPos.z));
                if (horizDist <= lad.radius && curP.y < lad.topPos.y + 0.15f) {
                    const float newY = std::min(lad.topPos.y, curP.y + 4.2f * fixedDt);
                    m_predictedController.SetPosition(glm::vec3(curP.x, newY, curP.z));
                    break;
                }
            }
        }

        const auto wCat = localSt
            ? static_cast<gameplay::weapons::WeaponCategory>(localSt->weaponCategory)
            : gameplay::weapons::WeaponCategory::AssaultRifle;
        if (simEv.jumped) {
            m_pendingAudioEvents.push_back(GameplayAudioEvent{
                GameplayAudioEventType::Jump, wCat, m_predictedController.Position(),
                true, false, 0, m_localActorId
            });
        }
        if (simEv.footstepTriggered) {
            uint8_t groundSurf = 0;
            const auto footHit = m_physics.Raycast(
                m_predictedController.Position() + glm::vec3(0.0f, 0.25f, 0.0f),
                glm::vec3(0.0f, -1.0f, 0.0f),
                0.75f,
                (1u << engine::physics::Layers::StaticWorld) | (1u << engine::physics::Layers::DynamicProp));
            if (footHit.hit) {
                groundSurf = ExtractStaticSurfaceType(footHit.userData);
            }
            m_pendingAudioEvents.push_back(GameplayAudioEvent{
                GameplayAudioEventType::Footstep, wCat, m_predictedController.Position(),
                true, false, groundSurf, m_localActorId
            });
        }
        if (simEv.startedSlide) {
            m_pendingAudioEvents.push_back(GameplayAudioEvent{
                GameplayAudioEventType::Slide, wCat, m_predictedController.Position(),
                true, false, 0, m_localActorId
            });
        }
        if (simEv.landed && simEv.landingImpactSpeed > 3.2f) {
            m_pendingLandingImpact = std::max(m_pendingLandingImpact, simEv.landingImpactSpeed);
            m_pendingAudioEvents.push_back(GameplayAudioEvent{
                GameplayAudioEventType::Land, wCat, m_predictedController.Position(),
                true, false, 0, m_localActorId
            });
        }

        m_reconciler.RecordPrediction(
            predCmd,
            m_predictedController.Position(),
            m_predictedController.Velocity());
    }
    m_physics.Step(fixedDt);

    engine::networking::ClientInputPacket pkt;
    pkt.clientTick = m_clientTick;
    pkt.lastReceivedServerTick = m_lastServerTick;
    pkt.clientRttMs = RoundTripTimeMs();
    pkt.cmd = m_pendingCmd;

    const auto bytes = engine::networking::NetProtocol::EncodeClientInput(pkt);
    m_transport->Send(
        engine::networking::kInvalidPeerId,
        bytes.data(),
        bytes.size(),
        engine::networking::DeliveryMode::UnreliableSequenced,
        0);

    for (const auto& st : m_accumulatedActors) {
        if (st.alive) {
            m_deathElapsedByActor[st.actorId] = 0.0f;
        } else {
            m_deathElapsedByActor[st.actorId] += fixedDt;
        }
    }
}

MatchSnapshot RemoteClientAuthority::BuildSnapshot() const {
    MatchSnapshot snap;
    snap.modeId = m_modeId;
    snap.modeName = m_modeDisplayName.empty() ? ("Online (" + m_modeId + ")") : m_modeDisplayName;
    snap.mapName = m_mapName;
    snap.teamBased = m_teamBased;
    snap.allowPerspectiveSwitch = m_allowPerspectiveSwitch;
    snap.phase = static_cast<MatchPhase>(m_latestSnapshot.matchPhase);
    snap.remainingTimeSeconds = m_latestSnapshot.remainingTimeSec;
    snap.scoreLimit = m_scoreLimit;
    snap.teamScores[0] = m_latestSnapshot.teamScores[0];
    snap.teamScores[1] = m_latestSnapshot.teamScores[1];
    snap.winningTeam = m_latestSnapshot.winningTeam;
    snap.winnerActorId = m_latestSnapshot.winnerActorId;
    snap.hardpointZoneIndex = m_latestSnapshot.hardpointZoneIndex;
    snap.hardpointRotateRemainingSec = m_latestSnapshot.hardpointRotateRemainingSec;
    snap.hardpointContested = m_latestSnapshot.hardpointContested;
    snap.roundFreezeRemainingSec = m_latestSnapshot.roundFreezeRemainingSec;
    snap.extractionProgress = m_latestSnapshot.extractionProgress;

    for (const auto& k : m_latestSnapshot.recentKills) {
        gameplay::combat::KillFeedEntry kf;
        kf.killerName = k.killerName;
        kf.victimName = k.victimName;
        kf.weaponName = k.weaponName;
        kf.headshot = k.headshot;
        snap.killFeed.push_back(std::move(kf));
    }

    const auto interpActors = m_interpolator.Sample(m_elapsedTimeSec);
    const auto& sourceList = interpActors.empty() ? m_accumulatedActors : interpActors;

    for (const auto& st : sourceList) {
        ActorSnapshot as;
        as.actorId = st.actorId;
        as.teamId = st.teamId;
        as.isLocalPlayer = (st.actorId == m_localActorId);
        as.isBot = st.isBot;
        as.alive = st.alive;
        as.isCrouching = st.isCrouching;
        as.isSprinting = as.isLocalPlayer ? m_predictedController.IsSprinting() : st.isSprinting;
        as.isReloading = st.isReloading;
        as.isFiring = st.isFiring;
        as.hasBallisticShield = st.hasBallisticShield;
        as.isProne = as.isLocalPlayer ? m_predictedController.IsProne() : st.isProne;
        as.isWallRunning = as.isLocalPlayer ? m_predictedController.IsWallRunning() : st.isWallRunning;
        as.isMantling = as.isLocalPlayer ? m_predictedController.IsMantling() : st.isMantling;
        as.isDowned = st.isDowned;
        as.isCloaked = st.isCloaked;
        as.isCorroded = st.isCorroded;
        as.isInfected = st.isInfected;
        as.isVip = st.isVip;
        as.waveArchetype = st.waveArchetype;
        as.livesRemaining = st.livesRemaining;
        as.isBipodBraced = st.isBipodBraced;
        as.sensorRevealed = st.sensorRevealed;
        as.perkMask = st.perkMask;
        as.suppression = st.suppression;
        as.reviveProgress = st.reviveProgress;
        as.bleedOutRemainingSec = st.bleedOutRemainingSec;
        as.weaponId = st.weaponId;
        if (m_weaponDb) {
            if (const auto* wdef = m_weaponDb->Find(st.weaponId)) {
                as.weaponModelPath = wdef->modelPath;
            }
        }
        as.weaponCategory = st.weaponCategory;
        as.characterSkinIndex = st.skinIndex;
        as.leanAlpha = st.leanAlpha;
        as.planarSpeed = as.isLocalPlayer
            ? m_predictedController.PlanarSpeed()
            : glm::length(glm::vec2(st.velocity.x, st.velocity.z));
        as.isMoving = as.planarSpeed > 0.35f;
        as.displayName = st.displayName;
        as.position = (as.isLocalPlayer && st.alive) ? m_predictedController.Position() : st.position;
        as.yawDeg = (as.isLocalPlayer && st.alive) ? m_predictedController.YawDeg() : st.yawDeg;
        as.pitchDeg = (as.isLocalPlayer && st.alive) ? m_predictedController.PitchDeg() : st.pitchDeg;
        as.health = st.health;
        as.maxHealth = st.maxHealth;
        as.armor = st.armor;
        as.maxArmor = st.maxArmor;
        as.armorTier = st.armorTier;
        as.lastAttackerPos = st.lastAttackerPos;
        as.recentDamageTimer = st.recentDamageTimer;
        const auto dtIt = m_deathElapsedByActor.find(st.actorId);
        as.deathElapsedSec = (!st.alive && dtIt != m_deathElapsedByActor.end()) ? dtIt->second : 0.0f;
        as.kills = st.kills;
        as.deaths = st.deaths;
        as.score = st.score;
        as.credits = st.credits;
        snap.actors.push_back(std::move(as));
    }
    return snap;
}

MatchWorldView RemoteClientAuthority::BuildWorldView() const {
    MatchWorldView wv;
    wv.activeMutatorFlags = m_mutatorFlags;
    wv.currentWave = m_latestSnapshot.currentWave;
    wv.bannerText = m_latestSnapshot.bannerText;
    wv.bannerTimer = m_latestSnapshot.bannerTimer;
    wv.lastHit = m_localHitNotice;
    wv.lastPickupNotice = m_localPickupNotice;
    wv.damagePopups = m_damagePopups;
    wv.ladders = m_ladders;
    wv.jumpPads = m_jumpPads;
    wv.ziplines = m_ziplines;
    wv.powerSwitchPos = m_powerSwitchPos;
    wv.hasPowerSwitch = m_hasPowerSwitch;
    wv.powerSwitchReady = m_latestSnapshot.powerSwitchReady;
    wv.blackoutRemainingSec = m_latestSnapshot.blackoutRemainingSec;
    wv.weatherSquallRemainingSec = m_latestSnapshot.weatherSquallRemainingSec;
    wv.weatherSquallKind = m_latestSnapshot.weatherSquallKind;
    wv.bounty.active = m_latestSnapshot.bountyActive;
    wv.bounty.targetActorId = m_latestSnapshot.bountyTargetActorId;
    wv.bounty.remainingSec = m_latestSnapshot.bountyRemainingSec;
    wv.bounty.rewardCredits = m_latestSnapshot.bountyRewardCredits;
    wv.reconDroneActive = m_latestSnapshot.reconDroneActive;
    wv.reconDronePos = m_latestSnapshot.reconDronePos;
    wv.reconDroneTeam = m_latestSnapshot.reconDroneTeam;
    wv.reconDroneYawDeg = m_latestSnapshot.reconDroneYawDeg;
    wv.bounty.localIsTarget = (wv.bounty.active && wv.bounty.targetActorId == m_localActorId);
    if (wv.bounty.active) {
        for (const auto& a : m_accumulatedActors) {
            if (a.actorId == wv.bounty.targetActorId) {
                wv.bounty.targetName = a.displayName;
                wv.bounty.targetPos = a.position;
                break;
            }
        }
    }

    wv.tacticalPing = TacticalPingState{
        m_latestSnapshot.tacticalPing.active,
        m_latestSnapshot.tacticalPing.isEnemySpot,
        m_latestSnapshot.tacticalPing.position,
        m_latestSnapshot.tacticalPing.remainingSec,
        m_latestSnapshot.tacticalPing.label
    };
    wv.sndBomb = SndBombState{
        m_latestSnapshot.sndBomb.planted,
        m_latestSnapshot.sndBomb.siteIndex,
        m_latestSnapshot.sndBomb.position,
        m_latestSnapshot.sndBomb.fuseRemainingSec,
        m_latestSnapshot.sndBomb.plantProgress,
        m_latestSnapshot.sndBomb.defuseProgress,
        0u, 0u, 0.0f
    };

    wv.domZones.reserve(m_latestSnapshot.domZones.size());
    for (const auto& z : m_latestSnapshot.domZones) {
        wv.domZones.push_back(DominationZoneState{
            z.id, z.name, z.position, z.radius, z.ownerTeam, z.captureProgress
        });
    }
    for (int f = 0; f < 2; ++f) {
        wv.flags[f] = FlagState{
            m_latestSnapshot.flags[f].teamId,
            m_latestSnapshot.flags[f].homePosition,
            m_latestSnapshot.flags[f].worldPosition,
            m_latestSnapshot.flags[f].carrierActorId,
            m_latestSnapshot.flags[f].atHome
        };
    }
    wv.worldPickups.reserve(m_latestSnapshot.pickups.size());
    for (const auto& p : m_latestSnapshot.pickups) {
        wv.worldPickups.push_back(WorldPickupState{
            p.id, static_cast<WorldPickupKind>(p.kind), p.position, p.available, 0.0f, p.oneShotDrop,
            p.weaponId, p.displayName, p.ammoInMag, p.reserveAmmo
        });
    }
    wv.destructibles.reserve(m_latestSnapshot.destructibles.size());
    for (const auto& d : m_latestSnapshot.destructibles) {
        wv.destructibles.push_back(PropVisualState{
            d.id, d.kind, d.position, d.halfExtents, d.destroyed, d.doorOpen
        });
    }
    wv.deployableGadgets.reserve(m_latestSnapshot.deployableGadgets.size());
    for (const auto& g : m_latestSnapshot.deployableGadgets) {
        wv.deployableGadgets.push_back(DeployableGadgetVisualState{
            g.id, g.ownerActorId, g.ownerTeam, static_cast<GadgetKind>(g.kind),
            g.position, g.yawDeg, g.hp, g.maxHp, g.remainingSec, g.empDisabledSec, g.firing
        });
    }
    wv.projectiles.reserve(m_latestSnapshot.projectiles.size());
    for (const auto& pr : m_latestSnapshot.projectiles) {
        wv.projectiles.push_back(ProjectileVisualState{
            static_cast<ThrowableKind>(pr.throwableKind), pr.isStickyC4, pr.stuck, pr.isCrossbowBolt, pr.isRocket, pr.position, pr.forward
        });
    }
    wv.activeBullets.reserve(m_latestSnapshot.bullets.size());
    for (const auto& b : m_latestSnapshot.bullets) {
        wv.activeBullets.push_back(BulletVisualState{
            b.position, b.velocity, static_cast<gameplay::weapons::WeaponCategory>(b.category), b.rollRad
        });
    }

    if (const auto* st = LocalNetState()) {
        auto& loc = wv.local;
        loc.valid = true;
        loc.alive = st->alive;
        loc.activeSlot = st->activeSlot;
        loc.weaponId = st->weaponId;
        loc.weaponDisplayName = st->weaponId;
        loc.weaponCategory = static_cast<gameplay::weapons::WeaponCategory>(st->weaponCategory);
        loc.adsFovDeg = 52.0f;
        loc.scopeMaxZoomX = 1.0f;
        if (m_weaponDb) {
            if (const auto* wdef = m_weaponDb->Find(st->weaponId)) {
                auto eff = (st->activeSlot == 0 && m_attachmentDb)
                    ? m_attachmentDb->ApplyToWeapon(*wdef, m_joinLoadout.attachments)
                    : *wdef;
                loc.weaponDisplayName = eff.displayName;
                loc.weaponModelPath = eff.modelPath;
                loc.weaponCategory = eff.category;
                loc.adsFovDeg = eff.adsFovDeg;
                loc.scopeMaxZoomX = eff.scopeMaxZoomX;
            }
        }
        loc.ammoInMag = st->ammoInMag;
        loc.magazineSize = st->magazineSize;
        loc.reserveAmmo = st->reserveAmmo;
        loc.isReloading = st->isReloading;
        loc.reloadProgress = st->reloadProgress;
        loc.isAds = LocalIsAds();
        loc.recentFireTimer = st->isFiring ? 0.45f : 0.0f;
        loc.respawnTimer = st->respawnTimer;
        loc.lastDamageOrigin = st->lastAttackerPos;
        loc.recentDamageIndicatorTimer = st->recentDamageTimer;
        loc.isCookingGrenade = st->isCookingGrenade;
        loc.grenadeCookRatio = st->grenadeCookRatio;
        for (size_t i = 0; i < 6; ++i) {
            loc.throwableCounts[i] = st->throwableCounts[i];
        }
        loc.selectedThrowable = st->selectedThrowable;
        loc.spareArmorPlates = st->spareArmorPlates;
        loc.c4Charges = st->c4Charges;
        loc.heldGadget = static_cast<GadgetKind>(st->heldGadget);
        loc.gadgetCharges = st->gadgetCharges;
        loc.abilityCooldown = st->abilityCooldown;
        loc.operatorAbility = st->operatorAbility;
        loc.abilityActiveRemainingSec = st->abilityActiveTimer;
        loc.isCloaked = st->isCloaked;
        loc.isCorroded = st->isCorroded;
        loc.isInfected = st->isInfected;
        loc.isVip = st->isVip;
        loc.livesRemaining = st->livesRemaining;
        loc.activeFireMode = st->activeFireMode;
        loc.isBipodBraced = st->isBipodBraced;
        loc.sensorRevealed = st->sensorRevealed;
        {
            const glm::vec3 lpPos = m_predictedController.Position();
            float bestD = 2.4f;
            for (const auto& p : wv.worldPickups) {
                if (!p.available || p.kind != WorldPickupKind::DroppedWeapon || p.weaponId.empty()) continue;
                const float d = glm::length(glm::vec2(lpPos.x - p.position.x, lpPos.z - p.position.z));
                if (d <= bestD && std::abs(lpPos.y - p.position.y) <= 1.9f) {
                    bestD = d;
                    loc.interactPromptText = "[F] SWAP " + p.displayName +
                        " (" + std::to_string(p.ammoInMag) + "/" + std::to_string(p.reserveAmmo) + ")";
                }
            }
            if (loc.interactPromptText.empty() && m_hasPowerSwitch && m_latestSnapshot.powerSwitchReady &&
                glm::length(glm::vec2(lpPos.x - m_powerSwitchPos.x, lpPos.z - m_powerSwitchPos.z)) <= 2.4f) {
                loc.interactPromptText = "[F] CUT ARENA POWER (BLACKOUT)";
            }
            if (loc.interactPromptText.empty()) {
                for (const auto& z : m_ziplines) {
                    if (glm::length(glm::vec2(lpPos.x - z.startPos.x, lpPos.z - z.startPos.z)) <= z.radius ||
                        glm::length(glm::vec2(lpPos.x - z.endPos.x, lpPos.z - z.endPos.z)) <= z.radius) {
                        loc.interactPromptText = "[F] RIDE ZIPLINE";
                        break;
                    }
                }
            }
        }
        loc.flowMomentum = st->flowMomentum;
        loc.stimOverdriveTimer = st->stimOverdriveTimer;
        loc.empDisruptedTimer = st->empDisruptedTimer;
        loc.flashAlpha = std::clamp(st->flashBlindTimer / 2.2f, 0.0f, 0.96f);
        loc.killstreak = st->killstreak;
        loc.scorestreaks.currentKillstreak = st->killstreak;
        loc.scorestreaks.available[0] = (st->scorestreakAvailMask & (1u << 0)) != 0;
        loc.scorestreaks.available[1] = (st->scorestreakAvailMask & (1u << 1)) != 0;
        loc.scorestreaks.available[2] = (st->scorestreakAvailMask & (1u << 2)) != 0;
        loc.scorestreaks.available[3] = (st->scorestreakAvailMask & (1u << 3)) != 0;
        loc.scorestreaks.uavRemainingSec = st->uavRemainingSec;
        loc.scorestreaks.reconDroneRemainingSec =
            (m_latestSnapshot.reconDroneActive && m_latestSnapshot.reconDroneTeam == m_localTeamId) ? 1.0f : 0.0f;
        loc.tacticalBattery = st->tacticalBattery;
        loc.tacticalBatteryLocked = (st->tacticalBattery <= 0.02f || st->empDisruptedTimer > 0.0f);
        loc.perkMask = st->perkMask;
        loc.buyAllowed = st->buyAllowed;
        loc.buyPhaseRemainingSec = m_latestSnapshot.buyPhaseRemainingSec;
    }

    return wv;
}

} // namespace gameplay::game_modes
