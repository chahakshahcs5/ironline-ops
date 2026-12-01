#pragma once

#include "engine/input/InputActions.hpp"
#include <cstdint>
#include <deque>
#include <functional>
#include <glm/glm.hpp>

namespace engine::networking {

struct PredictedInputEntry {
    uint32_t sequenceId = 0;
    engine::input::PlayerInputCmd cmd{};
    glm::vec3 predictedPos{0.0f};
    glm::vec3 predictedVel{0.0f};
};

/// Client-side prediction buffer and server reconciliation helper.
class PredictionReconciler {
public:
    static constexpr size_t kMaxBufferedInputs = 128;

    void Clear();
    void RecordPrediction(
        const engine::input::PlayerInputCmd& cmd,
        const glm::vec3& predictedPos,
        const glm::vec3& predictedVel);

    /// Reconciles local state against server authority. Returns true if a correction
    /// and replay of unacknowledged inputs was performed.
    bool Reconcile(
        uint32_t lastAckedSeq,
        const glm::vec3& authoritativePos,
        const glm::vec3& authoritativeVel,
        float snapThresholdMeters,
        const std::function<void(const glm::vec3&, const glm::vec3&)>& resetStateFn,
        const std::function<void(const engine::input::PlayerInputCmd&, glm::vec3&, glm::vec3&)>& replayStepFn);

    [[nodiscard]] size_t PendingCount() const { return m_pending.size(); }

private:
    std::deque<PredictedInputEntry> m_pending;
};

} // namespace engine::networking
