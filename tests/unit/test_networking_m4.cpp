#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include "engine/audio/VoiceCodec.hpp"
#include "engine/assets/GltfLoader.hpp"
#include "engine/core/Log.hpp"
#include "engine/core/Vfs.hpp"
#include "engine/networking/ENetTransport.hpp"
#include "engine/networking/HttpClient.hpp"
#include "engine/networking/NetProtocol.hpp"
#include "engine/networking/PredictionReconciler.hpp"
#include "engine/networking/SnapshotInterpolator.hpp"
#include "engine/scene/MapConfig.hpp"
#include "gameplay/game_modes/GameModeConfig.hpp"
#include "gameplay/game_modes/RemoteClientAuthority.hpp"
#include "gameplay/game_modes/ServerMatchSession.hpp"
#include "gameplay/progression/LocalProfile.hpp"
#include "gameplay/weapons/WeaponConfig.hpp"

#include <atomic>
#include <cerrno>
#include <chrono>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <mutex>
#include <nlohmann/json.hpp>
#include <sstream>
#include <thread>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#elif !defined(__EMSCRIPTEN__)
#include <arpa/inet.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

using Catch::Approx;
using namespace engine::networking;

TEST_CASE("NetProtocol encodes/decodes ClientInput and delta-compressed WorldSnapshots safely", "[networking][protocol]") {
    ClientInputPacket inPkt;
    inPkt.clientTick = 120;
    inPkt.lastReceivedServerTick = 115;
    inPkt.clientRttMs = 42;
    inPkt.cmd.sequenceId = 77;
    inPkt.cmd.moveForward = 1.0f;
    inPkt.cmd.moveRight = -0.5f;
    inPkt.cmd.fireHeld = true;
    inPkt.cmd.adsHeld = true;

    const auto inBytes = NetProtocol::EncodeClientInput(inPkt);
    ClientInputPacket decodedIn;
    REQUIRE(NetProtocol::DecodeClientInput(inBytes.data(), inBytes.size(), decodedIn));
    REQUIRE(decodedIn.cmd.sequenceId == 77);
    REQUIRE(decodedIn.cmd.moveForward == Approx(1.0f));
    REQUIRE(decodedIn.cmd.moveRight == Approx(-0.5f));
    REQUIRE(decodedIn.cmd.fireHeld);
    REQUIRE(decodedIn.cmd.adsHeld);

    // Reject truncated/corrupt packet
    REQUIRE_FALSE(NetProtocol::DecodeClientInput(inBytes.data(), 4, decodedIn));

    // Delta compression test
    NetActorState actor1;
    actor1.actorId = 1;
    actor1.teamId = 0;
    actor1.displayName = "Operator";
    actor1.position = glm::vec3(1.0f, 0.0f, 2.0f);
    actor1.health = 100.0f;

    WorldSnapshotPacket fullSnap;
    fullSnap.serverTick = 10;
    fullSnap.lastAckedInputSeq = 77;
    fullSnap.actorDeltas.emplace_back(ActorDeltaMask::All, actor1);

    const auto fullBytes = NetProtocol::EncodeWorldSnapshot(fullSnap, nullptr);

    // Only position changed in tick 11 -> delta should be smaller than full snapshot
    std::vector<NetActorState> serverBaseline{actor1};
    NetActorState actor1Moved = actor1;
    actor1Moved.position = glm::vec3(1.5f, 0.0f, 2.0f);

    WorldSnapshotPacket deltaSnap;
    deltaSnap.serverTick = 11;
    deltaSnap.baselineTick = 10;
    deltaSnap.lastAckedInputSeq = 78;
    deltaSnap.actorDeltas.emplace_back(ActorDeltaMask::All, actor1Moved);

    const auto deltaBytes = NetProtocol::EncodeWorldSnapshot(deltaSnap, &serverBaseline);
    REQUIRE(deltaBytes.size() < fullBytes.size());

    std::vector<NetActorState> clientState;
    WorldSnapshotPacket decodedFull;
    REQUIRE(NetProtocol::DecodeWorldSnapshot(fullBytes.data(), fullBytes.size(), decodedFull, &clientState));
    REQUIRE(clientState.size() == 1);

    WorldSnapshotPacket decodedDelta;
    REQUIRE(NetProtocol::DecodeWorldSnapshot(deltaBytes.data(), deltaBytes.size(), decodedDelta, &clientState));
    REQUIRE(clientState[0].position.x == Approx(1.5f));
    REQUIRE(clientState[0].displayName == "Operator");
}

TEST_CASE("PredictionReconciler replays unacknowledged inputs on server misprediction", "[networking][prediction]") {
    PredictionReconciler rec;
    glm::vec3 simPos(0.0f);
    glm::vec3 simVel(0.0f);

    for (uint32_t seq = 1; seq <= 4; ++seq) {
        engine::input::PlayerInputCmd cmd;
        cmd.sequenceId = seq;
        cmd.moveForward = 1.0f;
        simPos.z -= 1.0f;
        rec.RecordPrediction(cmd, simPos, simVel);
    }
    REQUIRE(rec.PendingCount() == 4);

    // Server acks seq=2 with a corrected position (z = -1.5 instead of -2.0)
    const bool corrected = rec.Reconcile(
        2,
        glm::vec3(0.0f, 0.0f, -1.5f),
        glm::vec3(0.0f),
        0.1f,
        [&](const glm::vec3& pos, const glm::vec3& vel) {
            simPos = pos;
            simVel = vel;
        },
        [&](const engine::input::PlayerInputCmd& /*cmd*/, glm::vec3& outPos, glm::vec3& outVel) {
            simPos.z -= 1.0f;
            outPos = simPos;
            outVel = simVel;
        });

    REQUIRE(corrected);
    REQUIRE(rec.PendingCount() == 2); // seq 3 & 4 remain unacked
    REQUIRE(simPos.z == Approx(-3.5f)); // -1.5 + 2 replayed steps (-1.0 each)
}

TEST_CASE("SnapshotInterpolator smoothly interpolates remote actor positions", "[networking][interpolation]") {
    SnapshotInterpolator interp(0.10);

    NetActorState a0;
    a0.actorId = 2;
    a0.position = glm::vec3(0.0f, 0.0f, 0.0f);
    a0.yawDeg = 0.0f;

    NetActorState a1 = a0;
    a1.position = glm::vec3(10.0f, 0.0f, 0.0f);
    a1.yawDeg = 90.0f;

    interp.PushSnapshot(1.0, 10, {a0});
    interp.PushSnapshot(1.2, 22, {a1});

    // At currentTime=1.20 with delay=0.10 -> renderTime=1.10 (midpoint!)
    const auto sampled = interp.Sample(1.20);
    REQUIRE(sampled.size() == 1);
    REQUIRE(sampled[0].position.x == Approx(5.0f).margin(0.05f));
    REQUIRE(sampled[0].yawDeg == Approx(45.0f).margin(0.5f));
}

TEST_CASE("ENet ServerMatchSession and RemoteClientAuthority connect and sync over localhost", "[networking][integration]") {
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
    auto* srvTransportRaw = srvTransport.get();

    gameplay::game_modes::ServerConfig srvCfg;
    srvCfg.port = 0; // Let OS pick an available ephemeral UDP port
    srvCfg.botCount = 2;
    srvCfg.snapshotRateHz = 30;

    gameplay::game_modes::ServerMatchSession server;
    REQUIRE(server.Init(srvCfg, mapCfg, *mapModel, *tdm, wDb, std::move(srvTransport)));
    const uint16_t boundPort = srvTransportRaw->BoundPort();
    REQUIRE(boundPort != 0);

    auto cliTransport = std::make_unique<ENetTransport>();
    gameplay::game_modes::RemoteClientAuthority client;
    REQUIRE_FALSE(client.IsLocalAuthority());
    REQUIRE(client.Connect("127.0.0.1", boundPort, "NetTester", "ar_m4", mapCfg, *mapModel, std::move(cliTransport)));

    // Step server & client for up to ~1 second of simulated ticks with brief sleeps for localhost UDP
    bool connectedAndSynced = false;
    for (int i = 0; i < 60; ++i) {
        engine::input::PlayerInputCmd cmd{};
        cmd.sequenceId = static_cast<uint32_t>(i + 1);
        cmd.moveForward = 1.0f;
        client.SubmitLocalInput(cmd);

        server.Tick(1.0f / 60.0f);
        client.Step(1.0f / 60.0f);

        if (client.IsConnected() && client.ServerTick() > 0) {
            connectedAndSynced = true;
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }

    REQUIRE(connectedAndSynced);
    REQUIRE(server.ConnectedClientCount() == 1);
    const auto snap = client.BuildSnapshot();
    REQUIRE(snap.actors.size() == 3); // 1 remote client + 2 server bots

    client.Disconnect();
    server.Shutdown();
}

#if !defined(__EMSCRIPTEN__)
namespace {

struct CapturedHttpReq {
    std::string method;
    std::string path;
    std::string rawHeaders;
    std::string body;
};

class LocalLoopbackHttpServer {
public:
    explicit LocalLoopbackHttpServer(int responseStatus = 200, std::string responseJson = R"({"ok":true})")
        : m_status(responseStatus), m_responseJson(std::move(responseJson)) {}

    ~LocalLoopbackHttpServer() { Stop(); }

    bool Start() {
#if defined(_WIN32)
        WSADATA wsa{};
        WSAStartup(MAKEWORD(2, 2), &wsa);
        SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        if (s == INVALID_SOCKET) return false;
#else
        int s = socket(AF_INET, SOCK_STREAM, 0);
        if (s < 0) return false;
#endif
        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        addr.sin_port = 0;
        if (bind(s, reinterpret_cast<const sockaddr*>(&addr), sizeof(addr)) != 0 ||
            listen(s, 8) != 0) {
#if defined(_WIN32)
            closesocket(s);
#else
            close(s);
#endif
            return false;
        }
        sockaddr_in bound{};
#if defined(_WIN32)
        int len = sizeof(bound);
#else
        socklen_t len = sizeof(bound);
#endif
        getsockname(s, reinterpret_cast<sockaddr*>(&bound), &len);
        m_port = ntohs(bound.sin_port);
        m_listenSock = static_cast<uintptr_t>(s);
        m_running.store(true);
        m_thread = std::thread([this]() { ServeLoop(); });
        return true;
    }

    void Stop() {
        m_running.store(false);
        const uintptr_t sock = m_listenSock.load();
        if (sock != ~uintptr_t(0)) {
#if defined(_WIN32)
            m_listenSock.store(~uintptr_t(0));
            closesocket(static_cast<SOCKET>(sock));
#else
            shutdown(static_cast<int>(sock), SHUT_RDWR);
#endif
        }
        if (m_thread.joinable()) {
            m_thread.join();
        }
#if !defined(_WIN32)
        const uintptr_t posixSock = m_listenSock.exchange(~uintptr_t(0));
        if (posixSock != ~uintptr_t(0)) {
            close(static_cast<int>(posixSock));
        }
#endif
    }

    uint16_t Port() const { return m_port; }

    std::vector<CapturedHttpReq> Requests() const {
        std::lock_guard<std::mutex> lock(m_mutex);
        return m_requests;
    }

private:
    void ServeLoop() {
        while (m_running.load()) {
            const uintptr_t sock = m_listenSock.load();
            if (sock == ~uintptr_t(0)) break;
#if defined(_WIN32)
            SOCKET client = accept(static_cast<SOCKET>(sock), nullptr, nullptr);
            if (client == INVALID_SOCKET) break;
#else
            struct pollfd pfd{};
            pfd.fd = static_cast<int>(sock);
            pfd.events = POLLIN;
            const int pr = poll(&pfd, 1, 25);
            if (pr < 0) {
                if (errno == EINTR) continue;
                break;
            }
            if (pr == 0) continue;
            if ((pfd.revents & (POLLERR | POLLHUP | POLLNVAL)) != 0 && (pfd.revents & POLLIN) == 0) {
                break;
            }
            int client = accept(static_cast<int>(sock), nullptr, nullptr);
            if (client < 0) {
                if (errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK) continue;
                break;
            }
#endif
            std::string raw;
            char buf[4096];
            size_t headerEnd = std::string::npos;
            size_t contentLen = 0;
            for (int iter = 0; iter < 64; ++iter) {
                const auto n = recv(client, buf, sizeof(buf), 0);
                if (n <= 0) break;
                raw.append(buf, static_cast<size_t>(n));
                if (headerEnd == std::string::npos) {
                    headerEnd = raw.find("\r\n\r\n");
                    if (headerEnd != std::string::npos) {
                        const std::string hdrs = raw.substr(0, headerEnd);
                        std::istringstream iss(hdrs);
                        std::string line;
                        while (std::getline(iss, line)) {
                            const size_t pos = line.find(':');
                            if (pos != std::string::npos) {
                                std::string k = line.substr(0, pos);
                                for (auto& ch : k) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
                                if (k == "content-length") {
                                    contentLen = static_cast<size_t>(std::strtoull(line.c_str() + pos + 1, nullptr, 10));
                                }
                            }
                        }
                    }
                }
                if (headerEnd != std::string::npos && raw.size() >= headerEnd + 4 + contentLen) {
                    break;
                }
            }

            if (headerEnd != std::string::npos) {
                const std::string hdrBlock = raw.substr(0, headerEnd);
                const size_t firstCrLf = hdrBlock.find("\r\n");
                const std::string reqLine = (firstCrLf == std::string::npos) ? hdrBlock : hdrBlock.substr(0, firstCrLf);
                std::istringstream rls(reqLine);
                CapturedHttpReq cap;
                rls >> cap.method >> cap.path;
                cap.rawHeaders = (firstCrLf == std::string::npos) ? std::string{} : hdrBlock.substr(firstCrLf + 2);
                cap.body = raw.substr(headerEnd + 4, std::min(contentLen, raw.size() - (headerEnd + 4)));
                {
                    std::lock_guard<std::mutex> lock(m_mutex);
                    m_requests.push_back(std::move(cap));
                }
            }

            std::ostringstream resp;
            resp << "HTTP/1.1 " << m_status << " OK\r\n"
                 << "Content-Type: application/json\r\n"
                 << "X-Test-Header: cross-platform\r\n"
                 << "Content-Length: " << m_responseJson.size() << "\r\n"
                 << "Connection: close\r\n\r\n"
                 << m_responseJson;
            const std::string wire = resp.str();
            send(client, wire.data(), static_cast<int>(wire.size()), 0);
#if defined(_WIN32)
            closesocket(client);
#else
            close(client);
#endif
        }
    }

    int m_status = 200;
    std::string m_responseJson;
    uint16_t m_port = 0;
    std::atomic<uintptr_t> m_listenSock{~uintptr_t(0)};
    std::atomic<bool> m_running{false};
    std::thread m_thread;
    mutable std::mutex m_mutex;
    std::vector<CapturedHttpReq> m_requests;
};

} // namespace

TEST_CASE("HttpClient parses URLs and executes sync and async HTTP requests", "[networking][http]") {
    const auto p1 = HttpClient::ParseUrl("https://api.example.com:8443/v1/stats?limit=5");
    REQUIRE(p1.valid);
    REQUIRE(p1.isHttps);
    REQUIRE(p1.host == "api.example.com");
    REQUIRE(p1.port == 8443);
    REQUIRE(p1.path == "/v1/stats?limit=5");

    const auto p2 = HttpClient::ParseUrl("http://[::1]:3000/auth/login");
    REQUIRE(p2.valid);
    REQUIRE_FALSE(p2.isHttps);
    REQUIRE(p2.host == "::1");
    REQUIRE(p2.port == 3000);
    REQUIRE(p2.path == "/auth/login");

    REQUIRE_FALSE(HttpClient::ParseUrl("ftp://invalid.local/foo").valid);
    REQUIRE(HttpClient::JoinUrl("http://127.0.0.1:3000/", "/auth/login") == "http://127.0.0.1:3000/auth/login");

    LocalLoopbackHttpServer srv(201, R"({"recorded":true})");
    REQUIRE(srv.Start());

    HttpClient http;
    const std::string url = "http://127.0.0.1:" + std::to_string(srv.Port()) + "/statistics/match-results";

    HttpRequest syncReq;
    syncReq.method = "GET";
    syncReq.url = url;
    const auto syncResp = http.RequestSync(syncReq);
    REQUIRE(syncResp.Ok());
    REQUIRE(syncResp.statusCode == 201);
    REQUIRE(syncResp.HeaderValue("x-test-header") == "cross-platform");
    REQUIRE(syncResp.body == R"({"recorded":true})");

    bool callbackCalled = false;
    HttpResponse asyncResp;
    http.PostJsonAsync(
        url,
        R"({"matchId":"m-123"})",
        [&](HttpResponse r) {
            callbackCalled = true;
            asyncResp = std::move(r);
        },
        {{"x-server-secret", "dev-server-secret"}},
        3000);

    for (int i = 0; i < 100 && !callbackCalled; ++i) {
        http.PollCallbacks();
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    REQUIRE(callbackCalled);
    REQUIRE(asyncResp.Ok());

    const auto captured = srv.Requests();
    REQUIRE(captured.size() == 2);
    REQUIRE(captured[1].method == "POST");
    REQUIRE(captured[1].path == "/statistics/match-results");
    REQUIRE(captured[1].body == R"({"matchId":"m-123"})");
    REQUIRE(captured[1].rawHeaders.find("dev-server-secret") != std::string::npos);

    http.Shutdown();
    srv.Stop();
}

TEST_CASE("ServerMatchSession posts authoritative match results to backend when match finishes", "[networking][backend]") {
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

    LocalLoopbackHttpServer backendStub(201, R"({"recorded":true})");
    REQUIRE(backendStub.Start());

    auto srvTransport = std::make_unique<ENetTransport>();
    gameplay::game_modes::ServerConfig srvCfg;
    srvCfg.port = 0;
    srvCfg.botCount = 2;
    srvCfg.durationOverrideSec = 0.04f;
    srvCfg.reportBotsInStats = true;
    srvCfg.backendUrl = "http://127.0.0.1:" + std::to_string(backendStub.Port());
    srvCfg.serverSecret = "secret-xyz";

    gameplay::game_modes::ServerMatchSession server;
    REQUIRE(server.Init(srvCfg, mapCfg, *mapModel, *tdm, wDb, std::move(srvTransport)));

    for (int i = 0; i < 10; ++i) {
        server.Tick(1.0f / 60.0f);
    }
    REQUIRE(server.Phase() == gameplay::game_modes::MatchPhase::Finished);
    REQUIRE(server.HasReportedMatch());

    for (int i = 0; i < 100 && backendStub.Requests().empty(); ++i) {
        server.Tick(1.0f / 60.0f);
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }

    const auto reqs = backendStub.Requests();
    REQUIRE(reqs.size() == 1);
    REQUIRE(reqs[0].method == "POST");
    REQUIRE(reqs[0].path == "/statistics/match-results");
    REQUIRE(reqs[0].rawHeaders.find("secret-xyz") != std::string::npos);

    const auto payload = nlohmann::json::parse(reqs[0].body);
    REQUIRE(payload["modeId"] == "tdm");
    REQUIRE(payload["participants"].size() == 2);

    server.Shutdown();
    backendStub.Stop();
}

TEST_CASE("LocalProfileStore persists backendUrl and auth session fields", "[progression][profile]") {
    const std::filesystem::path tmpPath = std::filesystem::temp_directory_path() / "fps_phase1_profile_test.json";
    std::error_code ec;
    std::filesystem::remove(tmpPath, ec);

    gameplay::progression::LocalProfileData saveData;
    saveData.backendUrl = "http://10.0.0.5:3000";
    saveData.authUsername = "ghost_op";
    saveData.authAccountId = "acc-1234";
    saveData.authToken = "tok-abcd";
    saveData.authRefreshToken = "ref-efgh";
    REQUIRE(gameplay::progression::LocalProfileStore::Save(saveData, tmpPath.string()));

    const auto loaded = gameplay::progression::LocalProfileStore::Load(tmpPath.string());
    REQUIRE(loaded.backendUrl == "http://10.0.0.5:3000");
    REQUIRE(loaded.authUsername == "ghost_op");
    REQUIRE(loaded.authAccountId == "acc-1234");
    REQUIRE(loaded.authToken == "tok-abcd");
    REQUIRE(loaded.authRefreshToken == "ref-efgh");

    std::filesystem::remove(tmpPath, ec);
}
#endif

TEST_CASE("NetProtocol v2 encodes/decodes ClientCommand, extended flags, and full WorldSnapshot state", "[networking][protocol][parity]") {
    ClientHelloPacket hello;
    hello.playerName = "StrikerOne";
    hello.authToken = "tok-xyz";
    hello.weaponId = "ar_scar";
    hello.operatorId = "striker";
    hello.skinIndex = 3;
    hello.opticId = "optic_acog";
    hello.barrelId = "barrel_suppressor";
    hello.ammoId = "ammo_ap";
    const auto helloBytes = NetProtocol::EncodeClientHello(hello);
    ClientHelloPacket decodedHello;
    REQUIRE(NetProtocol::DecodeClientHello(helloBytes.data(), helloBytes.size(), decodedHello));
    REQUIRE(decodedHello.operatorId == "striker");
    REQUIRE(decodedHello.skinIndex == 3);
    REQUIRE(decodedHello.opticId == "optic_acog");
    REQUIRE(decodedHello.barrelId == "barrel_suppressor");
    REQUIRE(decodedHello.ammoId == "ammo_ap");

    ServerWelcomePacket welcome;
    welcome.assignedActorId = 42;
    welcome.assignedTeamId = 1;
    welcome.modeId = "domination";
    welcome.modeDisplayName = "Domination";
    welcome.teamBased = true;
    welcome.scoreLimit = 200;
    welcome.mutatorFlags = 1u | (1u << 4);
    welcome.mutatorGravityScale = 0.55f;
    welcome.mutatorSpeedScale = 1.25f;
    const auto welBytes = NetProtocol::EncodeServerWelcome(welcome);
    ServerWelcomePacket decodedWelcome;
    REQUIRE(NetProtocol::DecodeServerWelcome(welBytes.data(), welBytes.size(), decodedWelcome));
    REQUIRE(decodedWelcome.modeDisplayName == "Domination");
    REQUIRE(decodedWelcome.scoreLimit == 200);
    REQUIRE(decodedWelcome.mutatorFlags == (1u | (1u << 4)));
    REQUIRE(decodedWelcome.mutatorGravityScale == Approx(0.55f));
    REQUIRE(decodedWelcome.mutatorSpeedScale == Approx(1.25f));

    ClientInputPacket inPkt;
    inPkt.cmd.sequenceId = 99;
    inPkt.cmd.pronePressed = true;
    inPkt.cmd.meleePressed = true;
    inPkt.cmd.interactHeld = true;
    inPkt.cmd.abilityPressed = true;
    inPkt.cmd.quickChatSlot = 4;
    inPkt.cmd.scorestreakSlot = 2;
    inPkt.cmd.weaponCycleDelta = -1;
    const auto inBytes = NetProtocol::EncodeClientInput(inPkt);
    ClientInputPacket decIn;
    REQUIRE(NetProtocol::DecodeClientInput(inBytes.data(), inBytes.size(), decIn));
    REQUIRE(decIn.cmd.pronePressed);
    REQUIRE(decIn.cmd.meleePressed);
    REQUIRE(decIn.cmd.interactHeld);
    REQUIRE(decIn.cmd.abilityPressed);
    REQUIRE(decIn.cmd.quickChatSlot == 4);
    REQUIRE(decIn.cmd.scorestreakSlot == 2);
    REQUIRE(decIn.cmd.weaponCycleDelta == -1);

    ClientCommandPacket cmdPkt;
    cmdPkt.type = ClientCommandType::SetAttachments;
    cmdPkt.attachmentIds = {"optic_acog", "barrel_suppressor", "mag_ext", "grip_vert", "laser_tac", "ammo_ap"};
    const auto cmdBytes = NetProtocol::EncodeClientCommand(cmdPkt);
    ClientCommandPacket decCmd;
    REQUIRE(NetProtocol::DecodeClientCommand(cmdBytes.data(), cmdBytes.size(), decCmd));
    REQUIRE(decCmd.type == ClientCommandType::SetAttachments);
    REQUIRE(decCmd.attachmentIds[0] == "optic_acog");
    REQUIRE(decCmd.attachmentIds[5] == "ammo_ap");

    WorldSnapshotPacket snap;
    snap.serverTick = 55;
    snap.hardpointZoneIndex = 2;
    snap.hardpointContested = true;
    snap.currentWave = 3;
    snap.bannerText = "SECTOR SECURED";
    snap.bannerTimer = 2.0f;
    snap.domZones.push_back(NetDomZone{"alpha", "ALPHA", glm::vec3(1, 0, 2), 4.5f, 0, 0.75f});
    snap.sndBomb = NetSndBomb{true, 0, glm::vec3(3, 0, 4), 28.5f, 1.0f, 0.25f};
    snap.tacticalPing = NetTacticalPing{true, true, glm::vec3(5, 1, 6), 6.0f, "ENEMY SPOTTED"};
    snap.pickups.push_back(NetWorldPickup{101, 1, glm::vec3(7, 0, 8), true, false});
    snap.destructibles.push_back(NetDestructible{500, 0, glm::vec3(9, 0.5f, 10), glm::vec3(0.4f), false, false});
    snap.projectiles.push_back(NetProjectile{2, false, false, false, false, glm::vec3(2, 1.5f, 3)});
    snap.bullets.push_back(NetBullet{glm::vec3(1, 2, 3), glm::vec3(0, 0, -100), 3, 0.5f});
    snap.recentAudio.push_back(NetAudioEvent{19, 0, 1, false, 7, glm::vec3(3, 0, 4)});
    snap.localFeedback.hasHitNotice = true;
    snap.localFeedback.hitDamage = 48.0f;
    snap.localFeedback.hitHeadshot = true;
    snap.localFeedback.newPopups.push_back(NetDamagePopup{glm::vec3(5, 1.7f, 6), 48.0f, true, false, false});

    std::vector<NetActorState> actors;
    const auto snapBytes = NetProtocol::EncodeWorldSnapshot(snap, nullptr);
    WorldSnapshotPacket decSnap;
    REQUIRE(NetProtocol::DecodeWorldSnapshot(snapBytes.data(), snapBytes.size(), decSnap, &actors));
    REQUIRE(decSnap.hardpointZoneIndex == 2);
    REQUIRE(decSnap.hardpointContested);
    REQUIRE(decSnap.bannerText == "SECTOR SECURED");
    REQUIRE(decSnap.domZones.size() == 1);
    REQUIRE(decSnap.domZones[0].name == "ALPHA");
    REQUIRE(decSnap.sndBomb.planted);
    REQUIRE(decSnap.tacticalPing.label == "ENEMY SPOTTED");
    REQUIRE(decSnap.pickups.size() == 1);
    REQUIRE(decSnap.destructibles.size() == 1);
    REQUIRE(decSnap.projectiles.size() == 1);
    REQUIRE(decSnap.bullets.size() == 1);
    REQUIRE(decSnap.recentAudio.size() == 1);
    REQUIRE(decSnap.localFeedback.hasHitNotice);
    REQUIRE(decSnap.localFeedback.hitHeadshot);
    REQUIRE(decSnap.localFeedback.newPopups.size() == 1);
}

TEST_CASE("Online multiplayer achieves mode, buy menu, throwable, ping, and CTF parity", "[networking][parity]") {
    engine::core::Log::Init();
    engine::core::Vfs::Init();

    engine::scene::MapConfig mapCfg;
    REQUIRE(engine::scene::MapConfig::LoadFromVfs("maps/training_compound.json", mapCfg));
    auto mapModel = engine::assets::GltfLoader::LoadFromVfs(mapCfg.visualModel);
    REQUIRE(mapModel.has_value());

    gameplay::weapons::WeaponDatabase wDb;
    REQUIRE(wDb.LoadFromVfs("config/weapons.json"));
    gameplay::weapons::AttachmentDatabase aDb;
    REQUIRE(aDb.LoadFromVfs("config/attachments.json"));
    gameplay::game_modes::GameModeDatabase mDb;
    REQUIRE(mDb.LoadFromVfs("config/game_modes.json"));

    // Part 1: Domination with mutators, 2 remote clients, Buy Menu commands, Throwables, and Quick-Chat Pings
    {
        const auto* dom = mDb.Find("domination");
        REQUIRE(dom != nullptr);

        auto srvTransport = std::make_unique<ENetTransport>();
        auto* srvRaw = srvTransport.get();
        gameplay::game_modes::ServerConfig srvCfg;
        srvCfg.port = 0;
        srvCfg.botCount = 0;
        srvCfg.snapshotRateHz = 30;
        srvCfg.mutatorFlags = static_cast<uint32_t>(gameplay::game_modes::MatchMutatorFlags::LowGravity);
        srvCfg.mutatorGravityScale = 0.50f;

        gameplay::game_modes::ServerMatchSession server;
        REQUIRE(server.Init(srvCfg, mapCfg, *mapModel, *dom, wDb, std::move(srvTransport)));
        const uint16_t port = srvRaw->BoundPort();
        REQUIRE(port != 0);

        gameplay::game_modes::ClientJoinLoadout loadout;
        loadout.operatorId = "striker";
        loadout.skinIndex = 2;
        loadout.attachments.opticId = "optic_acog";

        gameplay::game_modes::RemoteClientAuthority c1;
        c1.SetWeaponDatabase(&wDb, &aDb);
        c1.SetJoinLoadout(loadout);
        REQUIRE(c1.Connect("127.0.0.1", port, "AlphaOp", "ar_m4", mapCfg, *mapModel, std::make_unique<ENetTransport>()));

        gameplay::game_modes::RemoteClientAuthority c2;
        c2.SetWeaponDatabase(&wDb, &aDb);
        REQUIRE(c2.Connect("127.0.0.1", port, "BravoOp", "ar_scar", mapCfg, *mapModel, std::make_unique<ENetTransport>()));

        uint32_t seq = 1;
        auto pumpBoth = [&](int steps, engine::input::PlayerInputCmd cmd1 = {}) {
            for (int i = 0; i < steps; ++i) {
                cmd1.sequenceId = ++seq;
                c1.SubmitLocalInput(cmd1);
                engine::input::PlayerInputCmd cmd2{};
                cmd2.sequenceId = seq;
                c2.SubmitLocalInput(cmd2);
                server.Tick(1.0f / 60.0f);
                c1.Step(1.0f / 60.0f);
                c2.Step(1.0f / 60.0f);
                std::this_thread::sleep_for(std::chrono::milliseconds(3));
            }
        };

        for (int i = 0; i < 60 && (!c1.IsConnected() || !c2.IsConnected() || c1.ServerTick() == 0 || c2.ServerTick() == 0); ++i) {
            pumpBoth(1);
        }
        REQUIRE(c1.IsConnected());
        REQUIRE(c2.IsConnected());

        const auto snap1 = c1.BuildSnapshot();
        const auto wv1 = c1.BuildWorldView();
        REQUIRE(snap1.modeId == "domination");
        REQUIRE(snap1.teamBased);
        REQUIRE(wv1.activeMutatorFlags == srvCfg.mutatorFlags);
        REQUIRE(wv1.domZones.size() >= 3);
        REQUIRE_FALSE(wv1.worldPickups.empty());
        REQUIRE_FALSE(wv1.destructibles.empty());
        REQUIRE(wv1.ladders.size() == 2);
        REQUIRE(wv1.local.valid);
        REQUIRE(wv1.local.buyAllowed);
        REQUIRE(wv1.local.weaponId == "ar_m4");

        // Buy Menu parity: buy Smoke grenade ($200), Tac Helmet ($850), and swap loadout to SMG; C2 buys C4 + Plate
        REQUIRE(c1.SendBuyThrowable(gameplay::game_modes::ThrowableKind::Smoke));
        REQUIRE(c1.SendBuyArmor(gameplay::combat::ArmorTier::TacticalHelmet));
        REQUIRE(c1.SendSetWeapon("smg_mp5"));
        REQUIRE(c2.SendBuyC4Satchel());
        REQUIRE(c2.SendBuyArmorPlate());
        pumpBoth(16);

        const auto wvAfterBuy = c1.BuildWorldView();
        const auto wv2AfterBuy = c2.BuildWorldView();
        const auto* net1 = c1.LocalNetState();
        REQUIRE(net1 != nullptr);
        REQUIRE(net1->maxArmor >= 100.0f);
        REQUIRE(net1->credits < 1200);
        REQUIRE(wvAfterBuy.local.throwableCounts[static_cast<size_t>(gameplay::game_modes::ThrowableKind::Smoke)] == 2);
        REQUIRE(wvAfterBuy.local.weaponId == "smg_mp5");
        REQUIRE(wv2AfterBuy.local.c4Charges == 1);
        REQUIRE(wv2AfterBuy.local.spareArmorPlates == 2);

        // Tactical Ping / Quick-Chat parity replicates from C1 to both C1 and C2
        engine::input::PlayerInputCmd pingCmd{};
        pingCmd.quickChatSlot = 4; // ENEMY SPOTTED
        pingCmd.throwGrenadePressed = true;
        pumpBoth(1, pingCmd);
        pumpBoth(12);

        const auto wv1Ping = c1.BuildWorldView();
        const auto wv2Ping = c2.BuildWorldView();
        REQUIRE(wv1Ping.tacticalPing.active);
        REQUIRE(wv1Ping.tacticalPing.label == "ENEMY SPOTTED");
        REQUIRE(wv2Ping.tacticalPing.active);
        REQUIRE(wv2Ping.tacticalPing.label == "ENEMY SPOTTED");
        REQUIRE_FALSE(wv2Ping.projectiles.empty());

        c1.Disconnect();
        c2.Disconnect();
        server.Shutdown();
    }

    // Part 2: CTF mode replication check
    {
        const auto* ctf = mDb.Find("ctf");
        REQUIRE(ctf != nullptr);
        auto srvTransport = std::make_unique<ENetTransport>();
        auto* srvRaw = srvTransport.get();
        gameplay::game_modes::ServerConfig srvCfg;
        srvCfg.port = 0;
        srvCfg.botCount = 2;
        srvCfg.snapshotRateHz = 30;
        gameplay::game_modes::ServerMatchSession server;
        REQUIRE(server.Init(srvCfg, mapCfg, *mapModel, *ctf, wDb, std::move(srvTransport)));

        gameplay::game_modes::RemoteClientAuthority client;
        client.SetWeaponDatabase(&wDb, &aDb);
        REQUIRE(client.Connect("127.0.0.1", srvRaw->BoundPort(), "Runner", "smg_mp5", mapCfg, *mapModel, std::make_unique<ENetTransport>()));
        for (int i = 0; i < 60 && (!client.IsConnected() || client.ServerTick() == 0); ++i) {
            engine::input::PlayerInputCmd cmd{};
            cmd.sequenceId = static_cast<uint32_t>(i + 1);
            client.SubmitLocalInput(cmd);
            server.Tick(1.0f / 60.0f);
            client.Step(1.0f / 60.0f);
            std::this_thread::sleep_for(std::chrono::milliseconds(3));
        }
        REQUIRE(client.IsConnected());
        const auto snap = client.BuildSnapshot();
        const auto wv = client.BuildWorldView();
        REQUIRE(snap.modeId == "ctf");
        REQUIRE(wv.flags[0].atHome);
        REQUIRE(wv.flags[1].atHome);

        client.Disconnect();
        server.Shutdown();
    }
}

TEST_CASE("VoiceCodec ADPCM and NetProtocol v3 Comms round-trip cleanly", "[audio][networking][comms]") {
    using namespace engine::audio;

    // Generate 20ms 440 Hz tone at 16 kHz mono
    std::vector<int16_t> pcm(kVoiceFrameSamples, 0);
    for (size_t i = 0; i < kVoiceFrameSamples; ++i) {
        const float phase = 2.0f * 3.14159265f * 440.0f * static_cast<float>(i) / static_cast<float>(kVoiceSampleRate);
        pcm[i] = static_cast<int16_t>(std::sin(phase) * 12000.0f);
    }
    const float srcRms = VoiceCodec::ComputeRmsLevel(pcm.data(), pcm.size());
    REQUIRE(srcRms > 0.20f);

    std::vector<uint8_t> encoded;
    REQUIRE(VoiceCodec::EncodeAdpcmFrame(pcm.data(), pcm.size(), encoded));
    REQUIRE(encoded.size() == 165u); // 5-byte state/count header + 160 packed 4-bit nibbles
    REQUIRE(encoded.size() < pcm.size() * sizeof(int16_t));

    std::vector<int16_t> decoded;
    REQUIRE(VoiceCodec::DecodeAdpcmFrame(encoded.data(), encoded.size(), decoded));
    REQUIRE(decoded.size() == kVoiceFrameSamples);
    const float decRms = VoiceCodec::ComputeRmsLevel(decoded.data(), decoded.size());
    REQUIRE(decRms == Approx(srcRms).margin(0.06f));

    // Reject truncated/malformed payloads cleanly
    std::vector<uint8_t> badFrame = {1, 2};
    std::vector<int16_t> badDecoded;
    std::vector<uint8_t> badEncoded;
    REQUIRE_FALSE(VoiceCodec::DecodeAdpcmFrame(badFrame.data(), badFrame.size(), badDecoded));
    REQUIRE_FALSE(VoiceCodec::EncodeAdpcmFrame(pcm.data(), 0, badEncoded));

    // ChatMessagePacket round-trip
    ChatMessagePacket chatIn;
    chatIn.senderActorId = 7;
    chatIn.senderTeamId = 1;
    chatIn.channel = ChatChannel::Team;
    chatIn.senderName = "Spectre";
    chatIn.text = "Hold B site, smoke mid!";
    const auto chatBytes = NetProtocol::EncodeChatMessage(chatIn);
    ChatMessagePacket chatOut;
    REQUIRE(NetProtocol::DecodeChatMessage(chatBytes.data(), chatBytes.size(), chatOut));
    REQUIRE(chatOut.senderActorId == 7);
    REQUIRE(chatOut.senderTeamId == 1);
    REQUIRE(chatOut.channel == ChatChannel::Team);
    REQUIRE(chatOut.senderName == "Spectre");
    REQUIRE(chatOut.text == "Hold B site, smoke mid!");

    // VoiceFramePacket round-trip + oversized rejection
    VoiceFramePacket voiceIn;
    voiceIn.speakerActorId = 9;
    voiceIn.speakerTeamId = 0;
    voiceIn.scope = VoiceScope::Proximity;
    voiceIn.sequence = 42;
    voiceIn.worldPos = glm::vec3(12.5f, 1.7f, -4.25f);
    voiceIn.encodedAudio = encoded;
    const auto voiceBytes = NetProtocol::EncodeVoiceFrame(voiceIn);
    VoiceFramePacket voiceOut;
    REQUIRE(NetProtocol::DecodeVoiceFrame(voiceBytes.data(), voiceBytes.size(), voiceOut));
    REQUIRE(voiceOut.speakerActorId == 9);
    REQUIRE(voiceOut.scope == VoiceScope::Proximity);
    REQUIRE(voiceOut.sequence == 42);
    REQUIRE(voiceOut.worldPos.x == Approx(12.5f).margin(0.01f));
    REQUIRE(voiceOut.encodedAudio == encoded);

    REQUIRE_FALSE(NetProtocol::DecodeChatMessage(chatBytes.data(), 3, chatOut));
    REQUIRE_FALSE(NetProtocol::DecodeVoiceFrame(voiceBytes.data(), 6, voiceOut));
}

TEST_CASE("Online ServerMatchSession routes Team/All chat, rate limits spam, and isolates Squad/Proximity VOIP", "[networking][comms]") {
    engine::core::Log::Init();
    engine::core::Vfs::Init();

    engine::scene::MapConfig mapCfg;
    REQUIRE(engine::scene::MapConfig::LoadFromVfs("maps/training_compound.json", mapCfg));
    auto mapModel = engine::assets::GltfLoader::LoadFromVfs(mapCfg.visualModel);
    REQUIRE(mapModel.has_value());

    gameplay::weapons::WeaponDatabase wDb;
    REQUIRE(wDb.LoadFromVfs("config/weapons.json"));
    gameplay::weapons::AttachmentDatabase aDb;
    REQUIRE(aDb.LoadFromVfs("config/attachments.json"));
    gameplay::game_modes::GameModeDatabase mDb;
    REQUIRE(mDb.LoadFromVfs("config/game_modes.json"));
    const auto* tdm = mDb.Find("tdm");
    REQUIRE(tdm != nullptr);

    auto srvTransport = std::make_unique<ENetTransport>();
    auto* srvRaw = srvTransport.get();
    gameplay::game_modes::ServerConfig srvCfg;
    srvCfg.port = 0;
    srvCfg.botCount = 0;
    srvCfg.snapshotRateHz = 30;

    gameplay::game_modes::ServerMatchSession server;
    REQUIRE(server.Init(srvCfg, mapCfg, *mapModel, *tdm, wDb, std::move(srvTransport)));
    const uint16_t port = srvRaw->BoundPort();
    REQUIRE(port != 0);

    gameplay::game_modes::RemoteClientAuthority c1;
    gameplay::game_modes::RemoteClientAuthority c2;
    gameplay::game_modes::RemoteClientAuthority c3;
    c1.SetWeaponDatabase(&wDb, &aDb);
    c2.SetWeaponDatabase(&wDb, &aDb);
    c3.SetWeaponDatabase(&wDb, &aDb);

    REQUIRE(c1.Connect("127.0.0.1", port, "Alpha1", "ar_m4", mapCfg, *mapModel, std::make_unique<ENetTransport>()));
    for (int i = 0; i < 40 && (!c1.IsConnected() || c1.ServerTick() == 0); ++i) {
        server.Tick(1.0f / 60.0f);
        c1.Step(1.0f / 60.0f);
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    REQUIRE(c1.IsConnected());

    REQUIRE(c2.Connect("127.0.0.1", port, "Bravo1", "ar_scar", mapCfg, *mapModel, std::make_unique<ENetTransport>()));
    for (int i = 0; i < 40 && (!c2.IsConnected() || c2.ServerTick() == 0); ++i) {
        server.Tick(1.0f / 60.0f);
        c1.Step(1.0f / 60.0f);
        c2.Step(1.0f / 60.0f);
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    REQUIRE(c2.IsConnected());

    REQUIRE(c3.Connect("127.0.0.1", port, "Alpha2", "smg_mp5", mapCfg, *mapModel, std::make_unique<ENetTransport>()));
    uint32_t seq = 1;
    auto pumpAll = [&](int steps) {
        for (int i = 0; i < steps; ++i) {
            engine::input::PlayerInputCmd cmd{};
            cmd.sequenceId = ++seq;
            c1.SubmitLocalInput(cmd);
            c2.SubmitLocalInput(cmd);
            c3.SubmitLocalInput(cmd);
            server.Tick(1.0f / 60.0f);
            c1.Step(1.0f / 60.0f);
            c2.Step(1.0f / 60.0f);
            c3.Step(1.0f / 60.0f);
            std::this_thread::sleep_for(std::chrono::milliseconds(3));
        }
    };
    for (int i = 0; i < 50 && (!c3.IsConnected() || c3.ServerTick() == 0); ++i) {
        pumpAll(1);
    }
    REQUIRE(c3.IsConnected());

    const auto* st1 = c1.LocalNetState();
    const auto* st2 = c2.LocalNetState();
    const auto* st3 = c3.LocalNetState();
    REQUIRE(st1 != nullptr);
    REQUIRE(st2 != nullptr);
    REQUIRE(st3 != nullptr);
    REQUIRE(st1->teamId == 0);
    REQUIRE(st2->teamId == 1);
    REQUIRE(st3->teamId == 0);

    // 1. System broadcast + Team chat isolation + All chat broadcast
    server.BroadcastSystemChat("Comms check online");
    REQUIRE(c1.SendChatMessage(ChatChannel::Team, "Rotate to warehouse"));
    REQUIRE(c1.SendChatMessage(ChatChannel::All, "Good luck all"));
    pumpAll(14);

    auto hasMsg = [](const std::vector<gameplay::game_modes::CommChatEntry>& log, const std::string& needle, ChatChannel ch) {
        for (const auto& entry : log) {
            if (entry.channel == ch && entry.text == needle) return true;
        }
        return false;
    };
    REQUIRE(hasMsg(c1.ChatHistory(), "Comms check online", ChatChannel::System));
    REQUIRE(hasMsg(c2.ChatHistory(), "Comms check online", ChatChannel::System));
    REQUIRE(hasMsg(c3.ChatHistory(), "Comms check online", ChatChannel::System));

    REQUIRE(hasMsg(c1.ChatHistory(), "Rotate to warehouse", ChatChannel::Team));
    REQUIRE(hasMsg(c3.ChatHistory(), "Rotate to warehouse", ChatChannel::Team));
    REQUIRE_FALSE(hasMsg(c2.ChatHistory(), "Rotate to warehouse", ChatChannel::Team));

    REQUIRE(hasMsg(c1.ChatHistory(), "Good luck all", ChatChannel::All));
    REQUIRE(hasMsg(c2.ChatHistory(), "Good luck all", ChatChannel::All));
    REQUIRE(hasMsg(c3.ChatHistory(), "Good luck all", ChatChannel::All));

    // 2. Chat rate limit (server drops excess beyond 6 msgs/4s from c2)
    for (int m = 0; m < 9; ++m) {
        c2.SendChatMessage(ChatChannel::All, "Spam_" + std::to_string(m));
    }
    pumpAll(16);
    int spamDeliveredToC1 = 0;
    for (const auto& entry : c1.ChatHistory()) {
        if (entry.senderActorId == c2.LocalActorId()) ++spamDeliveredToC1;
    }
    REQUIRE(spamDeliveredToC1 <= 6);
    REQUIRE(spamDeliveredToC1 >= 1);

    // 3. Squad VOIP routes strictly to teammate Alpha2 (c3), not Bravo1 (c2)
    std::vector<int16_t> voicePcm(engine::audio::kVoiceFrameSamples, 0);
    for (size_t i = 0; i < voicePcm.size(); ++i) {
        const float phase = 2.0f * 3.14159265f * 330.0f * static_cast<float>(i) / 16000.0f;
        voicePcm[i] = static_cast<int16_t>(std::sin(phase) * 9000.0f);
    }
    (void)c1.DrainDecodedVoiceEvents();
    (void)c2.DrainDecodedVoiceEvents();
    (void)c3.DrainDecodedVoiceEvents();

    REQUIRE(c1.SendVoiceFrame(VoiceScope::Squad, voicePcm.data(), voicePcm.size()));
    std::vector<gameplay::game_modes::DecodedVoiceEvent> c3SquadEvents;
    for (int w = 0; w < 30 && c3SquadEvents.empty(); ++w) {
        pumpAll(1);
        auto chunk = c3.DrainDecodedVoiceEvents();
        c3SquadEvents.insert(c3SquadEvents.end(), chunk.begin(), chunk.end());
    }
    pumpAll(4);

    const auto c2SquadEvents = c2.DrainDecodedVoiceEvents();
    REQUIRE(c2SquadEvents.empty());
    REQUIRE(c3SquadEvents.size() == 1);
    REQUIRE(c3SquadEvents[0].speakerActorId == c1.LocalActorId());
    REQUIRE(c3SquadEvents[0].scope == VoiceScope::Squad);
    REQUIRE(c3SquadEvents[0].samples.size() == engine::audio::kVoiceFrameSamples);
    REQUIRE_FALSE(c3.ActiveSpeakers().empty());
    REQUIRE(c3.ActiveSpeakers()[0].displayName == "Alpha1");

    // 4. Proximity VOIP delivery + client-side proximity/mute opt-outs
    const float c1ToC3Dist = glm::distance(st1->position, st3->position);
    REQUIRE(c1ToC3Dist < 32.0f);
    REQUIRE(c1.SendVoiceFrame(VoiceScope::Proximity, voicePcm.data(), voicePcm.size()));
    std::vector<gameplay::game_modes::DecodedVoiceEvent> c3ProxEvents;
    for (int w = 0; w < 30 && c3ProxEvents.empty(); ++w) {
        pumpAll(1);
        auto chunk = c3.DrainDecodedVoiceEvents();
        c3ProxEvents.insert(c3ProxEvents.end(), chunk.begin(), chunk.end());
    }
    pumpAll(4);
    REQUIRE(c3ProxEvents.size() == 1);
    REQUIRE(c3ProxEvents[0].scope == VoiceScope::Proximity);

    const float c1ToC2Dist = glm::distance(st1->position, st2->position);
    const auto c2ProxEvents = c2.DrainDecodedVoiceEvents();
    if (c1ToC2Dist <= 32.0f) {
        REQUIRE(c2ProxEvents.size() == 1);
        REQUIRE(c2ProxEvents[0].scope == VoiceScope::Proximity);
    } else {
        REQUIRE(c2ProxEvents.empty());
    }

    // Disabling proximity on c3 filters out Proximity frames while still accepting Squad frames
    c3.SetVoiceReceiveSettings(false, false);
    REQUIRE(c1.SendVoiceFrame(VoiceScope::Proximity, voicePcm.data(), voicePcm.size()));
    REQUIRE(c1.SendVoiceFrame(VoiceScope::Squad, voicePcm.data(), voicePcm.size()));
    std::vector<gameplay::game_modes::DecodedVoiceEvent> c3Filtered;
    for (int w = 0; w < 30 && c3Filtered.empty(); ++w) {
        pumpAll(1);
        auto chunk = c3.DrainDecodedVoiceEvents();
        c3Filtered.insert(c3Filtered.end(), chunk.begin(), chunk.end());
    }
    pumpAll(4);
    REQUIRE(c3Filtered.size() == 1);
    REQUIRE(c3Filtered[0].scope == VoiceScope::Squad);

    // Muting VOIP completely suppresses incoming decoded frames
    c3.SetVoiceReceiveSettings(true, true);
    REQUIRE(c1.SendVoiceFrame(VoiceScope::Squad, voicePcm.data(), voicePcm.size()));
    pumpAll(10);
    REQUIRE(c3.DrainDecodedVoiceEvents().empty());

    c1.Disconnect();
    c2.Disconnect();
    c3.Disconnect();
    server.Shutdown();
}

TEST_CASE("LocalProfileStore persists VOIP and text chat preferences", "[progression][comms]") {
    namespace fs = std::filesystem;
    const fs::path tmpPath = fs::temp_directory_path() / "ironline_comms_profile_test.json";
    std::error_code ec;
    fs::remove(tmpPath, ec);

    gameplay::progression::LocalProfileData out;
    out.playerName = "CommsTester";
    out.voiceVolume = 0.72f;
    out.voiceChatMode = 2; // Open Mic
    out.voiceProximityEnabled = false;
    out.micGateThreshold = 0.045f;
    out.textChatEnabled = false;
    REQUIRE(gameplay::progression::LocalProfileStore::Save(out, tmpPath.string()));

    const gameplay::progression::LocalProfileData loaded =
        gameplay::progression::LocalProfileStore::Load(tmpPath.string());
    REQUIRE(loaded.voiceVolume == Approx(0.72f).margin(0.01f));
    REQUIRE(loaded.voiceChatMode == 2);
    REQUIRE_FALSE(loaded.voiceProximityEnabled);
    REQUIRE(loaded.micGateThreshold == Approx(0.045f).margin(0.005f));
    REQUIRE_FALSE(loaded.textChatEnabled);

    fs::remove(tmpPath, ec);
}

TEST_CASE("Online ServerMatchSession replicates DeployableGadget purchase and placement", "[networking][gadgets]") {
    engine::core::Log::Init();
    engine::core::Vfs::Init();

    // NetProtocol v4 WorldSnapshot gadget round-trip check
    {
        WorldSnapshotPacket pkt;
        pkt.serverTick = 12;
        pkt.deployableGadgets.push_back(NetDeployableGadget{
            7u, 1u, 0u, static_cast<uint8_t>(gameplay::game_modes::GadgetKind::SentryTurret),
            glm::vec3(3.0f, 0.0f, -4.0f), 45.0f, 140.0f, 160.0f, 30.0f, 1.5f, true
        });
        const auto bytes = NetProtocol::EncodeWorldSnapshot(pkt, nullptr);
        WorldSnapshotPacket out;
        std::vector<NetActorState> actors;
        REQUIRE(NetProtocol::DecodeWorldSnapshot(bytes.data(), bytes.size(), out, &actors));
        REQUIRE(out.deployableGadgets.size() == 1u);
        REQUIRE(out.deployableGadgets[0].id == 7u);
        REQUIRE(out.deployableGadgets[0].kind == static_cast<uint8_t>(gameplay::game_modes::GadgetKind::SentryTurret));
        REQUIRE(out.deployableGadgets[0].firing);
        REQUIRE(out.deployableGadgets[0].empDisabledSec == Approx(1.5f).margin(0.01f));
    }

    engine::scene::MapConfig mapCfg;
    REQUIRE(engine::scene::MapConfig::LoadFromVfs("maps/training_compound.json", mapCfg));
    auto mapModel = engine::assets::GltfLoader::LoadFromVfs(mapCfg.visualModel);
    REQUIRE(mapModel.has_value());

    gameplay::weapons::WeaponDatabase wDb;
    REQUIRE(wDb.LoadFromVfs("config/weapons.json"));
    gameplay::weapons::AttachmentDatabase aDb;
    REQUIRE(aDb.LoadFromVfs("config/attachments.json"));
    gameplay::game_modes::GameModeDatabase mDb;
    REQUIRE(mDb.LoadFromVfs("config/game_modes.json"));
    const auto* tdm = mDb.Find("tdm");
    REQUIRE(tdm != nullptr);

    auto srvTransport = std::make_unique<ENetTransport>();
    auto* srvRaw = srvTransport.get();
    gameplay::game_modes::ServerConfig srvCfg;
    srvCfg.port = 0;
    srvCfg.botCount = 0;
    srvCfg.snapshotRateHz = 30;
    gameplay::game_modes::ServerMatchSession server;
    REQUIRE(server.Init(srvCfg, mapCfg, *mapModel, *tdm, wDb, std::move(srvTransport)));
    const uint16_t port = srvRaw->BoundPort();

    gameplay::game_modes::RemoteClientAuthority c1;
    gameplay::game_modes::RemoteClientAuthority c2;
    c1.SetWeaponDatabase(&wDb, &aDb);
    c2.SetWeaponDatabase(&wDb, &aDb);
    REQUIRE(c1.Connect("127.0.0.1", port, "Engineer", "ar_m4", mapCfg, *mapModel, std::make_unique<ENetTransport>()));
    REQUIRE(c2.Connect("127.0.0.1", port, "Observer", "ar_scar", mapCfg, *mapModel, std::make_unique<ENetTransport>()));

    uint32_t seq = 1;
    auto pumpBoth = [&](int steps, bool deployOnce = false) {
        for (int i = 0; i < steps; ++i) {
            engine::input::PlayerInputCmd cmd1{};
            cmd1.sequenceId = ++seq;
            cmd1.deployGadgetPressed = (deployOnce && i == 0);
            c1.SubmitLocalInput(cmd1);
            engine::input::PlayerInputCmd cmd2{};
            cmd2.sequenceId = seq;
            c2.SubmitLocalInput(cmd2);
            server.Tick(1.0f / 60.0f);
            c1.Step(1.0f / 60.0f);
            c2.Step(1.0f / 60.0f);
            std::this_thread::sleep_for(std::chrono::milliseconds(3));
        }
    };
    for (int i = 0; i < 60 && (!c1.IsConnected() || !c2.IsConnected() || c1.ServerTick() == 0 || c2.ServerTick() == 0); ++i) {
        pumpBoth(1);
    }
    REQUIRE(c1.IsConnected());
    REQUIRE(c2.IsConnected());

    REQUIRE(c1.SendBuyGadget(gameplay::game_modes::GadgetKind::SentryTurret));
    pumpBoth(14);
    const auto wvHeld = c1.BuildWorldView();
    REQUIRE(wvHeld.local.heldGadget == gameplay::game_modes::GadgetKind::SentryTurret);
    REQUIRE(wvHeld.local.gadgetCharges == 1u);

    pumpBoth(14, true);
    const auto wv1 = c1.BuildWorldView();
    const auto wv2 = c2.BuildWorldView();
    REQUIRE(wv1.local.gadgetCharges == 0u);
    REQUIRE(wv1.deployableGadgets.size() == 1u);
    REQUIRE(wv1.deployableGadgets[0].kind == gameplay::game_modes::GadgetKind::SentryTurret);
    REQUIRE(wv2.deployableGadgets.size() == 1u);
    REQUIRE(wv2.deployableGadgets[0].ownerActorId == c1.LocalActorId());

    c1.Disconnect();
    c2.Disconnect();
    server.Shutdown();
}

TEST_CASE("ServerMatchSession builds Ranked ELO reports and anti-cheat replay review payloads", "[m5][ranked][anticheat]") {
    using namespace engine::networking;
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
    srvCfg.botCount = 1;
    srvCfg.queueType = "ranked";
    srvCfg.maxPacketsPerSecondPerClient = 6;
    gameplay::game_modes::ServerMatchSession server;
    REQUIRE(server.Init(srvCfg, mapCfg, *mapModel, *tdm, wDb, std::move(srvTransport)));
    const uint16_t port = srvRaw->BoundPort();

    gameplay::game_modes::RemoteClientAuthority c1;
    REQUIRE(c1.Connect("127.0.0.1", port, "RankedTester", "ar_m4", mapCfg, *mapModel, std::make_unique<ENetTransport>()));

    uint32_t seq = 1;
    for (int i = 0; i < 40 && (!c1.IsConnected() || c1.ServerTick() == 0); ++i) {
        engine::input::PlayerInputCmd cmd{};
        cmd.sequenceId = ++seq;
        c1.SubmitLocalInput(cmd);
        server.Tick(1.0f / 60.0f);
        c1.Step(1.0f / 60.0f);
        std::this_thread::sleep_for(std::chrono::milliseconds(3));
    }
    REQUIRE(c1.IsConnected());

    // Pump > 6 packets inside a single tick window to trigger RateLimitExceeded audit + capture replay frames
    for (int i = 0; i < 14; ++i) {
        engine::input::PlayerInputCmd burst{};
        burst.sequenceId = ++seq;
        c1.SubmitLocalInput(burst);
    }
    for (int f = 0; f < 10; ++f) {
        server.Tick(1.0f / 60.0f);
        c1.Step(1.0f / 60.0f);
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }

    const auto matchJson = nlohmann::json::parse(server.BuildMatchResultJson());
    REQUIRE(matchJson.value("queueType", std::string{}) == "ranked");
    REQUIRE(matchJson["participants"].is_array());
    REQUIRE_FALSE(matchJson["participants"].empty());

    const auto acJson = nlohmann::json::parse(server.BuildAntiCheatReportJson());
    REQUIRE(acJson.value("warningCount", 0u) >= 1u);
    REQUIRE(acJson["suspects"].is_array());
    REQUIRE_FALSE(acJson["suspects"].empty());
    REQUIRE(acJson["suspects"][0].value("riskScore", 0u) >= 12u);
    REQUIRE(acJson["events"].is_array());
    REQUIRE_FALSE(acJson["events"].empty());
    REQUIRE(acJson["replayFrames"].is_array());
    REQUIRE_FALSE(acJson["replayFrames"].empty());

    c1.Disconnect();
    server.Shutdown();
}
