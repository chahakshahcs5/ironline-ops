#pragma once

#include "engine/networking/NetProtocol.hpp"
#include <deque>
#include <vector>

namespace engine::networking {

struct TimedActorSnapshot {
    double receiveTimeSec = 0.0;
    uint32_t serverTick = 0;
    std::vector<NetActorState> actors;
};

/// Smoothly interpolates remote entities between buffered authoritative server snapshots.
class SnapshotInterpolator {
public:
    explicit SnapshotInterpolator(double interpolationDelaySec = 0.09)
        : m_delaySec(interpolationDelaySec) {}

    void Clear() { m_frames.clear(); }
    void PushSnapshot(double receiveTimeSec, uint32_t serverTick, std::vector<NetActorState> actors);

    [[nodiscard]] std::vector<NetActorState> Sample(double currentTimeSec) const;

private:
    double m_delaySec;
    std::deque<TimedActorSnapshot> m_frames;
};

} // namespace engine::networking
