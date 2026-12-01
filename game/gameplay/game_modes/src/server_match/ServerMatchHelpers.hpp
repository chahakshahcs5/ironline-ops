#pragma once

#include "gameplay/game_modes/ServerMatchSession.hpp"

#include <chrono>
#include <cstdio>
#include <random>
#include <string>
#include <glm/glm.hpp>

namespace gameplay::game_modes::detail {

inline std::string GenerateMatchUuid() {
    std::random_device rd;
    std::mt19937_64 rng((static_cast<uint64_t>(rd()) << 32u) ^
        static_cast<uint64_t>(std::chrono::steady_clock::now().time_since_epoch().count()));
    uint8_t b[16]{};
    for (int i = 0; i < 16; i += 8) {
        const uint64_t v = rng();
        for (int j = 0; j < 8; ++j) {
            b[i + j] = static_cast<uint8_t>((v >> (j * 8)) & 0xFFu);
        }
    }
    b[6] = static_cast<uint8_t>((b[6] & 0x0Fu) | 0x40u);
    b[8] = static_cast<uint8_t>((b[8] & 0x3Fu) | 0x80u);
    char buf[40]{};
    std::snprintf(buf, sizeof(buf),
        "%02x%02x%02x%02x-%02x%02x-%02x%02x-%02x%02x-%02x%02x%02x%02x%02x%02x",
        b[0], b[1], b[2], b[3], b[4], b[5], b[6], b[7],
        b[8], b[9], b[10], b[11], b[12], b[13], b[14], b[15]);
    return std::string(buf);
}


inline constexpr uint64_t MakeServerHitboxKey(uint32_t actorId, gameplay::combat::HitZone zone) {
    return (static_cast<uint64_t>(actorId) << 8u) | static_cast<uint64_t>(zone);
}


inline glm::vec3 TorsoPosFor(const SimActor& a) {
    const glm::vec3 p = a.controller.Position();
    return glm::vec3(p.x, p.y + (a.controller.IsCrouching() ? 0.52f : 0.78f), p.z);
}


inline glm::vec3 HeadPosFor(const SimActor& a) {
    const glm::vec3 p = a.controller.Position();
    return glm::vec3(p.x, p.y + (a.controller.IsCrouching() ? 1.02f : 1.58f), p.z);
}

} // namespace gameplay::game_modes::detail
