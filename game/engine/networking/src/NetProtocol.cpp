#include "engine/networking/NetProtocol.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace engine::networking {

namespace {

class ByteWriter {
public:
    std::vector<uint8_t> buffer;

    void WriteU8(uint8_t v) { buffer.push_back(v); }
    void WriteBool(bool v) { WriteU8(v ? 1u : 0u); }
    void WriteU16(uint16_t v) {
        buffer.push_back(static_cast<uint8_t>(v & 0xFFu));
        buffer.push_back(static_cast<uint8_t>((v >> 8u) & 0xFFu));
    }
    void WriteU32(uint32_t v) {
        for (int i = 0; i < 4; ++i) {
            buffer.push_back(static_cast<uint8_t>((v >> (i * 8)) & 0xFFu));
        }
    }
    void WriteI32(int32_t v) { WriteU32(static_cast<uint32_t>(v)); }
    void WriteF32(float v) {
        uint32_t bits = 0;
        std::memcpy(&bits, &v, sizeof(bits));
        WriteU32(bits);
    }
    void WriteNormU8(float v) {
        WriteU8(static_cast<uint8_t>(std::round(std::clamp(v, 0.0f, 1.0f) * 255.0f)));
    }
    void WriteVec3(const glm::vec3& v) {
        WriteF32(v.x);
        WriteF32(v.y);
        WriteF32(v.z);
    }
    void WriteString(const std::string& s, size_t maxLen = 512) {
        const uint16_t len = static_cast<uint16_t>(std::min(s.size(), maxLen));
        WriteU16(len);
        buffer.insert(buffer.end(), s.begin(), s.begin() + len);
    }
    void WriteBytes(const std::vector<uint8_t>& bytes, size_t maxLen = 512) {
        const uint16_t len = static_cast<uint16_t>(std::min(bytes.size(), maxLen));
        WriteU16(len);
        buffer.insert(buffer.end(), bytes.begin(), bytes.begin() + len);
    }
};

class ByteReader {
public:
    ByteReader(const uint8_t* data, size_t size) : m_data(data), m_size(size) {}

    [[nodiscard]] bool HasBytes(size_t n) const { return m_offset + n <= m_size; }

    bool ReadU8(uint8_t& out) {
        if (!HasBytes(1)) return false;
        out = m_data[m_offset++];
        return true;
    }
    bool ReadBool(bool& out) {
        uint8_t v = 0;
        if (!ReadU8(v)) return false;
        out = (v != 0);
        return true;
    }
    bool ReadU16(uint16_t& out) {
        if (!HasBytes(2)) return false;
        out = static_cast<uint16_t>(m_data[m_offset]) |
              (static_cast<uint16_t>(m_data[m_offset + 1]) << 8u);
        m_offset += 2;
        return true;
    }
    bool ReadU32(uint32_t& out) {
        if (!HasBytes(4)) return false;
        out = 0;
        for (int i = 0; i < 4; ++i) {
            out |= static_cast<uint32_t>(m_data[m_offset + static_cast<size_t>(i)]) << (i * 8);
        }
        m_offset += 4;
        return true;
    }
    bool ReadI32(int32_t& out) {
        uint32_t u = 0;
        if (!ReadU32(u)) return false;
        out = static_cast<int32_t>(u);
        return true;
    }
    bool ReadF32(float& out) {
        uint32_t bits = 0;
        if (!ReadU32(bits)) return false;
        std::memcpy(&out, &bits, sizeof(out));
        return std::isfinite(out);
    }
    bool ReadNormU8(float& out) {
        uint8_t b = 0;
        if (!ReadU8(b)) return false;
        out = static_cast<float>(b) / 255.0f;
        return true;
    }
    bool ReadVec3(glm::vec3& out) {
        return ReadF32(out.x) && ReadF32(out.y) && ReadF32(out.z);
    }
    bool ReadString(std::string& out, size_t maxLen = 512) {
        uint16_t len = 0;
        if (!ReadU16(len) || len > maxLen || !HasBytes(len)) return false;
        out.assign(reinterpret_cast<const char*>(m_data + m_offset), len);
        m_offset += len;
        return true;
    }
    bool ReadBytes(std::vector<uint8_t>& out, size_t maxLen = 512) {
        uint16_t len = 0;
        if (!ReadU16(len) || len == 0 || len > maxLen || !HasBytes(len)) return false;
        out.assign(m_data + m_offset, m_data + m_offset + len);
        m_offset += len;
        return true;
    }

private:
    const uint8_t* m_data;
    size_t m_size;
    size_t m_offset = 0;
};

void WriteHeader(ByteWriter& w, PacketType type) {
    w.WriteU32(kNetProtocolMagic);
    w.WriteU8(static_cast<uint8_t>(type));
}

bool ReadAndCheckHeader(ByteReader& r, PacketType expected) {
    uint32_t magic = 0;
    uint8_t typeRaw = 0;
    if (!r.ReadU32(magic) || !r.ReadU8(typeRaw)) return false;
    return magic == kNetProtocolMagic && typeRaw == static_cast<uint8_t>(expected);
}

uint16_t ComputeActorDeltaMask(const NetActorState& cur, const NetActorState* prev) {
    if (!prev) {
        return ActorDeltaMask::All;
    }
    uint16_t mask = 0;
    if (glm::length(cur.position - prev->position) > 0.001f ||
        glm::length(cur.velocity - prev->velocity) > 0.001f) {
        mask |= ActorDeltaMask::PosVel;
    }
    if (std::abs(cur.yawDeg - prev->yawDeg) > 0.01f ||
        std::abs(cur.pitchDeg - prev->pitchDeg) > 0.01f) {
        mask |= ActorDeltaMask::Aim;
    }
    if (std::abs(cur.health - prev->health) > 0.01f ||
        std::abs(cur.armor - prev->armor) > 0.01f ||
        std::abs(cur.maxHealth - prev->maxHealth) > 0.01f ||
        std::abs(cur.maxArmor - prev->maxArmor) > 0.01f ||
        cur.armorTier != prev->armorTier ||
        std::abs(cur.flashBlindTimer - prev->flashBlindTimer) > 0.02f ||
        std::abs(cur.recentDamageTimer - prev->recentDamageTimer) > 0.02f ||
        glm::length(cur.lastAttackerPos - prev->lastAttackerPos) > 0.05f) {
        mask |= ActorDeltaMask::Vitals;
    }
    if (cur.ammoInMag != prev->ammoInMag ||
        cur.reserveAmmo != prev->reserveAmmo ||
        cur.magazineSize != prev->magazineSize ||
        std::abs(cur.reloadProgress - prev->reloadProgress) > 0.01f) {
        mask |= ActorDeltaMask::Ammo;
    }
    if (cur.kills != prev->kills || cur.deaths != prev->deaths || cur.score != prev->score) {
        mask |= ActorDeltaMask::Score;
    }
    if (cur.alive != prev->alive ||
        cur.isCrouching != prev->isCrouching ||
        cur.isSprinting != prev->isSprinting ||
        cur.isReloading != prev->isReloading ||
        cur.isFiring != prev->isFiring ||
        cur.hasBallisticShield != prev->hasBallisticShield ||
        cur.isProne != prev->isProne ||
        cur.isDowned != prev->isDowned ||
        cur.isWallRunning != prev->isWallRunning ||
        cur.isMantling != prev->isMantling ||
        cur.isCookingGrenade != prev->isCookingGrenade ||
        cur.isAds != prev->isAds ||
        cur.buyAllowed != prev->buyAllowed ||
        cur.isCloaked != prev->isCloaked ||
        cur.isCorroded != prev->isCorroded ||
        cur.isInfected != prev->isInfected ||
        cur.isVip != prev->isVip ||
        cur.waveArchetype != prev->waveArchetype ||
        cur.weaponCategory != prev->weaponCategory ||
        std::abs(cur.leanAlpha - prev->leanAlpha) > 0.03f ||
        std::abs(cur.grenadeCookRatio - prev->grenadeCookRatio) > 0.02f ||
        std::abs(cur.suppression - prev->suppression) > 0.02f ||
        std::abs(cur.reviveProgress - prev->reviveProgress) > 0.02f ||
        std::abs(cur.bleedOutRemainingSec - prev->bleedOutRemainingSec) > 0.05f) {
        mask |= ActorDeltaMask::StatusFlags;
    }
    if (cur.teamId != prev->teamId ||
        cur.isBot != prev->isBot ||
        cur.skinIndex != prev->skinIndex ||
        cur.displayName != prev->displayName) {
        mask |= ActorDeltaMask::NameTeam;
    }
    if (cur.activeSlot != prev->activeSlot ||
        cur.weaponId != prev->weaponId ||
        cur.credits != prev->credits ||
        cur.selectedThrowable != prev->selectedThrowable ||
        cur.throwableCounts != prev->throwableCounts ||
        cur.spareArmorPlates != prev->spareArmorPlates ||
        cur.c4Charges != prev->c4Charges ||
        cur.heldGadget != prev->heldGadget ||
        cur.gadgetCharges != prev->gadgetCharges ||
        cur.scorestreakAvailMask != prev->scorestreakAvailMask ||
        std::abs(cur.uavRemainingSec - prev->uavRemainingSec) > 0.08f ||
        std::abs(cur.abilityCooldown - prev->abilityCooldown) > 0.05f ||
        cur.operatorAbility != prev->operatorAbility ||
        std::abs(cur.abilityActiveTimer - prev->abilityActiveTimer) > 0.05f ||
        cur.livesRemaining != prev->livesRemaining ||
        cur.activeFireMode != prev->activeFireMode ||
        cur.isBipodBraced != prev->isBipodBraced ||
        cur.sensorRevealed != prev->sensorRevealed ||
        std::abs(cur.flowMomentum - prev->flowMomentum) > 0.02f ||
        std::abs(cur.stimOverdriveTimer - prev->stimOverdriveTimer) > 0.05f ||
        std::abs(cur.empDisruptedTimer - prev->empDisruptedTimer) > 0.05f ||
        cur.killstreak != prev->killstreak ||
        std::abs(cur.respawnTimer - prev->respawnTimer) > 0.05f ||
        cur.perkMask != prev->perkMask ||
        std::abs(cur.tacticalBattery - prev->tacticalBattery) > 0.03f) {
        mask |= ActorDeltaMask::LoadoutAndTac;
    }
    return mask;
}

} // namespace

bool NetProtocol::PeekPacketType(const uint8_t* data, size_t size, PacketType& outType) {
    ByteReader r(data, size);
    uint32_t magic = 0;
    uint8_t raw = 0;
    if (!r.ReadU32(magic) || !r.ReadU8(raw) || magic != kNetProtocolMagic) {
        return false;
    }
    outType = static_cast<PacketType>(raw);
    return true;
}

std::vector<uint8_t> NetProtocol::EncodeClientHello(const ClientHelloPacket& pkt) {
    ByteWriter w;
    WriteHeader(w, PacketType::ClientHello);
    w.WriteU16(pkt.protocolVersion);
    w.WriteString(pkt.playerName);
    w.WriteString(pkt.authToken);
    w.WriteString(pkt.weaponId);
    w.WriteString(pkt.operatorId);
    w.WriteU32(pkt.skinIndex);
    w.WriteString(pkt.opticId);
    w.WriteString(pkt.barrelId);
    w.WriteString(pkt.magazineId);
    w.WriteString(pkt.gripId);
    w.WriteString(pkt.laserId);
    w.WriteString(pkt.ammoId);
    w.WriteU8(pkt.perkMask);
    return w.buffer;
}

bool NetProtocol::DecodeClientHello(const uint8_t* data, size_t size, ClientHelloPacket& out) {
    ByteReader r(data, size);
    if (!ReadAndCheckHeader(r, PacketType::ClientHello)) return false;
    return r.ReadU16(out.protocolVersion) &&
           out.protocolVersion == kNetProtocolVersion &&
           r.ReadString(out.playerName) &&
           r.ReadString(out.authToken) &&
           r.ReadString(out.weaponId) &&
           r.ReadString(out.operatorId) &&
           r.ReadU32(out.skinIndex) &&
           r.ReadString(out.opticId) &&
           r.ReadString(out.barrelId) &&
           r.ReadString(out.magazineId) &&
           r.ReadString(out.gripId) &&
           r.ReadString(out.laserId) &&
           r.ReadString(out.ammoId) &&
           r.ReadU8(out.perkMask);
}

std::vector<uint8_t> NetProtocol::EncodeServerWelcome(const ServerWelcomePacket& pkt) {
    ByteWriter w;
    WriteHeader(w, PacketType::ServerWelcome);
    w.WriteU16(pkt.protocolVersion);
    w.WriteU32(pkt.assignedActorId);
    w.WriteU8(pkt.assignedTeamId);
    w.WriteU32(pkt.tickRateHz);
    w.WriteString(pkt.mapConfigPath);
    w.WriteString(pkt.modeId);
    w.WriteString(pkt.modeDisplayName);
    w.WriteBool(pkt.teamBased);
    w.WriteBool(pkt.allowPerspectiveSwitch);
    w.WriteU32(pkt.scoreLimit);
    w.WriteU32(pkt.mutatorFlags);
    w.WriteF32(pkt.mutatorGravityScale);
    w.WriteF32(pkt.mutatorSpeedScale);
    w.WriteF32(pkt.mutatorDamageScale);
    return w.buffer;
}

bool NetProtocol::DecodeServerWelcome(const uint8_t* data, size_t size, ServerWelcomePacket& out) {
    ByteReader r(data, size);
    if (!ReadAndCheckHeader(r, PacketType::ServerWelcome)) return false;
    return r.ReadU16(out.protocolVersion) &&
           out.protocolVersion == kNetProtocolVersion &&
           r.ReadU32(out.assignedActorId) &&
           r.ReadU8(out.assignedTeamId) &&
           r.ReadU32(out.tickRateHz) &&
           r.ReadString(out.mapConfigPath) &&
           r.ReadString(out.modeId) &&
           r.ReadString(out.modeDisplayName) &&
           r.ReadBool(out.teamBased) &&
           r.ReadBool(out.allowPerspectiveSwitch) &&
           r.ReadU32(out.scoreLimit) &&
           r.ReadU32(out.mutatorFlags) &&
           r.ReadF32(out.mutatorGravityScale) &&
           r.ReadF32(out.mutatorSpeedScale) &&
           r.ReadF32(out.mutatorDamageScale);
}

std::vector<uint8_t> NetProtocol::EncodeClientInput(const ClientInputPacket& pkt) {
    ByteWriter w;
    WriteHeader(w, PacketType::ClientInput);
    w.WriteU32(pkt.clientTick);
    w.WriteU32(pkt.lastReceivedServerTick);
    w.WriteU32(pkt.clientRttMs);
    w.WriteU32(pkt.cmd.sequenceId);
    w.WriteU32(pkt.cmd.tickIndex);
    w.WriteF32(pkt.cmd.moveForward);
    w.WriteF32(pkt.cmd.moveRight);
    w.WriteF32(pkt.cmd.lookYawDelta);
    w.WriteF32(pkt.cmd.lookPitchDelta);

    uint32_t flags = 0;
    if (pkt.cmd.jumpHeld) flags |= 1u << 0;
    if (pkt.cmd.jumpPressed) flags |= 1u << 1;
    if (pkt.cmd.crouchHeld) flags |= 1u << 2;
    if (pkt.cmd.sprintHeld) flags |= 1u << 3;
    if (pkt.cmd.fireHeld) flags |= 1u << 4;
    if (pkt.cmd.firePressed) flags |= 1u << 5;
    if (pkt.cmd.adsHeld) flags |= 1u << 6;
    if (pkt.cmd.reloadPressed) flags |= 1u << 7;
    if (pkt.cmd.switchPerspectivePressed) flags |= 1u << 8;
    if (pkt.cmd.throwGrenadePressed) flags |= 1u << 9;
    if (pkt.cmd.interactPressed) flags |= 1u << 10;
    if (pkt.cmd.pronePressed) flags |= 1u << 11;
    if (pkt.cmd.meleePressed) flags |= 1u << 12;
    if (pkt.cmd.abilityPressed) flags |= 1u << 13;
    if (pkt.cmd.cycleThrowablePressed) flags |= 1u << 14;
    if (pkt.cmd.useEquipmentPressed) flags |= 1u << 15;
    if (pkt.cmd.throwGrenadeHeld) flags |= 1u << 16;
    if (pkt.cmd.interactHeld) flags |= 1u << 17;
    if (pkt.cmd.pingPressed) flags |= 1u << 18;
    if (pkt.cmd.holdBreathHeld) flags |= 1u << 19;
    if (pkt.cmd.deployGadgetPressed) flags |= 1u << 20;
    if (pkt.cmd.fireModeTogglePressed) flags |= 1u << 21;
    if (pkt.cmd.dropWeaponPressed) flags |= 1u << 22;
    w.WriteU32(flags);

    w.WriteU8(pkt.cmd.weaponSlot);
    const int8_t quantizedLean = static_cast<int8_t>(std::clamp(pkt.cmd.leanInput, -1.0f, 1.0f) * 127.0f);
    w.WriteU8(static_cast<uint8_t>(quantizedLean));
    w.WriteU8(static_cast<uint8_t>(pkt.cmd.weaponCycleDelta));
    w.WriteU8(pkt.cmd.scorestreakSlot);
    w.WriteU8(pkt.cmd.quickChatSlot);
    w.WriteU8(pkt.cmd.squadOrderSlot);
    return w.buffer;
}

bool NetProtocol::DecodeClientInput(const uint8_t* data, size_t size, ClientInputPacket& out) {
    ByteReader r(data, size);
    if (!ReadAndCheckHeader(r, PacketType::ClientInput)) return false;
    uint32_t flags = 0;
    uint8_t leanByte = 0;
    uint8_t cycleByte = 0;
    if (!r.ReadU32(out.clientTick) ||
        !r.ReadU32(out.lastReceivedServerTick) ||
        !r.ReadU32(out.clientRttMs) ||
        !r.ReadU32(out.cmd.sequenceId) ||
        !r.ReadU32(out.cmd.tickIndex) ||
        !r.ReadF32(out.cmd.moveForward) ||
        !r.ReadF32(out.cmd.moveRight) ||
        !r.ReadF32(out.cmd.lookYawDelta) ||
        !r.ReadF32(out.cmd.lookPitchDelta) ||
        !r.ReadU32(flags) ||
        !r.ReadU8(out.cmd.weaponSlot) ||
        !r.ReadU8(leanByte) ||
        !r.ReadU8(cycleByte) ||
        !r.ReadU8(out.cmd.scorestreakSlot) ||
        !r.ReadU8(out.cmd.quickChatSlot) ||
        !r.ReadU8(out.cmd.squadOrderSlot)) {
        return false;
    }

    out.cmd.jumpHeld = (flags & (1u << 0)) != 0;
    out.cmd.jumpPressed = (flags & (1u << 1)) != 0;
    out.cmd.crouchHeld = (flags & (1u << 2)) != 0;
    out.cmd.sprintHeld = (flags & (1u << 3)) != 0;
    out.cmd.fireHeld = (flags & (1u << 4)) != 0;
    out.cmd.firePressed = (flags & (1u << 5)) != 0;
    out.cmd.adsHeld = (flags & (1u << 6)) != 0;
    out.cmd.reloadPressed = (flags & (1u << 7)) != 0;
    out.cmd.switchPerspectivePressed = (flags & (1u << 8)) != 0;
    out.cmd.throwGrenadePressed = (flags & (1u << 9)) != 0;
    out.cmd.interactPressed = (flags & (1u << 10)) != 0;
    out.cmd.pronePressed = (flags & (1u << 11)) != 0;
    out.cmd.meleePressed = (flags & (1u << 12)) != 0;
    out.cmd.abilityPressed = (flags & (1u << 13)) != 0;
    out.cmd.cycleThrowablePressed = (flags & (1u << 14)) != 0;
    out.cmd.useEquipmentPressed = (flags & (1u << 15)) != 0;
    out.cmd.throwGrenadeHeld = (flags & (1u << 16)) != 0;
    out.cmd.interactHeld = (flags & (1u << 17)) != 0;
    out.cmd.pingPressed = (flags & (1u << 18)) != 0;
    out.cmd.holdBreathHeld = (flags & (1u << 19)) != 0;
    out.cmd.deployGadgetPressed = (flags & (1u << 20)) != 0;
    out.cmd.fireModeTogglePressed = (flags & (1u << 21)) != 0;
    out.cmd.dropWeaponPressed = (flags & (1u << 22)) != 0;
    out.cmd.leanInput = static_cast<float>(static_cast<int8_t>(leanByte)) / 127.0f;
    out.cmd.weaponCycleDelta = static_cast<int8_t>(cycleByte);
    return true;
}

std::vector<uint8_t> NetProtocol::EncodeClientCommand(const ClientCommandPacket& pkt) {
    ByteWriter w;
    WriteHeader(w, PacketType::ClientCommand);
    w.WriteU8(static_cast<uint8_t>(pkt.type));
    w.WriteU8(pkt.u8Arg);
    w.WriteU32(pkt.u32Arg);
    w.WriteString(pkt.strArg);
    for (const auto& s : pkt.attachmentIds) {
        w.WriteString(s);
    }
    return w.buffer;
}

bool NetProtocol::DecodeClientCommand(const uint8_t* data, size_t size, ClientCommandPacket& out) {
    ByteReader r(data, size);
    if (!ReadAndCheckHeader(r, PacketType::ClientCommand)) return false;
    uint8_t t = 0;
    if (!r.ReadU8(t) ||
        t > static_cast<uint8_t>(ClientCommandType::SetPerks) ||
        !r.ReadU8(out.u8Arg) ||
        !r.ReadU32(out.u32Arg) ||
        !r.ReadString(out.strArg)) {
        return false;
    }
    out.type = static_cast<ClientCommandType>(t);
    for (auto& s : out.attachmentIds) {
        if (!r.ReadString(s)) return false;
    }
    return true;
}

std::vector<uint8_t> NetProtocol::EncodeChatMessage(const ChatMessagePacket& pkt) {
    ByteWriter w;
    WriteHeader(w, PacketType::ChatMessage);
    w.WriteU32(pkt.senderActorId);
    w.WriteU8(pkt.senderTeamId);
    w.WriteU8(static_cast<uint8_t>(pkt.channel));
    w.WriteString(pkt.senderName, 48);
    w.WriteString(pkt.text, 180);
    return w.buffer;
}

bool NetProtocol::DecodeChatMessage(const uint8_t* data, size_t size, ChatMessagePacket& out) {
    ByteReader r(data, size);
    if (!ReadAndCheckHeader(r, PacketType::ChatMessage)) return false;
    uint8_t ch = 0;
    if (!r.ReadU32(out.senderActorId) ||
        !r.ReadU8(out.senderTeamId) ||
        !r.ReadU8(ch) ||
        ch > static_cast<uint8_t>(ChatChannel::System) ||
        !r.ReadString(out.senderName, 48) ||
        !r.ReadString(out.text, 180)) {
        return false;
    }
    out.channel = static_cast<ChatChannel>(ch);
    return true;
}

std::vector<uint8_t> NetProtocol::EncodeVoiceFrame(const VoiceFramePacket& pkt) {
    ByteWriter w;
    WriteHeader(w, PacketType::VoiceFrame);
    w.WriteU32(pkt.speakerActorId);
    w.WriteU8(pkt.speakerTeamId);
    w.WriteU8(static_cast<uint8_t>(pkt.scope));
    w.WriteU32(pkt.sequence);
    w.WriteVec3(pkt.worldPos);
    w.WriteBytes(pkt.encodedAudio, 512);
    return w.buffer;
}

bool NetProtocol::DecodeVoiceFrame(const uint8_t* data, size_t size, VoiceFramePacket& out) {
    ByteReader r(data, size);
    if (!ReadAndCheckHeader(r, PacketType::VoiceFrame)) return false;
    uint8_t sc = 0;
    if (!r.ReadU32(out.speakerActorId) ||
        !r.ReadU8(out.speakerTeamId) ||
        !r.ReadU8(sc) ||
        sc > static_cast<uint8_t>(VoiceScope::Proximity) ||
        !r.ReadU32(out.sequence) ||
        !r.ReadVec3(out.worldPos) ||
        !r.ReadBytes(out.encodedAudio, 512)) {
        return false;
    }
    out.scope = static_cast<VoiceScope>(sc);
    return true;
}

std::vector<uint8_t> NetProtocol::EncodeWorldSnapshot(
    const WorldSnapshotPacket& pkt,
    const std::vector<NetActorState>* baselineActors) {
    ByteWriter w;
    WriteHeader(w, PacketType::WorldSnapshot);
    w.WriteU32(pkt.serverTick);
    w.WriteU32(pkt.baselineTick);
    w.WriteU32(pkt.lastAckedInputSeq);
    w.WriteF32(pkt.remainingTimeSec);
    w.WriteU32(pkt.teamScores[0]);
    w.WriteU32(pkt.teamScores[1]);
    w.WriteU8(pkt.matchPhase);
    w.WriteI32(pkt.winningTeam);
    w.WriteU32(pkt.winnerActorId);
    w.WriteI32(pkt.hardpointZoneIndex);
    w.WriteF32(pkt.hardpointRotateRemainingSec);
    w.WriteBool(pkt.hardpointContested);
    w.WriteU32(pkt.currentWave);
    w.WriteF32(pkt.buyPhaseRemainingSec);
    w.WriteF32(pkt.roundFreezeRemainingSec);
    w.WriteF32(pkt.extractionProgress);
    w.WriteF32(pkt.blackoutRemainingSec);
    w.WriteF32(pkt.weatherSquallRemainingSec);
    w.WriteU8(pkt.weatherSquallKind);
    w.WriteBool(pkt.powerSwitchReady);
    w.WriteBool(pkt.bountyActive);
    w.WriteU32(pkt.bountyTargetActorId);
    w.WriteF32(pkt.bountyRemainingSec);
    w.WriteU32(pkt.bountyRewardCredits);
    w.WriteString(pkt.bannerText);
    w.WriteF32(pkt.bannerTimer);
    w.WriteBool(pkt.reconDroneActive);
    if (pkt.reconDroneActive) {
        w.WriteVec3(pkt.reconDronePos);
        w.WriteF32(pkt.reconDroneYawDeg);
        w.WriteU8(pkt.reconDroneTeam);
    }

    std::vector<std::pair<uint16_t, const NetActorState*>> toWrite;
    toWrite.reserve(pkt.actorDeltas.size());
    for (const auto& [givenMask, st] : pkt.actorDeltas) {
        const NetActorState* basePtr = nullptr;
        if (baselineActors) {
            for (const auto& b : *baselineActors) {
                if (b.actorId == st.actorId) {
                    basePtr = &b;
                    break;
                }
            }
        }
        const uint16_t mask = baselineActors
            ? ComputeActorDeltaMask(st, basePtr)
            : givenMask;
        toWrite.emplace_back(mask, &st);
    }

    w.WriteU16(static_cast<uint16_t>(std::min<size_t>(toWrite.size(), 64)));
    for (size_t i = 0; i < toWrite.size() && i < 64; ++i) {
        const uint16_t mask = toWrite[i].first;
        const NetActorState& st = *toWrite[i].second;
        w.WriteU32(st.actorId);
        w.WriteU16(mask);

        if (mask & ActorDeltaMask::NameTeam) {
            w.WriteU8(st.teamId);
            w.WriteBool(st.isBot);
            w.WriteU8(st.skinIndex);
            w.WriteString(st.displayName);
        }
        if (mask & ActorDeltaMask::StatusFlags) {
            uint8_t flags = 0;
            if (st.alive) flags |= 1u << 0;
            if (st.isCrouching) flags |= 1u << 1;
            if (st.isSprinting) flags |= 1u << 2;
            if (st.isReloading) flags |= 1u << 3;
            if (st.isFiring) flags |= 1u << 4;
            if (st.hasBallisticShield) flags |= 1u << 5;
            if (st.isProne) flags |= 1u << 6;
            if (st.isDowned) flags |= 1u << 7;
            w.WriteU8(flags);

            uint8_t extFlags = 0;
            if (st.isWallRunning) extFlags |= 1u << 0;
            if (st.isMantling) extFlags |= 1u << 1;
            if (st.isCookingGrenade) extFlags |= 1u << 2;
            if (st.isAds) extFlags |= 1u << 3;
            if (st.buyAllowed) extFlags |= 1u << 4;
            if (st.isCloaked) extFlags |= 1u << 5;
            if (st.isCorroded) extFlags |= 1u << 6;
            if (st.isInfected) extFlags |= 1u << 7;
            w.WriteU8(extFlags);

            w.WriteU8(st.weaponCategory);
            w.WriteU8(static_cast<uint8_t>((st.waveArchetype & 0x0Fu) | (st.isVip ? 0x10u : 0x00u)));
            const int8_t leanByte = static_cast<int8_t>(std::clamp(st.leanAlpha, -1.0f, 1.0f) * 127.0f);
            w.WriteU8(static_cast<uint8_t>(leanByte));
            w.WriteNormU8(st.grenadeCookRatio);
            w.WriteNormU8(st.suppression);
            w.WriteNormU8(st.reviveProgress);
            w.WriteF32(st.bleedOutRemainingSec);
        }
        if (mask & ActorDeltaMask::PosVel) {
            w.WriteVec3(st.position);
            w.WriteVec3(st.velocity);
        }
        if (mask & ActorDeltaMask::Aim) {
            w.WriteF32(st.yawDeg);
            w.WriteF32(st.pitchDeg);
        }
        if (mask & ActorDeltaMask::Vitals) {
            w.WriteF32(st.health);
            w.WriteF32(st.armor);
            w.WriteF32(st.maxHealth);
            w.WriteF32(st.maxArmor);
            w.WriteU8(st.armorTier);
            w.WriteF32(st.flashBlindTimer);
            w.WriteF32(st.recentDamageTimer);
            w.WriteVec3(st.lastAttackerPos);
        }
        if (mask & ActorDeltaMask::Ammo) {
            w.WriteU32(st.ammoInMag);
            w.WriteU32(st.reserveAmmo);
            w.WriteU32(st.magazineSize);
            w.WriteF32(st.reloadProgress);
        }
        if (mask & ActorDeltaMask::Score) {
            w.WriteU32(st.kills);
            w.WriteU32(st.deaths);
            w.WriteU32(st.score);
        }
        if (mask & ActorDeltaMask::LoadoutAndTac) {
            w.WriteU8(st.activeSlot);
            w.WriteString(st.weaponId);
            w.WriteI32(st.credits);
            w.WriteU8(st.selectedThrowable);
            for (uint8_t c : st.throwableCounts) {
                w.WriteU8(c);
            }
            w.WriteU8(st.spareArmorPlates);
            w.WriteU8(st.c4Charges);
            w.WriteU8(st.heldGadget);
            w.WriteU8(st.gadgetCharges);
            w.WriteU8(st.scorestreakAvailMask);
            w.WriteF32(st.uavRemainingSec);
            w.WriteF32(st.abilityCooldown);
            w.WriteU8(st.operatorAbility);
            w.WriteF32(st.abilityActiveTimer);
            w.WriteU8(static_cast<uint8_t>(st.livesRemaining));
            w.WriteU8(st.activeFireMode);
            uint8_t tacBits = 0;
            if (st.isBipodBraced) tacBits |= 1u << 0;
            if (st.sensorRevealed) tacBits |= 1u << 1;
            w.WriteU8(tacBits);
            w.WriteF32(st.flowMomentum);
            w.WriteF32(st.stimOverdriveTimer);
            w.WriteF32(st.empDisruptedTimer);
            w.WriteU32(st.killstreak);
            w.WriteF32(st.respawnTimer);
            w.WriteU8(st.perkMask);
            w.WriteF32(st.tacticalBattery);
        }
    }

    w.WriteU8(static_cast<uint8_t>(std::min<size_t>(pkt.recentKills.size(), 16)));
    for (size_t i = 0; i < pkt.recentKills.size() && i < 16; ++i) {
        const auto& k = pkt.recentKills[i];
        w.WriteString(k.killerName);
        w.WriteString(k.victimName);
        w.WriteString(k.weaponName);
        w.WriteBool(k.headshot);
    }

    w.WriteU8(static_cast<uint8_t>(std::min<size_t>(pkt.recentVfx.size(), 48)));
    for (size_t i = 0; i < pkt.recentVfx.size() && i < 48; ++i) {
        const auto& v = pkt.recentVfx[i];
        w.WriteU8(v.type);
        w.WriteU8(v.weaponCategory);
        uint8_t vflags = 0;
        if (v.headshot) vflags |= 1u << 0;
        if (v.silenced) vflags |= 1u << 1;
        if (v.armorHit) vflags |= 1u << 2;
        w.WriteU8(vflags);
        w.WriteU8(v.surfaceType);
        w.WriteU8(v.ammoKind);
        w.WriteU32(v.actorId);
        w.WriteVec3(v.start);
        w.WriteVec3(v.end);
        w.WriteVec3(v.incomingDir);
        w.WriteF32(v.radius);
    }

    w.WriteU8(static_cast<uint8_t>(std::min<size_t>(pkt.recentAudio.size(), 48)));
    for (size_t i = 0; i < pkt.recentAudio.size() && i < 48; ++i) {
        const auto& a = pkt.recentAudio[i];
        w.WriteU8(a.type);
        w.WriteU8(a.weaponCategory);
        w.WriteU8(a.surfaceType);
        w.WriteBool(a.silenced);
        w.WriteU32(a.actorId);
        w.WriteVec3(a.position);
    }

    w.WriteU8(static_cast<uint8_t>(std::min<size_t>(pkt.domZones.size(), 16)));
    for (size_t i = 0; i < pkt.domZones.size() && i < 16; ++i) {
        const auto& z = pkt.domZones[i];
        w.WriteString(z.id);
        w.WriteString(z.name);
        w.WriteVec3(z.position);
        w.WriteF32(z.radius);
        w.WriteI32(z.ownerTeam);
        w.WriteF32(z.captureProgress);
    }

    for (int f = 0; f < 2; ++f) {
        w.WriteU8(pkt.flags[f].teamId);
        w.WriteVec3(pkt.flags[f].homePosition);
        w.WriteVec3(pkt.flags[f].worldPosition);
        w.WriteU32(pkt.flags[f].carrierActorId);
        w.WriteBool(pkt.flags[f].atHome);
    }

    w.WriteBool(pkt.sndBomb.planted);
    w.WriteI32(pkt.sndBomb.siteIndex);
    w.WriteVec3(pkt.sndBomb.position);
    w.WriteF32(pkt.sndBomb.fuseRemainingSec);
    w.WriteF32(pkt.sndBomb.plantProgress);
    w.WriteF32(pkt.sndBomb.defuseProgress);

    w.WriteBool(pkt.tacticalPing.active);
    w.WriteBool(pkt.tacticalPing.isEnemySpot);
    w.WriteVec3(pkt.tacticalPing.position);
    w.WriteF32(pkt.tacticalPing.remainingSec);
    w.WriteString(pkt.tacticalPing.label);

    w.WriteU8(static_cast<uint8_t>(std::min<size_t>(pkt.pickups.size(), 48)));
    for (size_t i = 0; i < pkt.pickups.size() && i < 48; ++i) {
        const auto& p = pkt.pickups[i];
        w.WriteU32(p.id);
        w.WriteU8(p.kind);
        w.WriteVec3(p.position);
        w.WriteBool(p.available);
        w.WriteBool(p.oneShotDrop);
        if (p.kind == 9u) {
            w.WriteString(p.weaponId);
            w.WriteString(p.displayName);
            w.WriteU32(p.ammoInMag);
            w.WriteU32(p.reserveAmmo);
        }
    }

    w.WriteU8(static_cast<uint8_t>(std::min<size_t>(pkt.destructibles.size(), 32)));
    for (size_t i = 0; i < pkt.destructibles.size() && i < 32; ++i) {
        const auto& d = pkt.destructibles[i];
        w.WriteU32(d.id);
        w.WriteU8(d.kind);
        w.WriteVec3(d.position);
        w.WriteVec3(d.halfExtents);
        w.WriteBool(d.destroyed);
        w.WriteBool(d.doorOpen);
    }

    w.WriteU8(static_cast<uint8_t>(std::min<size_t>(pkt.deployableGadgets.size(), 24)));
    for (size_t i = 0; i < pkt.deployableGadgets.size() && i < 24; ++i) {
        const auto& g = pkt.deployableGadgets[i];
        w.WriteU32(g.id);
        w.WriteU32(g.ownerActorId);
        w.WriteU8(g.ownerTeam);
        w.WriteU8(g.kind);
        w.WriteVec3(g.position);
        w.WriteF32(g.yawDeg);
        w.WriteF32(g.hp);
        w.WriteF32(g.maxHp);
        w.WriteF32(g.remainingSec);
        w.WriteF32(g.empDisabledSec);
        w.WriteBool(g.firing);
    }

    w.WriteU8(static_cast<uint8_t>(std::min<size_t>(pkt.projectiles.size(), 32)));
    for (size_t i = 0; i < pkt.projectiles.size() && i < 32; ++i) {
        const auto& pr = pkt.projectiles[i];
        w.WriteU8(pr.throwableKind);
        w.WriteBool(pr.isStickyC4);
        w.WriteBool(pr.stuck);
        w.WriteBool(pr.isCrossbowBolt);
        w.WriteBool(pr.isRocket);
        w.WriteVec3(pr.position);
        w.WriteVec3(pr.forward);
    }

    w.WriteU8(static_cast<uint8_t>(std::min<size_t>(pkt.bullets.size(), 64)));
    for (size_t i = 0; i < pkt.bullets.size() && i < 64; ++i) {
        const auto& b = pkt.bullets[i];
        w.WriteVec3(b.position);
        w.WriteVec3(b.velocity);
        w.WriteU8(b.category);
        w.WriteF32(b.rollRad);
    }

    const auto& fb = pkt.localFeedback;
    w.WriteBool(fb.hasHitNotice);
    if (fb.hasHitNotice) {
        w.WriteF32(fb.hitDamage);
        w.WriteF32(fb.hitDistance);
        w.WriteBool(fb.hitHeadshot);
        w.WriteBool(fb.hitArmorBroken);
        w.WriteBool(fb.hitKilled);
    }
    w.WriteBool(fb.hasPickupNotice);
    if (fb.hasPickupNotice) {
        w.WriteU8(fb.pickupNoticeKind);
        w.WriteString(fb.pickupNoticeText);
    }
    w.WriteF32(fb.recoilPitchDeg);
    w.WriteF32(fb.recoilYawDeg);
    w.WriteBool(fb.shotShake);
    w.WriteBool(fb.killImpact);
    w.WriteF32(fb.landingImpact);

    w.WriteU8(static_cast<uint8_t>(std::min<size_t>(fb.newPopups.size(), 24)));
    for (size_t i = 0; i < fb.newPopups.size() && i < 24; ++i) {
        const auto& pop = fb.newPopups[i];
        w.WriteVec3(pop.worldPos);
        w.WriteF32(pop.damage);
        w.WriteBool(pop.headshot);
        w.WriteBool(pop.armorBroken);
        w.WriteBool(pop.killed);
    }

    return w.buffer;
}

bool NetProtocol::DecodeWorldSnapshot(
    const uint8_t* data,
    size_t size,
    WorldSnapshotPacket& outPkt,
    std::vector<NetActorState>* inOutAccumulatedActors) {
    ByteReader r(data, size);
    if (!ReadAndCheckHeader(r, PacketType::WorldSnapshot)) return false;

    if (!r.ReadU32(outPkt.serverTick) ||
        !r.ReadU32(outPkt.baselineTick) ||
        !r.ReadU32(outPkt.lastAckedInputSeq) ||
        !r.ReadF32(outPkt.remainingTimeSec) ||
        !r.ReadU32(outPkt.teamScores[0]) ||
        !r.ReadU32(outPkt.teamScores[1]) ||
        !r.ReadU8(outPkt.matchPhase) ||
        !r.ReadI32(outPkt.winningTeam) ||
        !r.ReadU32(outPkt.winnerActorId) ||
        !r.ReadI32(outPkt.hardpointZoneIndex) ||
        !r.ReadF32(outPkt.hardpointRotateRemainingSec) ||
        !r.ReadBool(outPkt.hardpointContested) ||
        !r.ReadU32(outPkt.currentWave) ||
        !r.ReadF32(outPkt.buyPhaseRemainingSec) ||
        !r.ReadF32(outPkt.roundFreezeRemainingSec) ||
        !r.ReadF32(outPkt.extractionProgress) ||
        !r.ReadF32(outPkt.blackoutRemainingSec) ||
        !r.ReadF32(outPkt.weatherSquallRemainingSec) ||
        !r.ReadU8(outPkt.weatherSquallKind) ||
        !r.ReadBool(outPkt.powerSwitchReady) ||
        !r.ReadBool(outPkt.bountyActive) ||
        !r.ReadU32(outPkt.bountyTargetActorId) ||
        !r.ReadF32(outPkt.bountyRemainingSec) ||
        !r.ReadU32(outPkt.bountyRewardCredits) ||
        !r.ReadString(outPkt.bannerText) ||
        !r.ReadF32(outPkt.bannerTimer) ||
        !r.ReadBool(outPkt.reconDroneActive)) {
        return false;
    }
    if (outPkt.reconDroneActive) {
        if (!r.ReadVec3(outPkt.reconDronePos) ||
            !r.ReadF32(outPkt.reconDroneYawDeg) ||
            !r.ReadU8(outPkt.reconDroneTeam)) {
            return false;
        }
    }

    uint16_t actorCount = 0;
    if (!r.ReadU16(actorCount) || actorCount > 64) return false;
    outPkt.actorDeltas.clear();
    outPkt.actorDeltas.reserve(actorCount);

    std::vector<uint32_t> activeIds;
    activeIds.reserve(actorCount);

    for (uint16_t i = 0; i < actorCount; ++i) {
        uint32_t actorId = 0;
        uint16_t mask = 0;
        if (!r.ReadU32(actorId) || !r.ReadU16(mask)) return false;
        activeIds.push_back(actorId);

        NetActorState st{};
        st.actorId = actorId;
        if (inOutAccumulatedActors) {
            for (const auto& existing : *inOutAccumulatedActors) {
                if (existing.actorId == actorId) {
                    st = existing;
                    break;
                }
            }
        }

        if (mask & ActorDeltaMask::NameTeam) {
            if (!r.ReadU8(st.teamId) ||
                !r.ReadBool(st.isBot) ||
                !r.ReadU8(st.skinIndex) ||
                !r.ReadString(st.displayName)) {
                return false;
            }
        }
        if (mask & ActorDeltaMask::StatusFlags) {
            uint8_t flags = 0;
            uint8_t extFlags = 0;
            uint8_t leanByte = 0;
            uint8_t roleByte = 0;
            if (!r.ReadU8(flags) ||
                !r.ReadU8(extFlags) ||
                !r.ReadU8(st.weaponCategory) ||
                !r.ReadU8(roleByte) ||
                !r.ReadU8(leanByte) ||
                !r.ReadNormU8(st.grenadeCookRatio) ||
                !r.ReadNormU8(st.suppression) ||
                !r.ReadNormU8(st.reviveProgress) ||
                !r.ReadF32(st.bleedOutRemainingSec)) {
                return false;
            }
            st.waveArchetype = static_cast<uint8_t>(roleByte & 0x0Fu);
            st.isVip = (roleByte & 0x10u) != 0;
            st.alive = (flags & (1u << 0)) != 0;
            st.isCrouching = (flags & (1u << 1)) != 0;
            st.isSprinting = (flags & (1u << 2)) != 0;
            st.isReloading = (flags & (1u << 3)) != 0;
            st.isFiring = (flags & (1u << 4)) != 0;
            st.hasBallisticShield = (flags & (1u << 5)) != 0;
            st.isProne = (flags & (1u << 6)) != 0;
            st.isDowned = (flags & (1u << 7)) != 0;

            st.isWallRunning = (extFlags & (1u << 0)) != 0;
            st.isMantling = (extFlags & (1u << 1)) != 0;
            st.isCookingGrenade = (extFlags & (1u << 2)) != 0;
            st.isAds = (extFlags & (1u << 3)) != 0;
            st.buyAllowed = (extFlags & (1u << 4)) != 0;
            st.isCloaked = (extFlags & (1u << 5)) != 0;
            st.isCorroded = (extFlags & (1u << 6)) != 0;
            st.isInfected = (extFlags & (1u << 7)) != 0;
            st.leanAlpha = static_cast<float>(static_cast<int8_t>(leanByte)) / 127.0f;
        }
        if (mask & ActorDeltaMask::PosVel) {
            if (!r.ReadVec3(st.position) || !r.ReadVec3(st.velocity)) return false;
        }
        if (mask & ActorDeltaMask::Aim) {
            if (!r.ReadF32(st.yawDeg) || !r.ReadF32(st.pitchDeg)) return false;
        }
        if (mask & ActorDeltaMask::Vitals) {
            if (!r.ReadF32(st.health) ||
                !r.ReadF32(st.armor) ||
                !r.ReadF32(st.maxHealth) ||
                !r.ReadF32(st.maxArmor) ||
                !r.ReadU8(st.armorTier) ||
                !r.ReadF32(st.flashBlindTimer) ||
                !r.ReadF32(st.recentDamageTimer) ||
                !r.ReadVec3(st.lastAttackerPos)) {
                return false;
            }
        }
        if (mask & ActorDeltaMask::Ammo) {
            if (!r.ReadU32(st.ammoInMag) ||
                !r.ReadU32(st.reserveAmmo) ||
                !r.ReadU32(st.magazineSize) ||
                !r.ReadF32(st.reloadProgress)) {
                return false;
            }
        }
        if (mask & ActorDeltaMask::Score) {
            if (!r.ReadU32(st.kills) || !r.ReadU32(st.deaths) || !r.ReadU32(st.score)) return false;
        }
        if (mask & ActorDeltaMask::LoadoutAndTac) {
            if (!r.ReadU8(st.activeSlot) ||
                !r.ReadString(st.weaponId) ||
                !r.ReadI32(st.credits) ||
                !r.ReadU8(st.selectedThrowable)) {
                return false;
            }
            for (uint8_t& c : st.throwableCounts) {
                if (!r.ReadU8(c)) return false;
            }
            if (!r.ReadU8(st.spareArmorPlates) ||
                !r.ReadU8(st.c4Charges) ||
                !r.ReadU8(st.heldGadget) ||
                !r.ReadU8(st.gadgetCharges) ||
                !r.ReadU8(st.scorestreakAvailMask) ||
                !r.ReadF32(st.uavRemainingSec) ||
                !r.ReadF32(st.abilityCooldown) ||
                !r.ReadU8(st.operatorAbility) ||
                !r.ReadF32(st.abilityActiveTimer) ||
                !([&]() { uint8_t lb = 255; const bool ok = r.ReadU8(lb); st.livesRemaining = static_cast<int8_t>(lb); return ok; }()) ||
                !r.ReadU8(st.activeFireMode) ||
                !([&]() { uint8_t tb = 0; const bool ok = r.ReadU8(tb); st.isBipodBraced = (tb & 1u) != 0; st.sensorRevealed = (tb & 2u) != 0; return ok; }()) ||
                !r.ReadF32(st.flowMomentum) ||
                !r.ReadF32(st.stimOverdriveTimer) ||
                !r.ReadF32(st.empDisruptedTimer) ||
                !r.ReadU32(st.killstreak) ||
                !r.ReadF32(st.respawnTimer) ||
                !r.ReadU8(st.perkMask) ||
                !r.ReadF32(st.tacticalBattery)) {
                return false;
            }
        }

        outPkt.actorDeltas.emplace_back(mask, st);
        if (inOutAccumulatedActors) {
            bool updated = false;
            for (auto& existing : *inOutAccumulatedActors) {
                if (existing.actorId == actorId) {
                    existing = st;
                    updated = true;
                    break;
                }
            }
            if (!updated) {
                inOutAccumulatedActors->push_back(st);
            }
        }
    }
    if (inOutAccumulatedActors) {
        inOutAccumulatedActors->erase(
            std::remove_if(inOutAccumulatedActors->begin(), inOutAccumulatedActors->end(),
                [&](const NetActorState& a) {
                    return std::find(activeIds.begin(), activeIds.end(), a.actorId) == activeIds.end();
                }),
            inOutAccumulatedActors->end());
    }

    uint8_t killCount = 0;
    if (!r.ReadU8(killCount) || killCount > 16) return false;
    outPkt.recentKills.clear();
    for (uint8_t i = 0; i < killCount; ++i) {
        NetKillFeedEvent k;
        if (!r.ReadString(k.killerName) ||
            !r.ReadString(k.victimName) ||
            !r.ReadString(k.weaponName) ||
            !r.ReadBool(k.headshot)) {
            return false;
        }
        outPkt.recentKills.push_back(std::move(k));
    }

    uint8_t vfxCount = 0;
    if (!r.ReadU8(vfxCount) || vfxCount > 48) return false;
    outPkt.recentVfx.clear();
    for (uint8_t i = 0; i < vfxCount; ++i) {
        NetVfxEvent v;
        uint8_t vflags = 0;
        if (!r.ReadU8(v.type) ||
            !r.ReadU8(v.weaponCategory) ||
            !r.ReadU8(vflags) ||
            !r.ReadU8(v.surfaceType) ||
            !r.ReadU8(v.ammoKind) ||
            !r.ReadU32(v.actorId) ||
            !r.ReadVec3(v.start) ||
            !r.ReadVec3(v.end) ||
            !r.ReadVec3(v.incomingDir) ||
            !r.ReadF32(v.radius)) {
            return false;
        }
        v.headshot = (vflags & (1u << 0)) != 0;
        v.silenced = (vflags & (1u << 1)) != 0;
        v.armorHit = (vflags & (1u << 2)) != 0;
        outPkt.recentVfx.push_back(v);
    }

    uint8_t audioCount = 0;
    if (!r.ReadU8(audioCount) || audioCount > 48) return false;
    outPkt.recentAudio.clear();
    for (uint8_t i = 0; i < audioCount; ++i) {
        NetAudioEvent a;
        if (!r.ReadU8(a.type) ||
            !r.ReadU8(a.weaponCategory) ||
            !r.ReadU8(a.surfaceType) ||
            !r.ReadBool(a.silenced) ||
            !r.ReadU32(a.actorId) ||
            !r.ReadVec3(a.position)) {
            return false;
        }
        outPkt.recentAudio.push_back(a);
    }

    uint8_t domCount = 0;
    if (!r.ReadU8(domCount) || domCount > 16) return false;
    outPkt.domZones.clear();
    for (uint8_t i = 0; i < domCount; ++i) {
        NetDomZone z;
        if (!r.ReadString(z.id) ||
            !r.ReadString(z.name) ||
            !r.ReadVec3(z.position) ||
            !r.ReadF32(z.radius) ||
            !r.ReadI32(z.ownerTeam) ||
            !r.ReadF32(z.captureProgress)) {
            return false;
        }
        outPkt.domZones.push_back(std::move(z));
    }

    for (int f = 0; f < 2; ++f) {
        if (!r.ReadU8(outPkt.flags[f].teamId) ||
            !r.ReadVec3(outPkt.flags[f].homePosition) ||
            !r.ReadVec3(outPkt.flags[f].worldPosition) ||
            !r.ReadU32(outPkt.flags[f].carrierActorId) ||
            !r.ReadBool(outPkt.flags[f].atHome)) {
            return false;
        }
    }

    if (!r.ReadBool(outPkt.sndBomb.planted) ||
        !r.ReadI32(outPkt.sndBomb.siteIndex) ||
        !r.ReadVec3(outPkt.sndBomb.position) ||
        !r.ReadF32(outPkt.sndBomb.fuseRemainingSec) ||
        !r.ReadF32(outPkt.sndBomb.plantProgress) ||
        !r.ReadF32(outPkt.sndBomb.defuseProgress)) {
        return false;
    }

    if (!r.ReadBool(outPkt.tacticalPing.active) ||
        !r.ReadBool(outPkt.tacticalPing.isEnemySpot) ||
        !r.ReadVec3(outPkt.tacticalPing.position) ||
        !r.ReadF32(outPkt.tacticalPing.remainingSec) ||
        !r.ReadString(outPkt.tacticalPing.label)) {
        return false;
    }

    uint8_t pickupCount = 0;
    if (!r.ReadU8(pickupCount) || pickupCount > 48) return false;
    outPkt.pickups.clear();
    for (uint8_t i = 0; i < pickupCount; ++i) {
        NetWorldPickup p;
        if (!r.ReadU32(p.id) ||
            !r.ReadU8(p.kind) ||
            !r.ReadVec3(p.position) ||
            !r.ReadBool(p.available) ||
            !r.ReadBool(p.oneShotDrop)) {
            return false;
        }
        if (p.kind == 9u) {
            if (!r.ReadString(p.weaponId) ||
                !r.ReadString(p.displayName) ||
                !r.ReadU32(p.ammoInMag) ||
                !r.ReadU32(p.reserveAmmo)) {
                return false;
            }
        }
        outPkt.pickups.push_back(std::move(p));
    }

    uint8_t destCount = 0;
    if (!r.ReadU8(destCount) || destCount > 32) return false;
    outPkt.destructibles.clear();
    for (uint8_t i = 0; i < destCount; ++i) {
        NetDestructible d;
        if (!r.ReadU32(d.id) ||
            !r.ReadU8(d.kind) ||
            !r.ReadVec3(d.position) ||
            !r.ReadVec3(d.halfExtents) ||
            !r.ReadBool(d.destroyed) ||
            !r.ReadBool(d.doorOpen)) {
            return false;
        }
        outPkt.destructibles.push_back(d);
    }

    uint8_t gadCount = 0;
    if (!r.ReadU8(gadCount) || gadCount > 24) return false;
    outPkt.deployableGadgets.clear();
    for (uint8_t i = 0; i < gadCount; ++i) {
        NetDeployableGadget g;
        if (!r.ReadU32(g.id) ||
            !r.ReadU32(g.ownerActorId) ||
            !r.ReadU8(g.ownerTeam) ||
            !r.ReadU8(g.kind) ||
            !r.ReadVec3(g.position) ||
            !r.ReadF32(g.yawDeg) ||
            !r.ReadF32(g.hp) ||
            !r.ReadF32(g.maxHp) ||
            !r.ReadF32(g.remainingSec) ||
            !r.ReadF32(g.empDisabledSec) ||
            !r.ReadBool(g.firing)) {
            return false;
        }
        outPkt.deployableGadgets.push_back(g);
    }

    uint8_t projCount = 0;
    if (!r.ReadU8(projCount) || projCount > 32) return false;
    outPkt.projectiles.clear();
    for (uint8_t i = 0; i < projCount; ++i) {
        NetProjectile pr;
        if (!r.ReadU8(pr.throwableKind) ||
            !r.ReadBool(pr.isStickyC4) ||
            !r.ReadBool(pr.stuck) ||
            !r.ReadBool(pr.isCrossbowBolt) ||
            !r.ReadBool(pr.isRocket) ||
            !r.ReadVec3(pr.position) ||
            !r.ReadVec3(pr.forward)) {
            return false;
        }
        outPkt.projectiles.push_back(pr);
    }

    uint8_t bulletCount = 0;
    if (!r.ReadU8(bulletCount) || bulletCount > 64) return false;
    outPkt.bullets.clear();
    for (uint8_t i = 0; i < bulletCount; ++i) {
        NetBullet b;
        if (!r.ReadVec3(b.position) ||
            !r.ReadVec3(b.velocity) ||
            !r.ReadU8(b.category) ||
            !r.ReadF32(b.rollRad)) {
            return false;
        }
        outPkt.bullets.push_back(b);
    }

    auto& fb = outPkt.localFeedback;
    fb = NetLocalFeedback{};
    if (!r.ReadBool(fb.hasHitNotice)) return false;
    if (fb.hasHitNotice) {
        if (!r.ReadF32(fb.hitDamage) ||
            !r.ReadF32(fb.hitDistance) ||
            !r.ReadBool(fb.hitHeadshot) ||
            !r.ReadBool(fb.hitArmorBroken) ||
            !r.ReadBool(fb.hitKilled)) {
            return false;
        }
    }
    if (!r.ReadBool(fb.hasPickupNotice)) return false;
    if (fb.hasPickupNotice) {
        if (!r.ReadU8(fb.pickupNoticeKind) ||
            !r.ReadString(fb.pickupNoticeText)) {
            return false;
        }
    }
    if (!r.ReadF32(fb.recoilPitchDeg) ||
        !r.ReadF32(fb.recoilYawDeg) ||
        !r.ReadBool(fb.shotShake) ||
        !r.ReadBool(fb.killImpact) ||
        !r.ReadF32(fb.landingImpact)) {
        return false;
    }

    uint8_t popCount = 0;
    if (!r.ReadU8(popCount) || popCount > 24) return false;
    for (uint8_t i = 0; i < popCount; ++i) {
        NetDamagePopup pop;
        if (!r.ReadVec3(pop.worldPos) ||
            !r.ReadF32(pop.damage) ||
            !r.ReadBool(pop.headshot) ||
            !r.ReadBool(pop.armorBroken) ||
            !r.ReadBool(pop.killed)) {
            return false;
        }
        fb.newPopups.push_back(pop);
    }

    return true;
}

} // namespace engine::networking
