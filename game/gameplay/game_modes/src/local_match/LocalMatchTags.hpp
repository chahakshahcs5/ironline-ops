#pragma once

#include "gameplay/combat/CombatSystem.hpp"

#include <cstdint>

namespace gameplay::game_modes::detail {

inline constexpr uint64_t kDestructibleTag = 0xD000000000000000ull;
inline constexpr uint64_t kGadgetTag = 0xB000000000000000ull;
inline constexpr uint64_t kRangeTargetTag = 0xA000000000000000ull;
inline constexpr uint64_t kRangeTargetHeadFlag = 0x0001000000000000ull;
inline constexpr uint64_t kStaticSurfaceTag = 0x5000000000000000ull;

inline constexpr uint64_t MakeHitboxKey(uint32_t actorId, gameplay::combat::HitZone zone) {
    return (static_cast<uint64_t>(actorId) << 8u) | static_cast<uint64_t>(zone);
}

inline uint64_t MakePropKey(uint32_t propId) {
    return kDestructibleTag | static_cast<uint64_t>(propId);
}

inline bool TryExtractPropId(uint64_t userData, uint32_t& outPropId) {
    if ((userData & 0xF000000000000000ull) == kDestructibleTag) {
        outPropId = static_cast<uint32_t>(userData & 0xFFFFFFFFull);
        return true;
    }
    return false;
}

inline uint64_t MakeGadgetKey(uint32_t gadgetId) {
    return kGadgetTag | static_cast<uint64_t>(gadgetId);
}

inline bool TryExtractGadgetId(uint64_t userData, uint32_t& outGadgetId) {
    if ((userData & 0xF000000000000000ull) == kGadgetTag) {
        outGadgetId = static_cast<uint32_t>(userData & 0xFFFFFFFFull);
        return true;
    }
    return false;
}

inline uint64_t MakeRangeTargetKey(uint32_t targetId, bool isHead) {
    return kRangeTargetTag | (isHead ? kRangeTargetHeadFlag : 0ull) | static_cast<uint64_t>(targetId);
}

inline bool TryExtractRangeTarget(uint64_t userData, uint32_t& outTargetId, bool& outIsHead) {
    if ((userData & 0xF000000000000000ull) == kRangeTargetTag) {
        outTargetId = static_cast<uint32_t>(userData & 0xFFFFFFFFull);
        outIsHead = (userData & kRangeTargetHeadFlag) != 0;
        return true;
    }
    return false;
}

inline uint8_t ExtractStaticSurfaceType(uint64_t userData) {
    if ((userData & 0xF000000000000000ull) == kStaticSurfaceTag) {
        return static_cast<uint8_t>(userData & 0xFFull);
    }
    return 0; // Concrete default
}

} // namespace gameplay::game_modes::detail
