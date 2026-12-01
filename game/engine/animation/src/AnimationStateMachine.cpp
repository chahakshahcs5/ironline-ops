#include "engine/animation/AnimationStateMachine.hpp"

#include <algorithm>
#include <cmath>
#ifdef GAME_HAS_OZZ
#include <ozz/animation/runtime/skeleton.h>
#include <ozz/animation/runtime/sampling_job.h>
#endif

namespace engine::animation {

const char* AnimationStateMachine::LocomotionName(LocomotionState state) {
    switch (state) {
    case LocomotionState::Idle:       return "Idle";
    case LocomotionState::Walk:       return "Walk";
    case LocomotionState::Run:        return "Run";
    case LocomotionState::Sprint:     return "Sprint";
    case LocomotionState::CrouchIdle: return "CrouchIdle";
    case LocomotionState::CrouchWalk: return "CrouchWalk";
    case LocomotionState::Jump:       return "Jump";
    case LocomotionState::Fall:       return "Fall";
    case LocomotionState::Slide:      return "Slide";
    default:                          return "Unknown";
    }
}

const char* AnimationStateMachine::UpperActionName(UpperBodyAction action) {
    switch (action) {
    case UpperBodyAction::None:      return "None";
    case UpperBodyAction::Aiming:    return "Aiming";
    case UpperBodyAction::Firing:    return "Firing";
    case UpperBodyAction::Reloading: return "Reloading";
    case UpperBodyAction::Equipping: return "Equipping";
    default:                         return "Unknown";
    }
}

LocomotionState AnimationStateMachine::SelectLocomotionState(const AnimationInputs& in) const {
    if (in.isSliding) {
        return LocomotionState::Slide;
    }
    if (!in.isGrounded) {
        return (in.verticalSpeed > 0.5f) ? LocomotionState::Jump : LocomotionState::Fall;
    }
    if (in.isCrouching) {
        return (in.planarSpeed > 0.35f) ? LocomotionState::CrouchWalk : LocomotionState::CrouchIdle;
    }
    if (in.isSprinting && in.planarSpeed > 5.0f) {
        return LocomotionState::Sprint;
    }
    if (in.planarSpeed > 3.2f) {
        return LocomotionState::Run;
    }
    if (in.planarSpeed > 0.25f) {
        return LocomotionState::Walk;
    }
    return LocomotionState::Idle;
}

UpperBodyAction AnimationStateMachine::SelectUpperAction(const AnimationInputs& in) const {
    if (in.isReloading) {
        return UpperBodyAction::Reloading;
    }
    if (in.isFiring) {
        return UpperBodyAction::Firing;
    }
    if (in.isAds) {
        return UpperBodyAction::Aiming;
    }
    return UpperBodyAction::None;
}

void AnimationStateMachine::Update(const AnimationInputs& inputs, float dt) {
    const float safeDt = std::max(0.0f, dt);

    const LocomotionState targetLoco = SelectLocomotionState(inputs);
    if (targetLoco != m_pose.currentLocomotion) {
        m_pose.previousLocomotion = m_pose.currentLocomotion;
        m_pose.currentLocomotion = targetLoco;
        m_pose.locomotionBlendAlpha = 0.0f;
        m_pose.locomotionTimeSec = 0.0f;
    } else {
        m_pose.locomotionTimeSec += safeDt;
    }

    if (m_transitionDuration > 1e-4f) {
        m_pose.locomotionBlendAlpha = std::min(
            1.0f,
            m_pose.locomotionBlendAlpha + safeDt / m_transitionDuration);
    } else {
        m_pose.locomotionBlendAlpha = 1.0f;
    }

    const UpperBodyAction targetUpper = SelectUpperAction(inputs);
    if (targetUpper != m_pose.upperAction) {
        m_pose.upperAction = targetUpper;
        m_pose.upperActionTimeSec = 0.0f;
    } else {
        m_pose.upperActionTimeSec += safeDt;
    }

    const float desiredUpperWeight = (targetUpper == UpperBodyAction::None) ? 0.0f : 1.0f;
    const float blendRate = safeDt * 10.0f;
    m_pose.upperLayerWeight += (desiredUpperWeight - m_pose.upperLayerWeight) * std::min(1.0f, blendRate);

    m_pose.aimPitchNorm = std::clamp(inputs.aimPitchDeg / 89.0f, -1.0f, 1.0f);

    if (inputs.isGrounded && inputs.planarSpeed > 0.25f) {
        const float cycleRate = std::max(0.8f, inputs.planarSpeed * 0.35f);
        m_pose.stridePhase = std::fmod(m_pose.stridePhase + safeDt * cycleRate, 1.0f);
    } else {
        m_pose.stridePhase = 0.0f;
    }
}

bool AnimationStateMachine::IsOzzRuntimeLinked() {
#ifdef GAME_HAS_OZZ
    ozz::animation::Skeleton emptySkeleton;
    ozz::animation::SamplingJob::Context ctx(0);
    return emptySkeleton.num_joints() == 0 && ctx.max_tracks() == 0;
#else
    return false;
#endif
}

} // namespace engine::animation
