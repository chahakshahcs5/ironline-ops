#pragma once

#include "engine/assets/ModelData.hpp"
#include "engine/core/Telemetry.hpp"
#include "engine/networking/HttpClient.hpp"
#include "engine/networking/INetworkTransport.hpp"
#include "engine/networking/NetProtocol.hpp"
#include "engine/scene/MapConfig.hpp"
#include "gameplay/game_modes/GameModeConfig.hpp"
#include "gameplay/game_modes/LocalMatchSession.hpp"
#include "gameplay/player/OperatorCatalog.hpp"
#include "gameplay/weapons/ThrowablesCatalog.hpp"
#include "gameplay/weapons/WeaponAttachments.hpp"
#include "gameplay/weapons/WeaponConfig.hpp"

#include <cstdint>
#include <deque>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace gameplay::game_modes {

struct ServerConfig {
    uint16_t port = 7777;
    uint32_t maxClients = 16;
    uint32_t tickRateHz = 60;
    uint32_t snapshotRateHz = 20;
    float maxLagRewindMs = 250.0f;
    uint32_t maxPacketsPerSecondPerClient = 180;
    std::string mapConfigPath = "maps/training_compound.json";
    std::string modeId = "tdm";
    uint32_t botCount = 4;
    gameplay::ai::BotDifficulty botDifficulty = gameplay::ai::BotDifficulty::Normal;
    bool friendlyFire = false;
    std::string mutatorPlaylistId = "standard";
    uint32_t mutatorFlags = 0;
    float mutatorGravityScale = 1.0f;
    float mutatorSpeedScale = 1.0f;
    float mutatorDamageScale = 1.0f;
    std::string backendUrl;
    std::string serverSecret = "dev-server-secret";
    std::string queueType = "casual";
    bool reportBotsInStats = false;
    float durationOverrideSec = 0.0f;
    uint32_t rateViolationKickThreshold = 250;
    uint32_t auditKickThreshold = 30;
};

struct ServerAuditEntry {
    uint32_t serverTick = 0;
    engine::networking::PeerId peerId = engine::networking::kInvalidPeerId;
    uint32_t actorId = 0;
    engine::core::AuditSeverity severity = engine::core::AuditSeverity::Warning;
    std::string category;
    std::string detail;
};

struct ClientSessionState {
    engine::networking::PeerId peerId = engine::networking::kInvalidPeerId;
    uint32_t actorId = 0;
    bool welcomed = false;
    std::string accountId;
    uint32_t lastAckedInputSeq = 0;
    uint32_t lastReceivedClientTick = 0;
    uint32_t packetsInCurrentSecond = 0;
    float rateWindowTimer = 0.0f;
    uint32_t rateViolations = 0;
    float chatWindowTimer = 0.0f;
    uint32_t chatMsgsInWindow = 0;
    uint32_t auditViolations = 0;
    std::vector<engine::networking::NetActorState> lastSentBaseline;
    engine::networking::NetLocalFeedback pendingFeedback{};
    uint32_t lastSentPopupId = 0;
    uint32_t lastSentHitSeq = 0;
    uint32_t lastSentPickupSeq = 0;
};

/// Headless, server-authoritative multiplayer game session powered by the shared
/// LocalMatchSession simulation, with lag compensation, rate limiting,
/// anti-cheat input validation, and full delta-compressed mode/combat snapshots.
class ServerMatchSession {
public:
    bool Init(
        const ServerConfig& config,
        const engine::scene::MapConfig& mapConfig,
        const engine::assets::ModelData& mapModel,
        const GameModeDefinition& modeDef,
        const gameplay::weapons::WeaponDatabase& weaponDb,
        std::unique_ptr<engine::networking::INetworkTransport> transport);
    void Shutdown();

    void Tick(float fixedDt);

    [[nodiscard]] uint32_t ServerTick() const { return m_serverTick; }
    [[nodiscard]] size_t ConnectedClientCount() const { return m_clients.size(); }
    [[nodiscard]] size_t ActorCount() const { return m_sim.Actors().size(); }
    [[nodiscard]] MatchPhase Phase() const { return m_sim.Phase(); }
    [[nodiscard]] const std::string& MatchId() const { return m_matchId; }
    [[nodiscard]] bool HasReportedMatch() const { return m_matchReported; }
    [[nodiscard]] std::string BuildMatchResultJson() const;
    [[nodiscard]] std::string BuildAntiCheatReportJson() const;
    [[nodiscard]] const engine::networking::INetworkTransport* Transport() const { return m_transport.get(); }
    [[nodiscard]] const std::vector<ServerAuditEntry>& AuditLogs() const { return m_auditLogs; }
    [[nodiscard]] const engine::core::TelemetryReporter& Telemetry() const { return m_telemetry; }
    [[nodiscard]] std::string ExportAuditAndTelemetryJson(const std::string& reason = "server_export") const {
        return m_telemetry.BuildReportJson(reason);
    }
    [[nodiscard]] const LocalMatchSession& Simulation() const { return m_sim; }
    [[nodiscard]] const std::vector<engine::networking::ChatMessagePacket>& ChatHistory() const { return m_chatHistory; }
    void BroadcastSystemChat(const std::string& text);

private:
    void RecordAuditEvent(
        engine::networking::PeerId peerId,
        uint32_t actorId,
        engine::core::AuditSeverity severity,
        const std::string& category,
        const std::string& detail);
    void VerifyClientTokenAsync(engine::networking::PeerId peerId, const std::string& token);
    void SubmitMatchResultAsync();
    void SubmitAntiCheatReportAsync();
    void PollNetwork(float fixedDt);
    void HandlePacket(const engine::networking::NetEvent& ev);
    void HandleClientDisconnect(engine::networking::PeerId peerId);
    void HandleClientCommand(ClientSessionState& client, const engine::networking::ClientCommandPacket& cmd);
    void HandleChatPacket(ClientSessionState& client, engine::networking::ChatMessagePacket pkt);
    void HandleVoicePacket(ClientSessionState& client, engine::networking::VoiceFramePacket pkt);
    void AccumulateSimulationEvents();
    void BroadcastSnapshots();

    static bool ValidateClientInput(const engine::input::PlayerInputCmd& raw, engine::input::PlayerInputCmd& outSanitized);

    ServerConfig m_config{};
    engine::scene::MapConfig m_mapConfig{};
    GameModeDefinition m_mode{};

    gameplay::weapons::AttachmentDatabase m_attachmentDb;
    gameplay::weapons::ThrowableDatabase m_throwableDb;
    gameplay::player::OperatorDatabase m_operatorDb;
    LocalMatchSession m_sim;

    std::unique_ptr<engine::networking::INetworkTransport> m_transport;
    engine::networking::HttpClient m_httpClient;

    std::unordered_map<engine::networking::PeerId, ClientSessionState> m_clients;
    std::vector<engine::networking::NetVfxEvent> m_pendingVfx;
    std::vector<engine::networking::NetAudioEvent> m_pendingAudio;
    std::vector<engine::networking::ChatMessagePacket> m_chatHistory;

    std::string m_matchId;
    bool m_matchReported = false;
    bool m_antiCheatReported = false;
    engine::core::TelemetryReporter m_telemetry;
    std::vector<ServerAuditEntry> m_auditLogs;
    std::deque<ReplayFrame> m_auditReplayFrames;
    struct DisconnectedParticipant {
        std::string accountId;
        std::string displayName;
        uint8_t teamId = 0;
        uint32_t kills = 0;
        uint32_t deaths = 0;
        uint32_t score = 0;
    };
    std::vector<DisconnectedParticipant> m_disconnectedParticipants;
    uint32_t m_serverTick = 0;
};

} // namespace gameplay::game_modes
