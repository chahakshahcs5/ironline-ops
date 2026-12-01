#pragma once

#include "engine/assets/ModelData.hpp"

#include <cstdint>
#include <glm/glm.hpp>
#include <string>
#include <vector>

namespace engine::assets {

/// Evaluated joint hierarchy and per-skin palette for a single character instance.
struct EvaluatedPose {
    std::vector<glm::mat4> nodeWorldMatrices;
    std::vector<std::vector<glm::mat4>> skinMatrices;

    // Reusable per-frame evaluation scratch buffers (zero heap allocations during gameplay)
    std::vector<glm::vec3> scratchTransA;
    std::vector<glm::quat> scratchRotsA;
    std::vector<glm::vec3> scratchScaleA;
    std::vector<glm::vec3> scratchTransB;
    std::vector<glm::quat> scratchRotsB;
    std::vector<glm::vec3> scratchScaleB;
    std::vector<glm::mat4> scratchLocalMats;
};

/// Samples and blends glTF skeletal keyframe clips and resolves bone attachments.
class SkeletalAnimator {
public:
    /// Returns the index of the first animation clip containing `nameSubstr` (case-insensitive), or -1.
    [[nodiscard]] static int32_t FindClipIndex(const ModelData& model, const std::string& nameSubstr);

    /// Returns the node index of the first skeleton node containing `nameSubstr`, or -1.
    [[nodiscard]] static int32_t FindNodeIndex(const ModelData& model, const std::string& nameSubstr);

    /// Evaluates clipA blended toward clipB by `blendAlpha` [0,1] into `outPose`.
    /// When `combatAimPose` is true, applies upper-body weapon-ready pose + aim pitch.
    static void EvaluatePose(
        const ModelData& model,
        int32_t clipA,
        float timeA,
        int32_t clipB,
        float timeB,
        float blendAlpha,
        EvaluatedPose& outPose,
        bool combatAimPose = false,
        float aimPitchDeg = 0.0f,
        float fireRecoilKick = 0.0f,
        float hitFlinch = 0.0f,
        bool isReloading = false,
        float reloadTimeSec = 0.0f,
        bool loopClips = true,
        float deathCollapseSec = -1.0f,
        bool isCrouching = false,
        bool isAirborne = false,
        float meleeSwingAlpha = 0.0f);
};

} // namespace engine::assets
