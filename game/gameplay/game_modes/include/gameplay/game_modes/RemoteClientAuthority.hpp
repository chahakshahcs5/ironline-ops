#pragma once

#include "engine/assets/ModelData.hpp"
#include "engine/networking/INetworkTransport.hpp"
#include "engine/networking/NetProtocol.hpp"
#include "engine/networking/PredictionReconciler.hpp"
#include "engine/networking/SnapshotInterpolator.hpp"
#include "engine/physics/PhysicsWorld.hpp"
#include "engine/scene/MapConfig.hpp"
#include "gameplay/combat/CombatTypes.hpp"
#include "gameplay/game_modes/IGameAuthority.hpp"
#include "gameplay/player/CharacterController.hpp"
#include "gameplay/weapons/WeaponAttachments.hpp"
#include "gameplay/weapons/WeaponConfig.hpp"

#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace engine::audio {
class AudioEngine;
}

namespace gameplay::game_modes {

struct ClientJoinLoadout {
    std::string operatorId = "vanguard";
    uint32_t skinIndex = 0;
    float operatorSpeedMult = 1.0f;
    gameplay::weapons::EquippedAttachments attachments{};
    uint8_t perkMask = 0;
};

struct CommChatEntry {
    uint32_t senderActorId = 0;
    uint8_t senderTeamId = 0;
    engine::networking::ChatChannel channel = engine::networking::ChatChannel::Team;
    std::string senderName;
    std::string text;
    float ageSec = 0.0f;
    bool isLocalSender = false;
};

struct ActiveSpeakerInfo {
    uint32_t actorId = 0;
    uint8_t teamId = 0;
    std::string displayName;
    engine::networking::VoiceScope scope = engine::networking::VoiceScope::Squad;
    float remainingSec = 0.0f;
    float rmsLevel = 0.0f;
};

struct DecodedVoiceEvent {
    uint32_t speakerActorId = 0;
    uint8_t speakerTeamId = 0;
    engine::networking::VoiceScope scope = engine::networking::VoiceScope::Squad;
    uint32_t sequence = 0;
    glm::vec3 worldPos{0.0f};
    std::vector<int16_t> samples;
};

/// Online client IGameAuthority implementation with client-side prediction,
/// server reconciliation, delta-compressed snapshot decoding, and entity interpolation.
class RemoteClientAuthority final : public IGameAuthority {
public:
    void SetWeaponDatabase(
        const gameplay::weapons::WeaponDatabase* weaponDb,
        const gameplay::weapons::AttachmentDatabase* attachmentDb = nullptr) {
        m_weaponDb = weaponDb;
        m_attachmentDb = attachmentDb;
    }
    void SetJoinLoadout(const ClientJoinLoadout& loadout) { m_joinLoadout = loadout; }

    bool Connect(
        const std::string& host,
        uint16_t port,
        const std::string& playerName,
        const std::string& weaponId,
        const engine::scene::MapConfig& mapConfig,
        const engine::assets::ModelData& mapModel,
        std::unique_ptr<engine::networking::INetworkTransport> transport,
        const std::string& authToken = "");
    void Disconnect();

    [[nodiscard]] bool IsLocalAuthority() const override { return false; }
    void SubmitLocalInput(const engine::input::PlayerInputCmd& cmd) override;
    void Step(float fixedDt) override;
    void RequestRestart() override {}
    [[nodiscard]] MatchSnapshot BuildSnapshot() const override;
    [[nodiscard]] MatchWorldView BuildWorldView() const override;
    std::vector<GameplayAudioEvent> DrainAudioEvents() override;
    std::vector<GameplayVfxEvent> DrainVfxEvents() override;
    [[nodiscard]] float LocalRecoilPitchDeg() const override { return m_pendingRecoilPitch; }
    [[nodiscard]] float LocalRecoilYawDeg() const override { return m_pendingRecoilYaw; }
    [[nodiscard]] bool ConsumeLocalShotShake() override;
    [[nodiscard]] float ConsumeLocalLandingImpact() override;
    [[nodiscard]] bool ConsumeLocalKillImpact() override;

    // Reliable client commands (Buy Menu & Loadout)
    bool SendBuyWeapon(const std::string& weaponId);
    bool SendBuyArmor(gameplay::combat::ArmorTier tier);
    bool SendBuyThrowable(ThrowableKind kind);
    bool SendBuyAttachment(const std::string& attachmentId);
    bool SendBuyArmorPlate();
    bool SendBuyC4Satchel();
    bool SendBuyBallisticShield();
    bool SendBuyGadget(GadgetKind kind);
    bool SendSetWeapon(const std::string& weaponId);
    bool SendSetAttachments(const gameplay::weapons::EquippedAttachments& attachments);
    bool SendSetOperator(const std::string& operatorId, uint32_t skinIndex = 0, float speedMult = 1.0f);
    bool SendSetPerks(uint8_t perkMask);

    // Communication (Text Chat & VOIP)
    void SetAudioEngine(engine::audio::AudioEngine* audio) { m_audio = audio; }
    void SetVoiceReceiveSettings(bool muted, bool proximityEnabled) {
        m_voiceMuted = muted;
        m_voiceProximityEnabled = proximityEnabled;
    }
    bool SendChatMessage(engine::networking::ChatChannel channel, const std::string& text);
    bool SendVoiceFrame(engine::networking::VoiceScope scope, const int16_t* pcmSamples, size_t sampleCount);
    [[nodiscard]] const std::vector<CommChatEntry>& ChatHistory() const { return m_chatHistory; }
    [[nodiscard]] const std::vector<ActiveSpeakerInfo>& ActiveSpeakers() const { return m_activeSpeakers; }
    std::vector<DecodedVoiceEvent> DrainDecodedVoiceEvents();

    [[nodiscard]] bool IsConnected() const { return m_welcomed; }
    [[nodiscard]] uint32_t LocalActorId() const { return m_localActorId; }
    [[nodiscard]] uint32_t ServerTick() const { return m_lastServerTick; }
    [[nodiscard]] uint32_t RoundTripTimeMs() const;
    [[nodiscard]] uint32_t ActiveMutatorFlags() const { return m_mutatorFlags; }
    [[nodiscard]] bool LocalIsAds() const;
    [[nodiscard]] const ClientJoinLoadout& JoinLoadout() const { return m_joinLoadout; }
    [[nodiscard]] const gameplay::player::CharacterController& PredictedCharacter() const { return m_predictedController; }
    [[nodiscard]] const engine::physics::PhysicsWorld& Physics() const { return m_physics; }
    [[nodiscard]] const engine::networking::NetActorState* LocalNetState() const;
    std::vector<engine::networking::NetVfxEvent> DrainNetVfxEvents();

private:
    void PollNetwork();
    bool SendCommandPacket(const engine::networking::ClientCommandPacket& pkt);
    void ApplyPredictedControllerMultipliers(const engine::networking::NetActorState* localSt);

    std::unique_ptr<engine::networking::INetworkTransport> m_transport;
    engine::physics::PhysicsWorld m_physics;
    gameplay::player::CharacterController m_predictedController;
    gameplay::player::CharacterMovementConfig m_baseMoveCfg{};
    engine::networking::PredictionReconciler m_reconciler;
    engine::networking::SnapshotInterpolator m_interpolator{0.08};

    const gameplay::weapons::WeaponDatabase* m_weaponDb = nullptr;
    const gameplay::weapons::AttachmentDatabase* m_attachmentDb = nullptr;
    engine::audio::AudioEngine* m_audio = nullptr;
    ClientJoinLoadout m_joinLoadout{};
    bool m_voiceMuted = false;
    bool m_voiceProximityEnabled = true;
    uint32_t m_voiceTxSeq = 0;

    std::string m_playerName;
    std::string m_weaponId;
    std::string m_authToken;
    std::string m_mapName;
    std::string m_modeId = "tdm";
    std::string m_modeDisplayName;
    bool m_teamBased = true;
    bool m_allowPerspectiveSwitch = true;
    uint32_t m_scoreLimit = 25;
    uint32_t m_mutatorFlags = 0;
    float m_mutatorGravityScale = 1.0f;
    float m_mutatorSpeedScale = 1.0f;
    float m_mutatorDamageScale = 1.0f;

    bool m_helloSent = false;
    bool m_welcomed = false;
    bool m_wasLocalAlive = false;
    uint32_t m_localActorId = 0;
    uint8_t m_localTeamId = 0;
    uint32_t m_clientTick = 0;
    uint32_t m_lastServerTick = 0;
    double m_elapsedTimeSec = 0.0;

    engine::input::PlayerInputCmd m_pendingCmd{};
    std::vector<engine::networking::NetActorState> m_accumulatedActors;
    std::unordered_map<uint32_t, float> m_deathElapsedByActor;
    std::vector<ClimbableLadder> m_ladders;
    std::vector<JumpPadState> m_jumpPads;
    std::vector<ZiplineState> m_ziplines;
    glm::vec3 m_powerSwitchPos{0.0f};
    bool m_hasPowerSwitch = false;
    float m_localJumpPadCooldown = 0.0f;
    engine::networking::WorldSnapshotPacket m_latestSnapshot{};

    std::vector<engine::networking::NetVfxEvent> m_pendingNetVfx;
    std::vector<GameplayVfxEvent> m_pendingVfxEvents;
    std::vector<GameplayAudioEvent> m_pendingAudioEvents;

    LocalHitNotice m_localHitNotice{};
    LocalPickupNotice m_localPickupNotice{};
    std::vector<FloatingDamagePopup> m_damagePopups;
    uint32_t m_nextPopupId = 1;

    float m_pendingRecoilPitch = 0.0f;
    float m_pendingRecoilYaw = 0.0f;
    bool m_pendingShotShake = false;
    bool m_pendingKillImpact = false;
    float m_pendingLandingImpact = 0.0f;

    std::vector<CommChatEntry> m_chatHistory;
    std::vector<ActiveSpeakerInfo> m_activeSpeakers;
    std::vector<DecodedVoiceEvent> m_decodedVoiceEvents;
};

} // namespace gameplay::game_modes
