#pragma once

#include "engine/networking/INetworkTransport.hpp"
#include <memory>
#include <unordered_map>

typedef struct _ENetHost ENetHost;
typedef struct _ENetPeer ENetPeer;

namespace engine::networking {

/// Native UDP transport powered by ENet (Windows, Linux Dedicated Server, Android).
class ENetTransport final : public INetworkTransport {
public:
    ENetTransport() = default;
    ~ENetTransport() override;

    ENetTransport(const ENetTransport&) = delete;
    ENetTransport& operator=(const ENetTransport&) = delete;

    bool StartServer(uint16_t port, uint32_t maxClients) override;
    bool Connect(const std::string& host, uint16_t port) override;
    void DisconnectPeer(PeerId peerId) override;
    void Shutdown() override;

    void PollEvents(std::vector<NetEvent>& outEvents) override;
    bool Send(
        PeerId peerId,
        const uint8_t* data,
        size_t size,
        DeliveryMode mode,
        uint8_t channel = 0) override;
    void Broadcast(
        const uint8_t* data,
        size_t size,
        DeliveryMode mode,
        uint8_t channel = 0) override;

    [[nodiscard]] bool IsActive() const override { return m_host != nullptr; }
    [[nodiscard]] bool IsConnectedToServer() const override { return m_serverPeer != nullptr; }
    [[nodiscard]] PeerNetworkStats GetPeerStats(PeerId peerId) const override;

    [[nodiscard]] uint16_t BoundPort() const;

private:
    static bool EnsureEnetGlobalInit();

    ENetHost* m_host = nullptr;
    ENetPeer* m_serverPeer = nullptr;
    PeerId m_nextPeerId = 1;
    std::unordered_map<PeerId, ENetPeer*> m_peers;
    std::unordered_map<ENetPeer*, PeerId> m_peerLookup;
    bool m_isServer = false;
};

} // namespace engine::networking
