#include "engine/networking/WebSocketRelay.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstring>

namespace engine::networking {

namespace {

uint32_t RotL(uint32_t v, uint32_t bits) {
    return (v << bits) | (v >> (32u - bits));
}

std::array<uint8_t, 20> Sha1Digest(const std::string& input) {
    uint32_t h0 = 0x67452301u;
    uint32_t h1 = 0xEFCDAB89u;
    uint32_t h2 = 0x98BADCFEu;
    uint32_t h3 = 0x10325476u;
    uint32_t h4 = 0xC3D2E1F0u;

    std::vector<uint8_t> msg(input.begin(), input.end());
    const uint64_t bitLen = static_cast<uint64_t>(msg.size()) * 8ull;
    msg.push_back(0x80u);
    while ((msg.size() % 64u) != 56u) {
        msg.push_back(0x00u);
    }
    for (int i = 7; i >= 0; --i) {
        msg.push_back(static_cast<uint8_t>((bitLen >> (i * 8)) & 0xFFu));
    }

    for (size_t chunk = 0; chunk < msg.size(); chunk += 64u) {
        std::array<uint32_t, 80> w{};
        for (size_t i = 0; i < 16u; ++i) {
            const size_t idx = chunk + i * 4u;
            w[i] = (static_cast<uint32_t>(msg[idx]) << 24) |
                   (static_cast<uint32_t>(msg[idx + 1]) << 16) |
                   (static_cast<uint32_t>(msg[idx + 2]) << 8) |
                   static_cast<uint32_t>(msg[idx + 3]);
        }
        for (size_t i = 16u; i < 80u; ++i) {
            w[i] = RotL(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1u);
        }

        uint32_t a = h0;
        uint32_t b = h1;
        uint32_t c = h2;
        uint32_t d = h3;
        uint32_t e = h4;

        for (size_t i = 0; i < 80u; ++i) {
            uint32_t f = 0;
            uint32_t k = 0;
            if (i < 20u) {
                f = (b & c) | ((~b) & d);
                k = 0x5A827999u;
            } else if (i < 40u) {
                f = b ^ c ^ d;
                k = 0x6ED9EBA1u;
            } else if (i < 60u) {
                f = (b & c) | (b & d) | (c & d);
                k = 0x8F1BBCDCu;
            } else {
                f = b ^ c ^ d;
                k = 0xCA62C1D6u;
            }
            const uint32_t temp = RotL(a, 5u) + f + e + k + w[i];
            e = d;
            d = c;
            c = RotL(b, 30u);
            b = a;
            a = temp;
        }

        h0 += a;
        h1 += b;
        h2 += c;
        h3 += d;
        h4 += e;
    }

    std::array<uint8_t, 20> digest{};
    const uint32_t hs[5] = {h0, h1, h2, h3, h4};
    for (int i = 0; i < 5; ++i) {
        digest[static_cast<size_t>(i * 4 + 0)] = static_cast<uint8_t>((hs[i] >> 24) & 0xFFu);
        digest[static_cast<size_t>(i * 4 + 1)] = static_cast<uint8_t>((hs[i] >> 16) & 0xFFu);
        digest[static_cast<size_t>(i * 4 + 2)] = static_cast<uint8_t>((hs[i] >> 8) & 0xFFu);
        digest[static_cast<size_t>(i * 4 + 3)] = static_cast<uint8_t>(hs[i] & 0xFFu);
    }
    return digest;
}

std::string Base64Encode(const uint8_t* data, size_t len) {
    static constexpr char kAlphabet[] =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    out.reserve(((len + 2u) / 3u) * 4u);
    for (size_t i = 0; i < len; i += 3u) {
        const uint32_t b0 = data[i];
        const uint32_t b1 = (i + 1u < len) ? data[i + 1u] : 0u;
        const uint32_t b2 = (i + 2u < len) ? data[i + 2u] : 0u;
        const uint32_t triple = (b0 << 16) | (b1 << 8) | b2;
        out.push_back(kAlphabet[(triple >> 18) & 0x3Fu]);
        out.push_back(kAlphabet[(triple >> 12) & 0x3Fu]);
        out.push_back((i + 1u < len) ? kAlphabet[(triple >> 6) & 0x3Fu] : '=');
        out.push_back((i + 2u < len) ? kAlphabet[triple & 0x3Fu] : '=');
    }
    return out;
}

std::string TrimAscii(std::string s) {
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.front()))) s.erase(s.begin());
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) s.pop_back();
    return s;
}

std::string ToLowerAscii(std::string s) {
    for (char& ch : s) {
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    }
    return s;
}

} // namespace

std::string WebSocketRelayCodec::ComputeAcceptKey(const std::string& clientKey) {
    static constexpr const char* kRfc6455Guid = "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";
    const auto sha = Sha1Digest(TrimAscii(clientKey) + kRfc6455Guid);
    return Base64Encode(sha.data(), sha.size());
}

bool WebSocketRelayCodec::ExtractUpgradeClientKey(const std::string& httpRequest, std::string& outClientKey) {
    outClientKey.clear();
    size_t pos = 0;
    while (pos < httpRequest.size()) {
        size_t eol = httpRequest.find("\r\n", pos);
        const bool hasCrlf = (eol != std::string::npos);
        if (!hasCrlf) {
            eol = httpRequest.find('\n', pos);
        }
        const size_t next = (eol == std::string::npos) ? httpRequest.size() : eol;
        const std::string line = httpRequest.substr(pos, next - pos);
        pos = (eol == std::string::npos) ? httpRequest.size() : (eol + (hasCrlf ? 2u : 1u));
        if (line.empty()) continue;
        const size_t colon = line.find(':');
        if (colon == std::string::npos) continue;
        if (ToLowerAscii(TrimAscii(line.substr(0, colon))) == "sec-websocket-key") {
            outClientKey = TrimAscii(line.substr(colon + 1));
            return !outClientKey.empty();
        }
    }
    return false;
}

std::string WebSocketRelayCodec::BuildHttpUpgradeRequest(
    const std::string& hostHeader,
    const std::string& pathWithQuery,
    const std::string& clientKey) {
    const std::string path = pathWithQuery.empty() ? std::string("/ws-relay") : pathWithQuery;
    return "GET " + path + " HTTP/1.1\r\n"
           "Host: " + hostHeader + "\r\n"
           "Upgrade: websocket\r\n"
           "Connection: Upgrade\r\n"
           "Sec-WebSocket-Key: " + clientKey + "\r\n"
           "Sec-WebSocket-Version: 13\r\n\r\n";
}

std::string WebSocketRelayCodec::BuildHttpUpgradeResponse(const std::string& clientKey) {
    return "HTTP/1.1 101 Switching Protocols\r\n"
           "Upgrade: websocket\r\n"
           "Connection: Upgrade\r\n"
           "Sec-WebSocket-Accept: " + ComputeAcceptKey(clientKey) + "\r\n\r\n";
}

std::vector<uint8_t> WebSocketRelayCodec::EncodeFrame(
    WsOpcode opcode,
    const std::vector<uint8_t>& payload,
    bool maskPayload,
    uint32_t maskKey) {
    std::vector<uint8_t> out;
    const size_t len = payload.size();
    out.reserve(len + 16u);
    out.push_back(static_cast<uint8_t>(0x80u | (static_cast<uint8_t>(opcode) & 0x0Fu)));

    const uint8_t maskBit = maskPayload ? 0x80u : 0x00u;
    if (len < 126u) {
        out.push_back(static_cast<uint8_t>(maskBit | len));
    } else if (len <= 0xFFFFu) {
        out.push_back(static_cast<uint8_t>(maskBit | 126u));
        out.push_back(static_cast<uint8_t>((len >> 8) & 0xFFu));
        out.push_back(static_cast<uint8_t>(len & 0xFFu));
    } else {
        out.push_back(static_cast<uint8_t>(maskBit | 127u));
        const uint64_t ulen = static_cast<uint64_t>(len);
        for (int shift = 56; shift >= 0; shift -= 8) {
            out.push_back(static_cast<uint8_t>((ulen >> shift) & 0xFFu));
        }
    }

    if (maskPayload) {
        const uint8_t keyBytes[4] = {
            static_cast<uint8_t>((maskKey >> 24) & 0xFFu),
            static_cast<uint8_t>((maskKey >> 16) & 0xFFu),
            static_cast<uint8_t>((maskKey >> 8) & 0xFFu),
            static_cast<uint8_t>(maskKey & 0xFFu)
        };
        out.insert(out.end(), keyBytes, keyBytes + 4);
        for (size_t i = 0; i < len; ++i) {
            out.push_back(payload[i] ^ keyBytes[i % 4u]);
        }
    } else {
        out.insert(out.end(), payload.begin(), payload.end());
    }
    return out;
}

bool WebSocketRelayCodec::DecodeFrame(
    const std::vector<uint8_t>& rxBytes,
    size_t& outConsumedBytes,
    WebSocketFrame& outFrame) {
    outConsumedBytes = 0;
    if (rxBytes.size() < 2u) {
        return false;
    }

    const uint8_t b0 = rxBytes[0];
    const uint8_t b1 = rxBytes[1];
    const bool fin = (b0 & 0x80u) != 0;
    const auto opcode = static_cast<WsOpcode>(b0 & 0x0Fu);
    const bool masked = (b1 & 0x80u) != 0;
    uint64_t payloadLen = static_cast<uint64_t>(b1 & 0x7Fu);
    size_t offset = 2u;

    if (payloadLen == 126u) {
        if (rxBytes.size() < offset + 2u) return false;
        payloadLen = (static_cast<uint64_t>(rxBytes[offset]) << 8) |
                     static_cast<uint64_t>(rxBytes[offset + 1u]);
        offset += 2u;
    } else if (payloadLen == 127u) {
        if (rxBytes.size() < offset + 8u) return false;
        payloadLen = 0;
        for (size_t i = 0; i < 8u; ++i) {
            payloadLen = (payloadLen << 8) | static_cast<uint64_t>(rxBytes[offset + i]);
        }
        offset += 8u;
    }

    if (payloadLen > (16ull * 1024ull * 1024ull)) {
        return false;
    }

    uint8_t maskKey[4] = {0, 0, 0, 0};
    if (masked) {
        if (rxBytes.size() < offset + 4u) return false;
        std::memcpy(maskKey, rxBytes.data() + offset, 4u);
        offset += 4u;
    }

    if (rxBytes.size() < offset + static_cast<size_t>(payloadLen)) {
        return false;
    }

    outFrame.fin = fin;
    outFrame.opcode = opcode;
    outFrame.masked = masked;
    outFrame.payload.resize(static_cast<size_t>(payloadLen));
    for (size_t i = 0; i < static_cast<size_t>(payloadLen); ++i) {
        outFrame.payload[i] = masked
            ? static_cast<uint8_t>(rxBytes[offset + i] ^ maskKey[i % 4u])
            : rxBytes[offset + i];
    }
    outConsumedBytes = offset + static_cast<size_t>(payloadLen);
    return true;
}

std::string WebSocketRelayCodec::FormatRelayUrl(
    const std::string& backendBaseUrl,
    const std::string& targetHost,
    uint16_t targetPort) {
    std::string base = TrimAscii(backendBaseUrl);
    while (!base.empty() && base.back() == '/') {
        base.pop_back();
    }
    std::string wsBase = base;
    if (base.rfind("https://", 0) == 0) {
        wsBase = "wss://" + base.substr(8);
    } else if (base.rfind("http://", 0) == 0) {
        wsBase = "ws://" + base.substr(7);
    } else if (base.rfind("ws://", 0) != 0 && base.rfind("wss://", 0) != 0) {
        wsBase = "ws://" + (base.empty() ? std::string("127.0.0.1:3000") : base);
    }
    const std::string host = targetHost.empty() ? std::string("127.0.0.1") : targetHost;
    return wsBase + "/ws-relay?host=" + host + "&port=" + std::to_string(targetPort);
}

} // namespace engine::networking
