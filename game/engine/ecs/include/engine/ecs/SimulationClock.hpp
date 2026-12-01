#pragma once

#include <algorithm>
#include <cstdint>

namespace engine::ecs {

/// Fixed-timestep simulation accumulator with interpolation alpha for rendering.
class SimulationClock {
public:
    explicit SimulationClock(float fixedStepSeconds = 1.0f / 60.0f, uint32_t maxStepsPerFrame = 4)
        : m_fixedDt(fixedStepSeconds), m_maxSteps(maxStepsPerFrame) {}

    void Reset() {
        m_accumulator = 0.0f;
        m_tickIndex = 0;
    }

    void Accumulate(float frameDt) {
        m_accumulator += std::max(0.0f, frameDt);
        const float maxAccum = m_fixedDt * static_cast<float>(m_maxSteps);
        if (m_accumulator > maxAccum) {
            m_accumulator = maxAccum;
        }
    }

    bool ConsumeStep() {
        if (m_accumulator + 1e-6f >= m_fixedDt) {
            m_accumulator = std::max(0.0f, m_accumulator - m_fixedDt);
            ++m_tickIndex;
            return true;
        }
        return false;
    }

    [[nodiscard]] float FixedDt() const { return m_fixedDt; }
    [[nodiscard]] float Alpha() const { return std::clamp(m_accumulator / m_fixedDt, 0.0f, 1.0f); }
    [[nodiscard]] uint64_t TickIndex() const { return m_tickIndex; }

private:
    float m_fixedDt;
    uint32_t m_maxSteps;
    float m_accumulator = 0.0f;
    uint64_t m_tickIndex = 0;
};

} // namespace engine::ecs
