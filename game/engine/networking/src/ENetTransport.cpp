#include "engine/networking/ENetTransport.hpp"
#include "engine/core/Log.hpp"

#ifndef __EMSCRIPTEN__
#include <enet/enet.h>
#include <atomic>
#include <cstring>

namespace engine::networking {

namespace {
std::atomic<bool> s_enetInitialized{false};
}

bool ENetTransport::EnsureEnetGlobalInit() {
    bool expected = false;
    if (s_enetInitialized.compare_exchange_strong(expected, true)) {
        if (enet_initialize() != 0) {
            s_enetInitialized.store(false);
            ENGINE_ERROR("ENetTransport: enet_initialize failed");
            return false;
        }
    }
    return true;
}

ENetTransport::~ENetTransport() {
    Shutdown();
}

bool ENetTransport::StartServer(uint16_t port, uint32_t maxClients) {
    Shutdown();
    if (!EnsureEnetGlobalInit()) {
        return false;
    }

    ENetAddress addr{};
    addr.host = ENET_HOST_ANY;
    addr.port = port;

    m_host = enet_host_create(&addr, maxClients, 4, 0, 0);
    if (!m_host) {
        ENGINE_ERROR("ENetTransport: failed to bind server on port {}", port);
        return false;
    }
    m_isServer = true;
    m_nextPeerId = 1;
    ENGINE_INFO("ENet server listening on UDP port {}", m_host->address.port);
    return true;
}

bool ENetTransport::Connect(const std::string& host, uint16_t port) {
    Shutdown();
    if (!EnsureEnetGlobalInit()) {
        return false;
    }

    m_host = enet_host_create(nullptr, 1, 4, 0, 0);
    if (!m_host) {
        ENGINE_ERROR("ENetTransport: failed to create client host");
        return false;
    }

    ENetAddress addr{};
    if (enet_address_set_host(&addr, host.c_str()) != 0) {
        ENGINE_ERROR("ENetTransport: invalid host '{}'", host);
        Shutdown();
        return false;
    }
    addr.port = port;

    ENetPeer* peer = enet_host_connect(m_host, &addr, 4, 0);
    if (!peer) {
        ENGINE_ERROR("ENetTransport: enet_host_connect failed for {}:{}", host, port);
        Shutdown();
        return false;
    }

    m_isServer = false;
    m_serverPeer = nullptr;
    m_nextPeerId = 1;
    return true;
}

void ENetTransport::DisconnectPeer(PeerId peerId) {
    auto it = m_peers.find(peerId);
    if (it != m_peers.end() && it->second) {
        enet_peer_disconnect(it->second, 0);
    }
}

void ENetTransport::Shutdown() {
    if (m_host) {
        for (auto& [id, peer] : m_peers) {
            if (peer) {
                enet_peer_disconnect_now(peer, 0);
            }
        }
        enet_host_flush(m_host);
        enet_host_destroy(m_host);
        m_host = nullptr;
    }
    m_serverPeer = nullptr;
    m_peers.clear();
    m_peerLookup.clear();
    m_isServer = false;
}

void ENetTransport::PollEvents(std::vector<NetEvent>& outEvents) {
    outEvents.clear();
    if (!m_host) {
        return;
    }

    ENetEvent ev{};
    while (enet_host_service(m_host, &ev, 0) > 0) {
        switch (ev.type) {
        case ENET_EVENT_TYPE_CONNECT: {
            const PeerId id = m_nextPeerId++;
            m_peers[id] = ev.peer;
            m_peerLookup[ev.peer] = id;
            if (!m_isServer) {
                m_serverPeer = ev.peer;
            }
            outEvents.push_back(NetEvent{NetEventType::Connected, id, 0, {}});
            break;
        }
        case ENET_EVENT_TYPE_DISCONNECT: {
            auto it = m_peerLookup.find(ev.peer);
            PeerId id = kInvalidPeerId;
            if (it != m_peerLookup.end()) {
                id = it->second;
                m_peers.erase(id);
                m_peerLookup.erase(it);
            }
            if (ev.peer == m_serverPeer) {
                m_serverPeer = nullptr;
            }
            ev.peer->data = nullptr;
            outEvents.push_back(NetEvent{NetEventType::Disconnected, id, 0, {}});
            break;
        }
        case ENET_EVENT_TYPE_RECEIVE: {
            auto it = m_peerLookup.find(ev.peer);
            const PeerId id = (it != m_peerLookup.end()) ? it->second : kInvalidPeerId;
            NetEvent netEv;
            netEv.type = NetEventType::PacketReceived;
            netEv.peerId = id;
            netEv.channel = ev.channelID;
            netEv.payload.assign(ev.packet->data, ev.packet->data + ev.packet->dataLength);
            enet_packet_destroy(ev.packet);
            outEvents.push_back(std::move(netEv));
            break;
        }
        default:
            break;
        }
    }
}

bool ENetTransport::Send(
    PeerId peerId,
    const uint8_t* data,
    size_t size,
    DeliveryMode mode,
    uint8_t channel) {
    if (!m_host || !data || size == 0) {
        return false;
    }

    ENetPeer* target = nullptr;
    if (peerId == kInvalidPeerId && !m_isServer) {
        target = m_serverPeer;
    } else {
        auto it = m_peers.find(peerId);
        if (it != m_peers.end()) {
            target = it->second;
        }
    }
    if (!target) {
        return false;
    }

    const enet_uint32 flags = (mode == DeliveryMode::ReliableOrdered)
        ? ENET_PACKET_FLAG_RELIABLE
        : 0u;
    ENetPacket* packet = enet_packet_create(data, size, flags);
    if (!packet) {
        return false;
    }
    if (enet_peer_send(target, channel, packet) < 0) {
        enet_packet_destroy(packet);
        return false;
    }
    enet_host_flush(m_host);
    return true;
}

void ENetTransport::Broadcast(
    const uint8_t* data,
    size_t size,
    DeliveryMode mode,
    uint8_t channel) {
    if (!m_host || !data || size == 0) {
        return;
    }
    const enet_uint32 flags = (mode == DeliveryMode::ReliableOrdered)
        ? ENET_PACKET_FLAG_RELIABLE
        : 0u;
    ENetPacket* packet = enet_packet_create(data, size, flags);
    if (packet) {
        enet_host_broadcast(m_host, channel, packet);
        enet_host_flush(m_host);
    }
}

PeerNetworkStats ENetTransport::GetPeerStats(PeerId peerId) const {
    PeerNetworkStats stats{};
    ENetPeer* target = nullptr;
    if (peerId == kInvalidPeerId && !m_isServer) {
        target = m_serverPeer;
    } else {
        auto it = m_peers.find(peerId);
        if (it != m_peers.end()) {
            target = it->second;
        }
    }
    if (target) {
        stats.roundTripTimeMs = target->roundTripTime;
        stats.packetLossPercent = static_cast<float>(target->packetLoss) / static_cast<float>(ENET_PEER_PACKET_LOSS_SCALE) * 100.0f;
    }
    return stats;
}

uint16_t ENetTransport::BoundPort() const {
    if (!m_host) return 0;
    ENetAddress bound{};
    if (enet_socket_get_address(m_host->socket, &bound) == 0 && bound.port != 0) {
        return bound.port;
    }
    return m_host->address.port;
}

} // namespace engine::networking

#else
// Browser WebAssembly adapter: bridges INetworkTransport to browser WebSocket / WebRTC / WebTransport via EM_JS.
#include <emscripten/emscripten.h>
#include <cstring>

namespace engine::networking {

namespace {
EM_JS(int, js_fps_net_connect, (const char* urlPtr), {
    const url = UTF8ToString(urlPtr);
    if (!Module.__fpsNet) {
        Module.__fpsNet = { nextId: 1, sockets: {} };
    }
    const id = Module.__fpsNet.nextId++;
    const state = { id, status: 0, queue: [], rttMs: 0, ws: null, adapter: null };
    try {
        if (typeof window !== 'undefined' && typeof window.fpsCreateNetAdapter === 'function') {
            state.adapter = window.fpsCreateNetAdapter(
                url,
                () => { state.status = 1; state.queue.push({ type: 0, data: null }); },
                (buf) => { state.queue.push({ type: 2, data: new Uint8Array(buf) }); },
                () => { state.status = 2; state.queue.push({ type: 1, data: null }); }
            );
        } else {
            const ws = new WebSocket(url);
            ws.binaryType = 'arraybuffer';
            ws.onopen = () => {
                state.status = 1;
                state.queue.push({ type: 0, data: null });
            };
            ws.onmessage = (ev) => {
                if (ev.data instanceof ArrayBuffer) {
                    state.queue.push({ type: 2, data: new Uint8Array(ev.data) });
                }
            };
            ws.onclose = () => {
                state.status = 2;
                state.queue.push({ type: 1, data: null });
            };
            ws.onerror = () => {
                state.status = 2;
            };
            state.ws = ws;
        }
    } catch (e) {
        state.status = 2;
        return 0;
    }
    Module.__fpsNet.sockets[id] = state;
    return id;
});

EM_JS(int, js_fps_net_poll_event, (int handle, int* outType, uint8_t* dstBuf, int maxLen), {
    if (!Module.__fpsNet) return -1;
    const st = Module.__fpsNet.sockets[handle];
    if (!st || st.queue.length === 0) return -1;
    const ev = st.queue.shift();
    HEAP32[outType >> 2] = ev.type;
    if (ev.data && ev.data.byteLength > 0) {
        const copyLen = Math.min(ev.data.byteLength, maxLen);
        HEAPU8.set(ev.data.subarray(0, copyLen), dstBuf);
        return copyLen;
    }
    return 0;
});

EM_JS(int, js_fps_net_send, (int handle, const uint8_t* ptr, int size), {
    if (!Module.__fpsNet) return 0;
    const st = Module.__fpsNet.sockets[handle];
    if (!st || st.status !== 1) return 0;
    const bytes = HEAPU8.slice(ptr, ptr + size);
    if (st.adapter && typeof st.adapter.send === 'function') {
        st.adapter.send(bytes);
        return 1;
    }
    if (st.ws && st.ws.readyState === WebSocket.OPEN) {
        st.ws.send(bytes);
        return 1;
    }
    return 0;
});

EM_JS(void, js_fps_net_close, (int handle), {
    if (!Module.__fpsNet) return;
    const st = Module.__fpsNet.sockets[handle];
    if (!st) return;
    if (st.adapter && typeof st.adapter.close === 'function') st.adapter.close();
    if (st.ws) st.ws.close();
    delete Module.__fpsNet.sockets[handle];
});
} // namespace

ENetTransport::~ENetTransport() {
    Shutdown();
}

bool ENetTransport::EnsureEnetGlobalInit() {
    return true;
}

bool ENetTransport::StartServer(uint16_t, uint32_t) {
    ENGINE_WARN("ENetTransport(WASM): browsers cannot host raw UDP servers; connect to dedicated server relay.");
    return false;
}

bool ENetTransport::Connect(const std::string& host, uint16_t port) {
    Shutdown();
    std::string url;
    if (host.rfind("ws://", 0) == 0 || host.rfind("wss://", 0) == 0) {
        url = host;
    } else {
        url = "wss://" + host + ":" + std::to_string(port);
    }
    const int handle = js_fps_net_connect(url.c_str());
    if (handle <= 0) {
        ENGINE_ERROR("ENetTransport(WASM): failed opening transport to '{}'", url);
        return false;
    }
    m_host = reinterpret_cast<ENetHost*>(static_cast<uintptr_t>(handle));
    m_serverPeer = nullptr;
    m_isServer = false;
    m_nextPeerId = 1;
    return true;
}

void ENetTransport::DisconnectPeer(PeerId) {
    Shutdown();
}

void ENetTransport::Shutdown() {
    if (m_host) {
        const int handle = static_cast<int>(reinterpret_cast<uintptr_t>(m_host));
        js_fps_net_close(handle);
        m_host = nullptr;
    }
    m_serverPeer = nullptr;
    m_peers.clear();
    m_peerLookup.clear();
    m_isServer = false;
}

void ENetTransport::PollEvents(std::vector<NetEvent>& outEvents) {
    outEvents.clear();
    if (!m_host) return;
    const int handle = static_cast<int>(reinterpret_cast<uintptr_t>(m_host));
    std::vector<uint8_t> scratch(65536);
    int evType = -1;
    int len = 0;
    while ((len = js_fps_net_poll_event(handle, &evType, scratch.data(), static_cast<int>(scratch.size()))) >= 0) {
        NetEvent ev;
        ev.peerId = 1;
        if (evType == 0) {
            ev.type = NetEventType::Connected;
            m_serverPeer = reinterpret_cast<ENetPeer*>(static_cast<uintptr_t>(1));
        } else if (evType == 1) {
            ev.type = NetEventType::Disconnected;
            m_serverPeer = nullptr;
        } else {
            ev.type = NetEventType::PacketReceived;
            ev.payload.assign(scratch.begin(), scratch.begin() + len);
        }
        outEvents.push_back(std::move(ev));
    }
}

bool ENetTransport::Send(PeerId, const uint8_t* data, size_t size, DeliveryMode, uint8_t) {
    if (!m_host || !data || size == 0) return false;
    const int handle = static_cast<int>(reinterpret_cast<uintptr_t>(m_host));
    return js_fps_net_send(handle, data, static_cast<int>(size)) != 0;
}

void ENetTransport::Broadcast(const uint8_t* data, size_t size, DeliveryMode mode, uint8_t channel) {
    Send(kInvalidPeerId, data, size, mode, channel);
}

PeerNetworkStats ENetTransport::GetPeerStats(PeerId) const {
    return PeerNetworkStats{m_serverPeer ? 25u : 0u, 0.0f};
}

uint16_t ENetTransport::BoundPort() const {
    return 0;
}

} // namespace engine::networking
#endif
