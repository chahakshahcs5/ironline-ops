#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace engine::networking {

using PeerId = uint32_t;
static constexpr PeerId kInvalidPeerId = 0;

enum class DeliveryMode : uint8_t {
    UnreliableSequenced = 0,
    ReliableOrdered = 1
};

enum class NetEventType : uint8_t {
    Connected = 0,
    Disconnected = 1,
    PacketReceived = 2
};

struct NetEvent {
    NetEventType type = NetEventType::PacketReceived;
    PeerId peerId = kInvalidPeerId;
    uint8_t channel = 0;
    std::vector<uint8_t> payload;
};

struct PeerNetworkStats {
    uint32_t roundTripTimeMs = 0;
    float packetLossPercent = 0.0f;
};

/// Platform-neutral network transport abstraction.
/// Native platforms use ENet (UDP); WebAssembly uses WebRTC/WebTransport adapter.
class INetworkTransport {
public:
    virtual ~INetworkTransport() = default;

    virtual bool StartServer(uint16_t port, uint32_t maxClients) = 0;
    virtual bool Connect(const std::string& host, uint16_t port) = 0;
    virtual void DisconnectPeer(PeerId peerId) = 0;
    virtual void Shutdown() = 0;

    virtual void PollEvents(std::vector<NetEvent>& outEvents) = 0;
    virtual bool Send(
        PeerId peerId,
        const uint8_t* data,
        size_t size,
        DeliveryMode mode,
        uint8_t channel = 0) = 0;
    virtual void Broadcast(
        const uint8_t* data,
        size_t size,
        DeliveryMode mode,
        uint8_t channel = 0) = 0;

    [[nodiscard]] virtual bool IsActive() const = 0;
    [[nodiscard]] virtual bool IsConnectedToServer() const = 0;
    [[nodiscard]] virtual PeerNetworkStats GetPeerStats(PeerId peerId) const = 0;
};

} // namespace engine::networking
