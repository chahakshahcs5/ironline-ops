#include "engine/core/FrameTimer.hpp"

#include <SDL3/SDL_timer.h>
#include <algorithm>

namespace engine::core {

void FrameTimer::Reset() {
    m_lastTicksNs = SDL_GetTicksNS();
    m_deltaSeconds = 0.0f;
    m_elapsedSeconds = 0.0;
    m_smoothedFps = 0.0f;
    m_frameCount = 0;
}

float FrameTimer::Tick() {
    const uint64_t now = SDL_GetTicksNS();
    if (m_lastTicksNs == 0) {
        m_lastTicksNs = now;
    }
    const double rawDt = static_cast<double>(now - m_lastTicksNs) / 1'000'000'000.0;
    m_lastTicksNs = now;

    // Clamp to avoid massive jumps during breakpoints or window drag.
    m_deltaSeconds = static_cast<float>(std::clamp(rawDt, 0.0, 0.1));
    m_elapsedSeconds += static_cast<double>(m_deltaSeconds);
    ++m_frameCount;

    if (rawDt > 0.00001) {
        const float instFps = static_cast<float>(1.0 / rawDt);
        m_smoothedFps = (m_smoothedFps <= 0.0f)
            ? instFps
            : (m_smoothedFps * 0.92f + instFps * 0.08f);
    }

    return m_deltaSeconds;
}

} // namespace engine::core
