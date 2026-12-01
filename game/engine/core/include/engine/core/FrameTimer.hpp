#pragma once

#include <cstdint>

namespace engine::core {

class FrameTimer {
public:
    void Reset();
    // Advances timer and returns clamped delta time in seconds.
    float Tick();

    [[nodiscard]] float DeltaSeconds() const { return m_deltaSeconds; }
    [[nodiscard]] double ElapsedSeconds() const { return m_elapsedSeconds; }
    [[nodiscard]] float SmoothedFps() const { return m_smoothedFps; }
    [[nodiscard]] uint64_t FrameCount() const { return m_frameCount; }

private:
    uint64_t m_lastTicksNs = 0;
    float m_deltaSeconds = 0.0f;
    double m_elapsedSeconds = 0.0;
    float m_smoothedFps = 0.0f;
    uint64_t m_frameCount = 0;
};

} // namespace engine::core
