#include "engine/networking/SnapshotInterpolator.hpp"

#include <algorithm>
#include <cmath>

namespace engine::networking {

namespace {
float LerpAngleDeg(float a, float b, float t) {
    float diff = std::fmod(b - a, 360.0f);
    if (diff > 180.0f) diff -= 360.0f;
    if (diff < -180.0f) diff += 360.0f;
    return a + diff * t;
}
} // namespace

void SnapshotInterpolator::PushSnapshot(
    double receiveTimeSec,
    uint32_t serverTick,
    std::vector<NetActorState> actors) {
    if (!m_frames.empty() && serverTick <= m_frames.back().serverTick) {
        return;
    }
    m_frames.push_back(TimedActorSnapshot{receiveTimeSec, serverTick, std::move(actors)});
    while (m_frames.size() > 32) {
        m_frames.pop_front();
    }
}

std::vector<NetActorState> SnapshotInterpolator::Sample(double currentTimeSec) const {
    if (m_frames.empty()) {
        return {};
    }
    if (m_frames.size() == 1) {
        return m_frames.front().actors;
    }

    const double renderTime = currentTimeSec - m_delaySec;
    if (renderTime <= m_frames.front().receiveTimeSec) {
        return m_frames.front().actors;
    }
    if (renderTime >= m_frames.back().receiveTimeSec) {
        return m_frames.back().actors;
    }

    for (size_t i = 0; i + 1 < m_frames.size(); ++i) {
        const auto& f0 = m_frames[i];
        const auto& f1 = m_frames[i + 1];
        if (renderTime >= f0.receiveTimeSec && renderTime <= f1.receiveTimeSec) {
            const double span = std::max(1e-5, f1.receiveTimeSec - f0.receiveTimeSec);
            const float alpha = static_cast<float>((renderTime - f0.receiveTimeSec) / span);

            std::vector<NetActorState> out = f1.actors;
            for (auto& dst : out) {
                for (const auto& src : f0.actors) {
                    if (src.actorId == dst.actorId) {
                        dst.position = glm::mix(src.position, dst.position, alpha);
                        dst.velocity = glm::mix(src.velocity, dst.velocity, alpha);
                        dst.yawDeg = LerpAngleDeg(src.yawDeg, dst.yawDeg, alpha);
                        dst.pitchDeg = glm::mix(src.pitchDeg, dst.pitchDeg, alpha);
                        break;
                    }
                }
            }
            return out;
        }
    }

    return m_frames.back().actors;
}

} // namespace engine::networking
