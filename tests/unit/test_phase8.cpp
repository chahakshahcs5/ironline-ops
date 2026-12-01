#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "engine/assets/GltfLoader.hpp"
#include "engine/core/Log.hpp"
#include "engine/core/Telemetry.hpp"
#include "engine/core/Vfs.hpp"
#include "engine/networking/ENetTransport.hpp"
#include "engine/networking/NetProtocol.hpp"
#include "engine/scene/MapConfig.hpp"
#include "gameplay/game_modes/GameModeConfig.hpp"
#include "gameplay/game_modes/RemoteClientAuthority.hpp"
#include "gameplay/game_modes/ServerMatchSession.hpp"
#include "gameplay/weapons/WeaponConfig.hpp"

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <limits>
#include <memory>
#include <nlohmann/json.hpp>
#include <thread>
#include <vector>

using Catch::Approx;
using namespace engine::networking;

TEST_CASE("TelemetryTracker and TelemetryReporter track frame stats, audit events, and crash JSON export", "[phase8][telemetry]") {
    engine::core::TelemetryTracker tracker;
    for (int i = 1; i <= 20; ++i) {
        tracker.RecordFrame(
            4.0f + static_cast<float>(i) * 0.5f,
            16.67f,
            2.5f,
            18u,
            24u + static_cast<uint32_t>(i),
            120.0f - static_cast<float>(i));
    }
    REQUIRE(tracker.TotalFrames() == 20u);
    REQUIRE(tracker.PeakCpuFrameMs() == Approx(14.0f));
    REQUIRE(tracker.ComputeP95CpuFrameMs() >= 13.0f);
    REQUIRE(tracker.MinObservedFps() == Approx(100.0f));
    REQUIRE(tracker.PeakNetRttMs() == 44u);

    engine::core::TelemetryReporter reporter;
    reporter.SetSessionMetadata("IronlineOpsTest", "0.1.0", "training_compound", "tdm");
    reporter.UpdateFrameMetrics(
        tracker.Latest(),
        tracker.PeakCpuFrameMs(),
        tracker.ComputeP95CpuFrameMs(),
        tracker.MinObservedFps(),
        tracker.PeakNetRttMs(),
        tracker.TotalFrames());
    reporter.RecordEvent(engine::core::AuditSeverity::Warning, "RateLimitExceeded", "pkts/s=220", 42u, 3u, 9u);

    const std::string jsonTxt = reporter.BuildReportJson("unit_test_export");
    const auto parsed = nlohmann::json::parse(jsonTxt);
    REQUIRE(parsed["app"] == "IronlineOpsTest");
    REQUIRE(parsed["reason"] == "unit_test_export");
    REQUIRE(parsed["frameTelemetry"]["totalFrames"] == 20);
    REQUIRE(parsed["events"].size() == 1);
    REQUIRE(parsed["events"][0]["category"] == "RateLimitExceeded");

    const auto tmpReport = (std::filesystem::temp_directory_path() / "fps_phase8_telemetry_report.json").string();
    std::filesystem::remove(tmpReport);
    REQUIRE(reporter.FlushReportToFile(tmpReport, "flush_check"));
    REQUIRE(std::filesystem::exists(tmpReport));
    std::filesystem::remove(tmpReport);
}

TEST_CASE("ServerMatchSession records structured anti-cheat audit events for bad inputs and packet floods", "[phase8][anticheat][audit]") {
    engine::core::Log::Init();
    engine::core::Vfs::Init();

    engine::scene::MapConfig mapCfg;
    REQUIRE(engine::scene::MapConfig::LoadFromVfs("maps/training_compound.json", mapCfg));
    auto mapModel = engine::assets::GltfLoader::LoadFromVfs(mapCfg.visualModel);
    REQUIRE(mapModel.has_value());

    gameplay::weapons::WeaponDatabase wDb;
    REQUIRE(wDb.LoadFromVfs("config/weapons.json"));
    gameplay::game_modes::GameModeDatabase mDb;
    REQUIRE(mDb.LoadFromVfs("config/game_modes.json"));
    const auto* tdm = mDb.Find("tdm");
    REQUIRE(tdm != nullptr);

    auto srvTransport = std::make_unique<ENetTransport>();
    auto* srvRaw = srvTransport.get();

    gameplay::game_modes::ServerConfig srvCfg;
    srvCfg.port = 0;
    srvCfg.botCount = 0;
    srvCfg.maxPacketsPerSecondPerClient = 10;
    srvCfg.rateViolationKickThreshold = 35;

    gameplay::game_modes::ServerMatchSession server;
    REQUIRE(server.Init(srvCfg, mapCfg, *mapModel, *tdm, wDb, std::move(srvTransport)));
    const uint16_t port = srvRaw->BoundPort();
    REQUIRE(port != 0);

    ENetTransport rawPeer;
    REQUIRE(rawPeer.Connect("127.0.0.1", port));

    bool connected = false;
    bool welcomed = false;
    std::vector<NetEvent> peerEvs;
    for (int i = 0; i < 60 && !welcomed; ++i) {
        server.Tick(1.0f / 60.0f);
        rawPeer.PollEvents(peerEvs);
        for (const auto& ev : peerEvs) {
            if (ev.type == NetEventType::Connected) {
                connected = true;
                ClientHelloPacket hello;
                hello.playerName = "AuditProbe";
                hello.weaponId = "ar_m4";
                const auto hb = NetProtocol::EncodeClientHello(hello);
                rawPeer.Send(kInvalidPeerId, hb.data(), hb.size(), DeliveryMode::ReliableOrdered, 1);
            } else if (ev.type == NetEventType::PacketReceived) {
                PacketType pt{};
                if (NetProtocol::PeekPacketType(ev.payload.data(), ev.payload.size(), pt) &&
                    pt == PacketType::ServerWelcome) {
                    welcomed = true;
                }
            }
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    REQUIRE(connected);
    REQUIRE(welcomed);

    // 1. Send malformed packet bytes
    const uint8_t garbage[3] = {0xFE, 0x01, 0x02};
    rawPeer.Send(kInvalidPeerId, garbage, sizeof(garbage), DeliveryMode::ReliableOrdered, 0);

    // 2. Send valid seq 10, then stale seq 5
    ClientInputPacket validIn;
    validIn.clientTick = 10;
    validIn.cmd.sequenceId = 10;
    validIn.cmd.moveForward = 1.0f;
    const auto vb = NetProtocol::EncodeClientInput(validIn);
    rawPeer.Send(kInvalidPeerId, vb.data(), vb.size(), DeliveryMode::ReliableOrdered, 0);

    ClientInputPacket staleIn = validIn;
    staleIn.cmd.sequenceId = 5;
    const auto sb = NetProtocol::EncodeClientInput(staleIn);
    rawPeer.Send(kInvalidPeerId, sb.data(), sb.size(), DeliveryMode::ReliableOrdered, 0);

    // 3. Send NaN movement anomaly (rejected at wire decode -> InvalidClientInput)
    ClientInputPacket nanIn = validIn;
    nanIn.cmd.sequenceId = 11;
    nanIn.cmd.moveForward = std::numeric_limits<float>::quiet_NaN();
    const auto nb = NetProtocol::EncodeClientInput(nanIn);
    rawPeer.Send(kInvalidPeerId, nb.data(), nb.size(), DeliveryMode::ReliableOrdered, 0);

    // 4. Send extreme look delta anomaly (decoded, clamped, and audited -> ExtremeInputClamp)
    ClientInputPacket extremeIn = validIn;
    extremeIn.cmd.sequenceId = 12;
    extremeIn.cmd.lookYawDelta = 540.0f;
    const auto eb = NetProtocol::EncodeClientInput(extremeIn);
    rawPeer.Send(kInvalidPeerId, eb.data(), eb.size(), DeliveryMode::ReliableOrdered, 0);

    for (int i = 0; i < 12; ++i) {
        server.Tick(1.0f / 60.0f);
        rawPeer.PollEvents(peerEvs);
        std::this_thread::sleep_for(std::chrono::milliseconds(3));
    }

    // 5. Trigger rate-limit flood within the same 1-second window
    for (int i = 0; i < 55; ++i) {
        ClientInputPacket floodPkt;
        floodPkt.clientTick = static_cast<uint32_t>(20 + i);
        floodPkt.cmd.sequenceId = static_cast<uint32_t>(20 + i);
        const auto fb = NetProtocol::EncodeClientInput(floodPkt);
        rawPeer.Send(kInvalidPeerId, fb.data(), fb.size(), DeliveryMode::UnreliableSequenced, 0);
        if (i % 8 == 0) {
            server.Tick(1.0f / 60.0f);
            rawPeer.PollEvents(peerEvs);
        }
    }
    for (int i = 0; i < 15; ++i) {
        server.Tick(1.0f / 60.0f);
        rawPeer.PollEvents(peerEvs);
        std::this_thread::sleep_for(std::chrono::milliseconds(3));
    }

    const auto& logs = server.AuditLogs();
    auto hasCat = [&](const char* cat) {
        return std::any_of(logs.begin(), logs.end(), [&](const auto& e) { return e.category == cat; });
    };
    REQUIRE(hasCat("MalformedPacket"));
    REQUIRE(hasCat("StaleSequence"));
    REQUIRE(hasCat("InvalidClientInput"));
    REQUIRE(hasCat("ExtremeInputClamp"));
    REQUIRE(hasCat("RateLimitExceeded"));
    REQUIRE(hasCat("RateFloodKick"));

    const auto exported = nlohmann::json::parse(server.ExportAuditAndTelemetryJson("audit_verify"));
    REQUIRE(exported["events"].size() >= logs.size());

    rawPeer.Shutdown();
    server.Shutdown();
}

TEST_CASE("Multi-client networking soak test syncs 3 clients + 4 server bots cleanly across 180 ticks", "[phase8][networking][soak]") {
    engine::core::Log::Init();
    engine::core::Vfs::Init();

    engine::scene::MapConfig mapCfg;
    REQUIRE(engine::scene::MapConfig::LoadFromVfs("maps/training_compound.json", mapCfg));
    auto mapModel = engine::assets::GltfLoader::LoadFromVfs(mapCfg.visualModel);
    REQUIRE(mapModel.has_value());

    gameplay::weapons::WeaponDatabase wDb;
    REQUIRE(wDb.LoadFromVfs("config/weapons.json"));
    gameplay::game_modes::GameModeDatabase mDb;
    REQUIRE(mDb.LoadFromVfs("config/game_modes.json"));
    const auto* tdm = mDb.Find("tdm");
    REQUIRE(tdm != nullptr);

    auto srvTransport = std::make_unique<ENetTransport>();
    auto* srvRaw = srvTransport.get();

    gameplay::game_modes::ServerConfig srvCfg;
    srvCfg.port = 0;
    srvCfg.botCount = 4;
    srvCfg.snapshotRateHz = 30;
    srvCfg.maxPacketsPerSecondPerClient = 240;

    gameplay::game_modes::ServerMatchSession server;
    REQUIRE(server.Init(srvCfg, mapCfg, *mapModel, *tdm, wDb, std::move(srvTransport)));
    const uint16_t boundPort = srvRaw->BoundPort();
    REQUIRE(boundPort != 0);

    constexpr int kClientCount = 3;
    std::vector<std::unique_ptr<gameplay::game_modes::RemoteClientAuthority>> clients;
    for (int c = 0; c < kClientCount; ++c) {
        auto cli = std::make_unique<gameplay::game_modes::RemoteClientAuthority>();
        auto tr = std::make_unique<ENetTransport>();
        REQUIRE(cli->Connect(
            "127.0.0.1", boundPort,
            "SoakOp_" + std::to_string(c + 1),
            "ar_m4", mapCfg, *mapModel, std::move(tr)));
        clients.push_back(std::move(cli));
    }

    for (int tick = 0; tick < 180; ++tick) {
        for (int c = 0; c < kClientCount; ++c) {
            engine::input::PlayerInputCmd cmd{};
            cmd.sequenceId = static_cast<uint32_t>(tick + 1);
            cmd.moveForward = (tick % 40 < 20) ? 1.0f : -0.5f;
            cmd.moveRight = (c % 2 == 0) ? 0.4f : -0.4f;
            cmd.lookYawDelta = 1.5f;
            cmd.firePressed = (tick % 25 == 0);
            cmd.fireHeld = cmd.firePressed;
            cmd.adsHeld = (tick % 30 < 15);
            clients[c]->SubmitLocalInput(cmd);
        }
        server.Tick(1.0f / 60.0f);
        for (int c = 0; c < kClientCount; ++c) {
            clients[c]->Step(1.0f / 60.0f);
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }

    REQUIRE(server.ConnectedClientCount() == static_cast<size_t>(kClientCount));
    REQUIRE(server.Phase() == gameplay::game_modes::MatchPhase::InProgress);
    for (int c = 0; c < kClientCount; ++c) {
        REQUIRE(clients[c]->IsConnected());
        REQUIRE(clients[c]->ServerTick() >= 20u);
        const auto snap = clients[c]->BuildSnapshot();
        REQUIRE(snap.actors.size() == 7u); // 3 remote players + 4 bots
    }

    for (auto& cli : clients) {
        cli->Disconnect();
    }
    server.Shutdown();
}
