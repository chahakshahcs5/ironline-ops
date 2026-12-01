#include "gameplay/game_modes/ServerMatchSession.hpp"
#include "server_match/ServerMatchHelpers.hpp"

#include "engine/core/Log.hpp"

#include <algorithm>
#include <chrono>
#include <thread>

namespace gameplay::game_modes {

using detail::GenerateMatchUuid;

bool ServerMatchSession::Init(
    const ServerConfig& config,
    const engine::scene::MapConfig& mapConfig,
    const engine::assets::ModelData& mapModel,
    const GameModeDefinition& modeDef,
    const gameplay::weapons::WeaponDatabase& weaponDb,
    std::unique_ptr<engine::networking::INetworkTransport> transport) {
    Shutdown();

    m_config = config;
    m_mapConfig = mapConfig;
    m_mode = modeDef;
    m_transport = std::move(transport);

    m_attachmentDb.LoadFromVfs("config/attachments.json");
    m_throwableDb.LoadFromVfs("config/throwables.json");
    m_operatorDb.LoadFromVfs("config/operators.json");

    OfflineMatchSettings simCfg;
    simCfg.mapConfigPath = config.mapConfigPath;
    simCfg.modeId = modeDef.id;
    simCfg.headlessServer = true;
    simCfg.durationOverrideSec = config.durationOverrideSec;
    simCfg.botCount = config.botCount;
    simCfg.botDifficulty = config.botDifficulty;
    simCfg.friendlyFire = config.friendlyFire;
    simCfg.mutatorPlaylistId = config.mutatorPlaylistId;
    simCfg.mutatorFlags = config.mutatorFlags;
    simCfg.mutatorGravityScale = config.mutatorGravityScale;
    simCfg.mutatorSpeedScale = config.mutatorSpeedScale;
    simCfg.mutatorDamageScale = config.mutatorDamageScale;
    simCfg.throwableDb = &m_throwableDb;

    if (!m_sim.Init(simCfg, mapConfig, mapModel, modeDef, weaponDb, &m_attachmentDb)) {
        ENGINE_ERROR("ServerMatchSession: shared simulation init failed");
        return false;
    }
    m_sim.SetLagRewindConfig(true, config.tickRateHz, config.maxLagRewindMs);

    if (!m_transport || !m_transport->StartServer(config.port, config.maxClients)) {
        ENGINE_ERROR("ServerMatchSession: failed to start network transport on port {}", config.port);
        return false;
    }

    m_serverTick = 0;
    m_matchId = GenerateMatchUuid();
    m_matchReported = false;
    m_antiCheatReported = false;
    m_disconnectedParticipants.clear();
    m_auditLogs.clear();
    m_auditReplayFrames.clear();
    m_pendingVfx.clear();
    m_pendingAudio.clear();
    m_telemetry.SetSessionMetadata("IronlineDedicatedServer", "0.1.0", mapConfig.id, modeDef.id);
    m_telemetry.RecordEvent(
        engine::core::AuditSeverity::Info,
        "ServerInit",
        "Match session initialized (port=" + std::to_string(config.port) + ", bots=" + std::to_string(config.botCount) + ")",
        0u, 0u, 0u);

    ENGINE_INFO("ServerMatchSession running on port {} ({} bots, mode='{}')",
        config.port, config.botCount, m_mode.id);
    return true;
}

void ServerMatchSession::Shutdown() {
    for (int waitIter = 0; waitIter < 150 && m_httpClient.PendingCount() > 0; ++waitIter) {
        m_httpClient.PollCallbacks();
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    m_httpClient.PollCallbacks();
    m_httpClient.Shutdown();
    if (m_transport) {
        m_transport->Shutdown();
        m_transport.reset();
    }
    m_clients.clear();
    m_disconnectedParticipants.clear();
    m_pendingVfx.clear();
    m_pendingAudio.clear();
    m_sim.Shutdown();
}

} // namespace gameplay::game_modes
