#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace engine::networking {

enum class WsOpcode : uint8_t {
    Continuation = 0x0,
    Text = 0x1,
    Binary = 0x2,
    Close = 0x8,
    Ping = 0x9,
    Pong = 0xA
};

struct WebSocketFrame {
    bool fin = true;
    WsOpcode opcode = WsOpcode::Binary;
    bool masked = false;
    std::vector<uint8_t> payload;
};

/// RFC 6455 handshake and binary frame codec shared by WebAssembly browser relay paths.
class WebSocketRelayCodec {
public:
    static std::string ComputeAcceptKey(const std::string& clientKey);
    static bool ExtractUpgradeClientKey(const std::string& httpRequest, std::string& outClientKey);
    static std::string BuildHttpUpgradeRequest(
        const std::string& hostHeader,
        const std::string& pathWithQuery,
        const std::string& clientKey = "dGhlIHNhbXBsZSBub25jZQ==");
    static std::string BuildHttpUpgradeResponse(const std::string& clientKey);

    static std::vector<uint8_t> EncodeFrame(
        WsOpcode opcode,
        const std::vector<uint8_t>& payload,
        bool maskPayload = false,
        uint32_t maskKey = 0x5A3C961Bu);

    static bool DecodeFrame(
        const std::vector<uint8_t>& rxBytes,
        size_t& outConsumedBytes,
        WebSocketFrame& outFrame);

    /// Converts e.g. "http://127.0.0.1:3000" + ("127.0.0.1", 7777) -> "ws://127.0.0.1:3000/ws-relay?host=127.0.0.1&port=7777".
    static std::string FormatRelayUrl(
        const std::string& backendBaseUrl,
        const std::string& targetHost,
        uint16_t targetPort);
};

} // namespace engine::networking
