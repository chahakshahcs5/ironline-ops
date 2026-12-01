#include "engine/networking/PredictionReconciler.hpp"

#include <glm/glm.hpp>

namespace engine::networking {

void PredictionReconciler::Clear() {
    m_pending.clear();
}

void PredictionReconciler::RecordPrediction(
    const engine::input::PlayerInputCmd& cmd,
    const glm::vec3& predictedPos,
    const glm::vec3& predictedVel) {
    m_pending.push_back(PredictedInputEntry{cmd.sequenceId, cmd, predictedPos, predictedVel});
    while (m_pending.size() > kMaxBufferedInputs) {
        m_pending.pop_front();
    }
}

bool PredictionReconciler::Reconcile(
    uint32_t lastAckedSeq,
    const glm::vec3& authoritativePos,
    const glm::vec3& authoritativeVel,
    float snapThresholdMeters,
    const std::function<void(const glm::vec3&, const glm::vec3&)>& resetStateFn,
    const std::function<void(const engine::input::PlayerInputCmd&, glm::vec3&, glm::vec3&)>& replayStepFn) {
    if (lastAckedSeq == 0) {
        return false;
    }

    // Check error at the acknowledged sequence before pruning
    bool foundAcked = false;
    float errorDist = 0.0f;
    for (const auto& entry : m_pending) {
        if (entry.sequenceId == lastAckedSeq) {
            foundAcked = true;
            errorDist = glm::length(entry.predictedPos - authoritativePos);
            break;
        }
    }

    while (!m_pending.empty() && m_pending.front().sequenceId <= lastAckedSeq) {
        m_pending.pop_front();
    }

    if (foundAcked && errorDist <= snapThresholdMeters) {
        return false;
    }
    if (!foundAcked && m_pending.empty()) {
        resetStateFn(authoritativePos, authoritativeVel);
        return true;
    }

    resetStateFn(authoritativePos, authoritativeVel);
    for (auto& entry : m_pending) {
        replayStepFn(entry.cmd, entry.predictedPos, entry.predictedVel);
    }
    return true;
}

} // namespace engine::networking
