#include "engine/assets/GltfLoader.hpp"
#include "engine/core/Config.hpp"
#include "engine/core/Log.hpp"
#include "engine/core/Telemetry.hpp"
#include "engine/core/Vfs.hpp"
#include "engine/networking/ENetTransport.hpp"
#include "engine/networking/HttpClient.hpp"
#include "engine/networking/ServerDiscovery.hpp"
#include "engine/scene/MapConfig.hpp"
#include "gameplay/game_modes/GameModeConfig.hpp"
#include "gameplay/game_modes/MutatorsCatalog.hpp"
#include "gameplay/game_modes/ServerMatchSession.hpp"
#include "gameplay/weapons/WeaponConfig.hpp"

#include <chrono>
#include <csignal>
#include <cstdlib>
#include <nlohmann/json.hpp>
#include <string>
#include <thread>

namespace {
volatile std::sig_atomic_t g_running = 1;
void HandleSignal(int) {
    g_running = 0;
}
} // namespace

int main(int argc, char* argv[]) {
    std::signal(SIGINT, HandleSignal);
    std::signal(SIGTERM, HandleSignal);

    engine::core::Log::Init();
    engine::core::Vfs::Init();

    gameplay::game_modes::ServerConfig srvCfg;
    srvCfg.backendUrl = "http://127.0.0.1:3000";
    if (const std::string envBackend = engine::core::ConfigLoader::GetEnvVar("FPS_BACKEND_URL"); !envBackend.empty()) {
        srvCfg.backendUrl = envBackend;
    } else if (const std::string envBackendAlt = engine::core::ConfigLoader::GetEnvVar("BACKEND_URL"); !envBackendAlt.empty()) {
        srvCfg.backendUrl = envBackendAlt;
    }
    if (const std::string envSecret = engine::core::ConfigLoader::GetEnvVar("DEDICATED_SERVER_SECRET"); !envSecret.empty()) {
        srvCfg.serverSecret = envSecret;
    }
    std::string region = engine::core::ConfigLoader::GetEnvVar("FPS_SERVER_REGION");
    if (region.empty()) region = "global";
    std::string publicHost = engine::core::ConfigLoader::GetEnvVar("FPS_PUBLIC_HOST");
    if (publicHost.empty()) publicHost = "127.0.0.1";
    std::string auditOutPath;
    uint64_t maxTicks = 0;

    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--port" && i + 1 < argc) {
            srvCfg.port = static_cast<uint16_t>(std::atoi(argv[++i]));
        } else if (arg == "--mode" && i + 1 < argc) {
            srvCfg.modeId = argv[++i];
        } else if (arg == "--map" && i + 1 < argc) {
            srvCfg.mapConfigPath = argv[++i];
        } else if (arg == "--bots" && i + 1 < argc) {
            srvCfg.botCount = static_cast<uint32_t>(std::atoi(argv[++i]));
        } else if (arg == "--max-ticks" && i + 1 < argc) {
            maxTicks = static_cast<uint64_t>(std::strtoull(argv[++i], nullptr, 10));
        } else if (arg == "--backend-url" && i + 1 < argc) {
            srvCfg.backendUrl = argv[++i];
        } else if (arg == "--no-backend") {
            srvCfg.backendUrl.clear();
        } else if (arg == "--server-secret" && i + 1 < argc) {
            srvCfg.serverSecret = argv[++i];
        } else if (arg == "--region" && i + 1 < argc) {
            region = argv[++i];
        } else if (arg == "--public-host" && i + 1 < argc) {
            publicHost = argv[++i];
        } else if (arg == "--report-bots") {
            srvCfg.reportBotsInStats = true;
        } else if (arg == "--time-limit" && i + 1 < argc) {
            srvCfg.durationOverrideSec = static_cast<float>(std::atof(argv[++i]));
        } else if (arg == "--mutator" && i + 1 < argc) {
            srvCfg.mutatorPlaylistId = argv[++i];
        } else if (arg == "--friendly-fire") {
            srvCfg.friendlyFire = true;
        } else if (arg == "--queue-type" && i + 1 < argc) {
            srvCfg.queueType = argv[++i];
        } else if (arg == "--audit-out" && i + 1 < argc) {
            auditOutPath = argv[++i];
        }
    }

    if (!srvCfg.mutatorPlaylistId.empty() && srvCfg.mutatorPlaylistId != "standard") {
        gameplay::game_modes::MutatorDatabase mutDb;
        if (mutDb.LoadFromVfs("config/mutators.json")) {
            if (const auto* mut = mutDb.Find(srvCfg.mutatorPlaylistId)) {
                srvCfg.mutatorFlags = mut->flags;
                srvCfg.mutatorGravityScale = mut->gravityScale;
                srvCfg.mutatorSpeedScale = mut->speedScale;
                srvCfg.mutatorDamageScale = mut->damageScale;
            }
        }
    }

    engine::scene::MapConfig mapCfg;
    if (!engine::scene::MapConfig::LoadFromVfs(srvCfg.mapConfigPath, mapCfg)) {
        ENGINE_FATAL("DedicatedServer: failed to load map '{}'", srvCfg.mapConfigPath);
        return 1;
    }

    auto mapModel = engine::assets::GltfLoader::LoadFromVfs(mapCfg.visualModel);
    if (!mapModel) {
        ENGINE_FATAL("DedicatedServer: failed to load model '{}'", mapCfg.visualModel);
        return 1;
    }

    gameplay::weapons::WeaponDatabase wDb;
    if (!wDb.LoadFromVfs("config/weapons.json")) {
        ENGINE_FATAL("DedicatedServer: failed to load weapons.json");
        return 1;
    }

    gameplay::game_modes::GameModeDatabase mDb;
    if (!mDb.LoadFromVfs("config/game_modes.json")) {
        ENGINE_FATAL("DedicatedServer: failed to load game_modes.json");
        return 1;
    }
    const auto* modeDef = mDb.Find(srvCfg.modeId);
    if (!modeDef) {
        ENGINE_FATAL("DedicatedServer: unknown mode '{}'", srvCfg.modeId);
        return 1;
    }

    auto transport = std::make_unique<engine::networking::ENetTransport>();
    auto* transportRaw = transport.get();
    gameplay::game_modes::ServerMatchSession server;
    if (!server.Init(srvCfg, mapCfg, *mapModel, *modeDef, wDb, std::move(transport))) {
        ENGINE_FATAL("DedicatedServer: initialization failed");
        return 1;
    }

    engine::networking::LanDiscoveryResponder discovery;
    const bool discoveryStarted = discovery.Start(engine::networking::kDefaultDiscoveryPort);
    if (discoveryStarted) {
        ENGINE_INFO("LAN Discovery Responder listening on UDP {}", discovery.BoundPort());
    }

    const uint16_t boundGamePort = (transportRaw && transportRaw->BoundPort() != 0)
        ? transportRaw->BoundPort()
        : srvCfg.port;
    const std::string serverId = publicHost + ":" + std::to_string(boundGamePort);
    engine::networking::HttpClient registryHttp;
    if (!srvCfg.backendUrl.empty() && boundGamePort > 0) {
        nlohmann::json regBody;
        regBody["serverId"] = serverId;
        regBody["host"] = publicHost;
        regBody["port"] = boundGamePort;
        regBody["region"] = region;
        regBody["modeId"] = modeDef->id;
        regBody["mapConfigPath"] = srvCfg.mapConfigPath;
        regBody["currentPlayers"] = server.ConnectedClientCount();
        regBody["maxPlayers"] = srvCfg.maxClients;
        const std::string regUrl = engine::networking::HttpClient::JoinUrl(
            srvCfg.backendUrl, "/matchmaking/servers/register");
        registryHttp.PostJsonAsync(regUrl, regBody.dump(), [serverId](engine::networking::HttpResponse r) {
            if (r.Ok()) {
                ENGINE_INFO("DedicatedServer registered with matchmaking backend as '{}' (HTTP {}).", serverId, r.statusCode);
            } else {
                ENGINE_WARN("DedicatedServer matchmaking registration skipped/failed (HTTP {}, err='{}').", r.statusCode, r.error);
            }
        }, {{"x-server-secret", srvCfg.serverSecret}}, 3000);
    }

    const float fixedDt = 1.0f / static_cast<float>(srvCfg.tickRateHz);
    const auto tickDuration = std::chrono::microseconds(1'000'000 / srvCfg.tickRateHz);
    const uint32_t heartbeatIntervalTicks = std::max(1u, srvCfg.tickRateHz * 10u);

    while (g_running) {
        const auto start = std::chrono::steady_clock::now();
        registryHttp.PollCallbacks();
        server.Tick(fixedDt);

        if (!srvCfg.backendUrl.empty() && boundGamePort > 0 &&
            (server.ServerTick() % heartbeatIntervalTicks) == 0u) {
            nlohmann::json hb;
            hb["serverId"] = serverId;
            hb["currentPlayers"] = server.ConnectedClientCount();
            hb["maxPlayers"] = srvCfg.maxClients;
            hb["modeId"] = modeDef->id;
            hb["mapConfigPath"] = srvCfg.mapConfigPath;
            const std::string hbUrl = engine::networking::HttpClient::JoinUrl(
                srvCfg.backendUrl, "/matchmaking/servers/heartbeat");
            registryHttp.PostJsonAsync(hbUrl, hb.dump(), [](engine::networking::HttpResponse) {},
                {{"x-server-secret", srvCfg.serverSecret}}, 2500);
        }

        if (discoveryStarted && (server.ServerTick() % 10u) == 0u) {
            engine::networking::DiscoveredServerInfo dinfo;
            dinfo.gamePort = boundGamePort;
            dinfo.serverName = "Tactical Ops Server";
            dinfo.mapName = mapCfg.displayName;
            dinfo.modeId = modeDef->id;
            dinfo.playerCount = static_cast<uint32_t>(server.ActorCount());
            dinfo.maxPlayers = srvCfg.maxClients;
            discovery.Update(dinfo);
        }

        if (maxTicks > 0 && server.ServerTick() >= maxTicks) {
            ENGINE_INFO("DedicatedServer: reached {} ticks; exiting cleanly.", maxTicks);
            break;
        }

        const auto elapsed = std::chrono::steady_clock::now() - start;
        if (elapsed < tickDuration) {
            std::this_thread::sleep_for(tickDuration - elapsed);
        }
    }

    if (!auditOutPath.empty()) {
        server.Telemetry().FlushReportToFile(auditOutPath, "dedicated_server_shutdown");
    }
    ENGINE_INFO("DedicatedServer shutting down (ticks={}, auditEvents={})",
        server.ServerTick(), server.AuditLogs().size());
    registryHttp.Shutdown();
    discovery.Stop();
    server.Shutdown();
    engine::core::Log::Shutdown();
    return 0;
}
