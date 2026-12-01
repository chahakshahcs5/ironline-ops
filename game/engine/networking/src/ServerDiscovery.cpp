#include "engine/networking/ServerDiscovery.hpp"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <sstream>
#include <string>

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
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

namespace engine::networking {

namespace {

constexpr uintptr_t kInvalidSock = ~uintptr_t(0);

void CloseSocketHandle(uintptr_t& sock) {
    if (sock == kInvalidSock) return;
#if defined(_WIN32)
    closesocket(static_cast<SOCKET>(sock));
#elif !defined(__EMSCRIPTEN__)
    close(static_cast<int>(sock));
#endif
    sock = kInvalidSock;
}

#if !defined(__EMSCRIPTEN__)
uint64_t NowMillis() {
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch());
    return static_cast<uint64_t>(ms.count());
}

void EnsureSocketsInit() {
#if defined(_WIN32)
    static bool initialized = false;
    if (!initialized) {
        WSADATA wsa{};
        WSAStartup(MAKEWORD(2, 2), &wsa);
        initialized = true;
    }
#endif
}

bool SetNonBlocking(uintptr_t sock) {
#if defined(_WIN32)
    u_long mode = 1;
    return ioctlsocket(static_cast<SOCKET>(sock), FIONBIO, &mode) == 0;
#else
    const int flags = fcntl(static_cast<int>(sock), F_GETFL, 0);
    return (flags >= 0) && (fcntl(static_cast<int>(sock), F_SETFL, flags | O_NONBLOCK) == 0);
#endif
}

std::string SanitizeField(std::string s) {
    std::replace(s.begin(), s.end(), '|', ' ');
    return s;
}
#endif

} // namespace

LanDiscoveryResponder::~LanDiscoveryResponder() {
    Stop();
}

bool LanDiscoveryResponder::Start(uint16_t listenPort) {
    Stop();
#if defined(__EMSCRIPTEN__)
    (void)listenPort;
    return false;
#else
    EnsureSocketsInit();
    const uintptr_t s = static_cast<uintptr_t>(socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP));
    if (s == kInvalidSock) {
        return false;
    }

    const int reuse = 1;
    setsockopt(static_cast<int>(s), SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&reuse), sizeof(reuse));
    if (!SetNonBlocking(s)) {
        uintptr_t tmp = s;
        CloseSocketHandle(tmp);
        return false;
    }

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons(listenPort);
    if (bind(static_cast<int>(s), reinterpret_cast<const sockaddr*>(&addr), sizeof(addr)) != 0) {
        uintptr_t tmp = s;
        CloseSocketHandle(tmp);
        return false;
    }

    sockaddr_in bound{};
#if defined(_WIN32)
    int boundLen = sizeof(bound);
#else
    socklen_t boundLen = sizeof(bound);
#endif
    if (getsockname(static_cast<int>(s), reinterpret_cast<sockaddr*>(&bound), &boundLen) == 0) {
        m_boundPort = ntohs(bound.sin_port);
    } else {
        m_boundPort = listenPort;
    }
    m_socket = s;
    return true;
#endif
}

void LanDiscoveryResponder::Stop() {
    CloseSocketHandle(m_socket);
    m_boundPort = 0;
}

void LanDiscoveryResponder::Update(const DiscoveredServerInfo& info) {
#if !defined(__EMSCRIPTEN__)
    if (m_socket == kInvalidSock) return;
    char buf[256];
    sockaddr_in from{};
    for (int i = 0; i < 8; ++i) {
#if defined(_WIN32)
        int fromLen = sizeof(from);
#else
        socklen_t fromLen = sizeof(from);
#endif
        const int n = recvfrom(
            static_cast<int>(m_socket),
            buf,
            sizeof(buf) - 1,
            0,
            reinterpret_cast<sockaddr*>(&from),
            &fromLen);
        if (n <= 0) break;
        buf[n] = '\0';
        const std::string msg(buf, static_cast<size_t>(n));
        if (msg.rfind("FPS4_DISCOVER_REQ|", 0) != 0) continue;

        const std::string nonce = msg.substr(18);
        const std::string reply =
            "FPS4_DISCOVER_RSP|" + nonce + "|" +
            std::to_string(info.gamePort) + "|" +
            SanitizeField(info.serverName) + "|" +
            SanitizeField(info.mapName) + "|" +
            SanitizeField(info.modeId) + "|" +
            std::to_string(info.playerCount) + "|" +
            std::to_string(info.maxPlayers);

        sendto(
            static_cast<int>(m_socket),
            reply.data(),
            static_cast<int>(reply.size()),
            0,
            reinterpret_cast<const sockaddr*>(&from),
            fromLen);
    }
#else
    (void)info;
#endif
}

LanDiscoveryScanner::~LanDiscoveryScanner() {
    Stop();
}

bool LanDiscoveryScanner::StartScan(uint16_t targetDiscoveryPort) {
#if defined(__EMSCRIPTEN__)
    (void)targetDiscoveryPort;
    return false;
#else
    EnsureSocketsInit();
    m_results.clear();

    if (m_socket == kInvalidSock) {
        const uintptr_t s = static_cast<uintptr_t>(socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP));
        if (s == kInvalidSock) return false;
        const int bcast = 1;
        setsockopt(static_cast<int>(s), SOL_SOCKET, SO_BROADCAST, reinterpret_cast<const char*>(&bcast), sizeof(bcast));
        if (!SetNonBlocking(s)) {
            uintptr_t tmp = s;
            CloseSocketHandle(tmp);
            return false;
        }
        m_socket = s;
    }

    const std::string req = "FPS4_DISCOVER_REQ|" + std::to_string(NowMillis());

    // Send query both to LAN broadcast and local loopback for zero-config single-machine testing
    const char* targets[2] = {"255.255.255.255", "127.0.0.1"};
    for (const char* ip : targets) {
        sockaddr_in dst{};
        dst.sin_family = AF_INET;
        dst.sin_port = htons(targetDiscoveryPort);
        inet_pton(AF_INET, ip, &dst.sin_addr);
        sendto(
            static_cast<int>(m_socket),
            req.data(),
            static_cast<int>(req.size()),
            0,
            reinterpret_cast<const sockaddr*>(&dst),
            sizeof(dst));
    }
    return true;
#endif
}

void LanDiscoveryScanner::Stop() {
    CloseSocketHandle(m_socket);
    m_results.clear();
}

void LanDiscoveryScanner::Poll() {
#if !defined(__EMSCRIPTEN__)
    if (m_socket == kInvalidSock) return;
    char buf[512];
    sockaddr_in from{};
    for (int i = 0; i < 16; ++i) {
#if defined(_WIN32)
        int fromLen = sizeof(from);
#else
        socklen_t fromLen = sizeof(from);
#endif
        const int n = recvfrom(
            static_cast<int>(m_socket),
            buf,
            sizeof(buf) - 1,
            0,
            reinterpret_cast<sockaddr*>(&from),
            &fromLen);
        if (n <= 0) break;
        buf[n] = '\0';
        const std::string payload(buf, static_cast<size_t>(n));
        if (payload.rfind("FPS4_DISCOVER_RSP|", 0) != 0) continue;

        std::vector<std::string> fields;
        std::stringstream ss(payload);
        std::string item;
        while (std::getline(ss, item, '|')) {
            fields.push_back(item);
        }
        if (fields.size() < 8) continue;

        char ipStr[INET_ADDRSTRLEN]{};
        inet_ntop(AF_INET, &from.sin_addr, ipStr, sizeof(ipStr));

        DiscoveredServerInfo info;
        info.host = ipStr;
        const uint64_t sentMs = std::strtoull(fields[1].c_str(), nullptr, 10);
        const uint64_t nowMs = NowMillis();
        info.pingMs = (nowMs >= sentMs) ? static_cast<uint32_t>(std::min<uint64_t>(nowMs - sentMs, 9999ull)) : 0u;
        info.gamePort = static_cast<uint16_t>(std::atoi(fields[2].c_str()));
        info.serverName = fields[3];
        info.mapName = fields[4];
        info.modeId = fields[5];
        info.playerCount = static_cast<uint32_t>(std::atoi(fields[6].c_str()));
        info.maxPlayers = static_cast<uint32_t>(std::atoi(fields[7].c_str()));

        bool updated = false;
        for (auto& existing : m_results) {
            if (existing.host == info.host && existing.gamePort == info.gamePort) {
                existing = info;
                updated = true;
                break;
            }
        }
        if (!updated) {
            m_results.push_back(std::move(info));
        }
    }
#endif
}

} // namespace engine::networking
