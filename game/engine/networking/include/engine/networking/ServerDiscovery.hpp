#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace engine::networking {

static constexpr uint16_t kDefaultDiscoveryPort = 7778;

struct DiscoveredServerInfo {
    std::string host;
    uint16_t gamePort = 7777;
    std::string serverName = "Tactical Dedicated Server";
    std::string mapName = "Training Compound";
    std::string modeId = "tdm";
    uint32_t playerCount = 0;
    uint32_t maxPlayers = 16;
    uint32_t pingMs = 0;
};

/// Lightweight non-blocking UDP LAN responder run by fps_dedicated_server.
class LanDiscoveryResponder {
public:
    LanDiscoveryResponder() = default;
    ~LanDiscoveryResponder();

    LanDiscoveryResponder(const LanDiscoveryResponder&) = delete;
    LanDiscoveryResponder& operator=(const LanDiscoveryResponder&) = delete;

    bool Start(uint16_t listenPort = kDefaultDiscoveryPort);
    void Stop();
    void Update(const DiscoveredServerInfo& info);
    [[nodiscard]] uint16_t BoundPort() const { return m_boundPort; }

private:
    uintptr_t m_socket = ~uintptr_t(0);
    uint16_t m_boundPort = 0;
};

/// Lightweight non-blocking UDP LAN broadcast scanner for the client Multiplayer browser.
class LanDiscoveryScanner {
public:
    LanDiscoveryScanner() = default;
    ~LanDiscoveryScanner();

    LanDiscoveryScanner(const LanDiscoveryScanner&) = delete;
    LanDiscoveryScanner& operator=(const LanDiscoveryScanner&) = delete;

    bool StartScan(uint16_t targetDiscoveryPort = kDefaultDiscoveryPort);
    void Stop();
    void Poll();
    [[nodiscard]] const std::vector<DiscoveredServerInfo>& Results() const { return m_results; }

private:
    uintptr_t m_socket = ~uintptr_t(0);
    std::vector<DiscoveredServerInfo> m_results;
};

} // namespace engine::networking
