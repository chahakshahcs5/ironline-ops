#include "engine/assets/SkeletalAnimator.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

namespace engine::assets {

namespace {

bool ContainsIgnoreCase(const std::string& haystack, const std::string& needle) {
    if (needle.empty()) return false;
    auto it = std::search(
        haystack.begin(), haystack.end(),
        needle.begin(), needle.end(),
        [](char a, char b) {
            return std::tolower(static_cast<unsigned char>(a)) ==
                   std::tolower(static_cast<unsigned char>(b));
        });
    return it != haystack.end();
}

glm::vec3 SampleVec3(const std::vector<float>& times, const std::vector<glm::vec4>& vals, float t) {
    if (vals.empty()) return glm::vec3(0.0f);
    if (vals.size() == 1 || times.empty()) return glm::vec3(vals.front());
    if (t <= times.front()) return glm::vec3(vals.front());
    if (t >= times.back()) return glm::vec3(vals.back());

    auto it = std::upper_bound(times.begin(), times.end(), t);
    const size_t i1 = static_cast<size_t>(std::distance(times.begin(), it));
    const size_t i0 = (i1 > 0) ? (i1 - 1) : 0;
    const float dt = std::max(1e-5f, times[i1] - times[i0]);
    const float alpha = std::clamp((t - times[i0]) / dt, 0.0f, 1.0f);
    return glm::mix(glm::vec3(vals[i0]), glm::vec3(vals[i1]), alpha);
}

glm::quat SampleQuat(const std::vector<float>& times, const std::vector<glm::vec4>& vals, float t) {
    if (vals.empty()) return glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
    auto toQuat = [](const glm::vec4& v) {
        return glm::normalize(glm::quat(v.w, v.x, v.y, v.z));
    };
    if (vals.size() == 1 || times.empty()) return toQuat(vals.front());
    if (t <= times.front()) return toQuat(vals.front());
    if (t >= times.back()) return toQuat(vals.back());

    auto it = std::upper_bound(times.begin(), times.end(), t);
    const size_t i1 = static_cast<size_t>(std::distance(times.begin(), it));
    const size_t i0 = (i1 > 0) ? (i1 - 1) : 0;
    const float dt = std::max(1e-5f, times[i1] - times[i0]);
    const float alpha = std::clamp((t - times[i0]) / dt, 0.0f, 1.0f);
    return glm::normalize(glm::slerp(toQuat(vals[i0]), toQuat(vals[i1]), alpha));
}

void SampleClipIntoLocalTrs(
    const AnimationClipData& clip,
    float timeSec,
    std::vector<glm::vec3>& trans,
    std::vector<glm::quat>& rots,
    std::vector<glm::vec3>& scales,
    bool loop) {
    const float wrapped = (clip.durationSec > 1e-4f)
        ? (loop
            ? std::fmod(std::max(0.0f, timeSec), clip.durationSec)
            : std::clamp(std::max(0.0f, timeSec), 0.0f, std::max(0.0f, clip.durationSec - 1e-4f)))
        : 0.0f;
    for (const auto& ch : clip.channels) {
        if (ch.nodeIndex < 0 || static_cast<size_t>(ch.nodeIndex) >= trans.size()) {
            continue;
        }
        const size_t idx = static_cast<size_t>(ch.nodeIndex);
        if (ch.path == AnimPath::Translation) {
            trans[idx] = SampleVec3(ch.times, ch.values, wrapped);
        } else if (ch.path == AnimPath::Rotation) {
            rots[idx] = SampleQuat(ch.times, ch.values, wrapped);
        } else if (ch.path == AnimPath::Scale) {
            scales[idx] = SampleVec3(ch.times, ch.values, wrapped);
        }
    }
}

void AccumulateHierarchy(
    const ModelData& model,
    int32_t nodeIdx,
    const glm::mat4& parentWorld,
    const std::vector<glm::mat4>& localTransforms,
    std::vector<glm::mat4>& outWorld) {
    if (nodeIdx < 0 || static_cast<size_t>(nodeIdx) >= model.nodes.size()) {
        return;
    }
    const size_t u = static_cast<size_t>(nodeIdx);
    outWorld[u] = parentWorld * localTransforms[u];
    for (const int32_t child : model.nodes[u].children) {
        AccumulateHierarchy(model, child, outWorld[u], localTransforms, outWorld);
    }
}

} // namespace

int32_t SkeletalAnimator::FindClipIndex(const ModelData& model, const std::string& nameSubstr) {
    for (size_t i = 0; i < model.animations.size(); ++i) {
        if (ContainsIgnoreCase(model.animations[i].name, nameSubstr)) {
            return static_cast<int32_t>(i);
        }
    }
    return -1;
}

int32_t SkeletalAnimator::FindNodeIndex(const ModelData& model, const std::string& nameSubstr) {
    for (size_t i = 0; i < model.nodes.size(); ++i) {
        if (ContainsIgnoreCase(model.nodes[i].name, nameSubstr)) {
            return static_cast<int32_t>(i);
        }
    }
    return -1;
}

void SkeletalAnimator::EvaluatePose(
    const ModelData& model,
    int32_t clipA,
    float timeA,
    int32_t clipB,
    float timeB,
    float blendAlpha,
    EvaluatedPose& outPose,
    bool combatAimPose,
    float aimPitchDeg,
    float fireRecoilKick,
    float hitFlinch,
    bool isReloading,
    float reloadTimeSec,
    bool loopClips,
    float deathCollapseSec,
    bool isCrouching,
    bool isAirborne,
    float meleeSwingAlpha) {
    const size_t nodeCount = model.nodes.size();
    outPose.nodeWorldMatrices.assign(nodeCount, glm::mat4(1.0f));
    outPose.skinMatrices.resize(model.skins.size());
    if (nodeCount == 0) {
        return;
    }

    auto& transA = outPose.scratchTransA;
    auto& rotsA = outPose.scratchRotsA;
    auto& scaleA = outPose.scratchScaleA;
    transA.resize(nodeCount);
    rotsA.resize(nodeCount);
    scaleA.resize(nodeCount);
    for (size_t i = 0; i < nodeCount; ++i) {
        transA[i] = model.nodes[i].translation;
        rotsA[i] = model.nodes[i].rotation;
        scaleA[i] = model.nodes[i].scale;
    }

    if (clipA >= 0 && static_cast<size_t>(clipA) < model.animations.size()) {
        SampleClipIntoLocalTrs(model.animations[static_cast<size_t>(clipA)], timeA, transA, rotsA, scaleA, loopClips);
    }

    const float b = std::clamp(blendAlpha, 0.0f, 1.0f);
    if (b > 0.01f && clipB >= 0 && clipB != clipA &&
        static_cast<size_t>(clipB) < model.animations.size()) {
        auto& transB = outPose.scratchTransB;
        auto& rotsB = outPose.scratchRotsB;
        auto& scaleB = outPose.scratchScaleB;
        transB.resize(nodeCount);
        rotsB.resize(nodeCount);
        scaleB.resize(nodeCount);
        for (size_t i = 0; i < nodeCount; ++i) {
            transB[i] = model.nodes[i].translation;
            rotsB[i] = model.nodes[i].rotation;
            scaleB[i] = model.nodes[i].scale;
        }
        SampleClipIntoLocalTrs(model.animations[static_cast<size_t>(clipB)], timeB, transB, rotsB, scaleB, loopClips);
        for (size_t i = 0; i < nodeCount; ++i) {
            transA[i] = glm::mix(transA[i], transB[i], b);
            rotsA[i] = glm::normalize(glm::slerp(rotsA[i], rotsB[i], b));
            scaleA[i] = glm::mix(scaleA[i], scaleB[i], b);
        }
    }

    // Procedural skeletal ragdoll-slump for Mixamo rigs that do not ship a Death clip (e.g. Soldier.glb).
    if (!combatAimPose && deathCollapseSec >= 0.0f) {
        const float u = std::clamp(deathCollapseSec / 0.45f, 0.0f, 1.0f);
        const float t = u * u * (3.0f - 2.0f * u);
        const auto addBoneSlump = [&](const char* boneName, const glm::vec3& eulerDeg) {
            const int32_t idx = FindNodeIndex(model, boneName);
            if (idx >= 0 && static_cast<size_t>(idx) < rotsA.size()) {
                const glm::quat delta = glm::quat(glm::radians(eulerDeg * t));
                rotsA[static_cast<size_t>(idx)] = glm::normalize(rotsA[static_cast<size_t>(idx)] * delta);
            }
        };
        if (model.rigCache.isMixamo || FindNodeIndex(model, "mixamorig:RightArm") >= 0) {
            addBoneSlump("mixamorig:Spine", glm::vec3(16.0f, 0.0f, 8.0f));
            addBoneSlump("mixamorig:Spine1", glm::vec3(14.0f, 0.0f, 6.0f));
            addBoneSlump("mixamorig:Spine2", glm::vec3(12.0f, 0.0f, 5.0f));
            addBoneSlump("mixamorig:Head", glm::vec3(24.0f, 12.0f, -14.0f));
            addBoneSlump("mixamorig:RightArm", glm::vec3(-28.0f, 10.0f, -42.0f));
            addBoneSlump("mixamorig:LeftArm", glm::vec3(-24.0f, -10.0f, 44.0f));
            addBoneSlump("mixamorig:RightForeArm", glm::vec3(-25.0f, 0.0f, 0.0f));
            addBoneSlump("mixamorig:LeftForeArm", glm::vec3(-22.0f, 0.0f, 0.0f));
            addBoneSlump("mixamorig:RightUpLeg", glm::vec3(-26.0f, 0.0f, -10.0f));
            addBoneSlump("mixamorig:LeftUpLeg", glm::vec3(-18.0f, 0.0f, 12.0f));
            addBoneSlump("mixamorig:RightLeg", glm::vec3(46.0f, 0.0f, 0.0f));
            addBoneSlump("mixamorig:LeftLeg", glm::vec3(36.0f, 0.0f, 0.0f));
        }
    }

    if (combatAimPose) {
        const float clampedPitch = std::clamp(aimPitchDeg, -38.0f, 38.0f);
        const float recoilDeg = std::clamp(fireRecoilKick, 0.0f, 1.0f) * 10.0f;
        const float flinchDeg = std::clamp(hitFlinch, 0.0f, 1.0f) * 16.0f;

        RigBoneCache localCache;
        const RigBoneCache& rc = model.rigCache.populated ? model.rigCache : [&]() -> const RigBoneCache& {
            localCache.rightArm = FindNodeIndex(model, "mixamorig:RightArm");
            localCache.isMixamo = (localCache.rightArm >= 0);
            if (localCache.isMixamo) {
                localCache.spine = FindNodeIndex(model, "mixamorig:Spine");
                localCache.spine1 = FindNodeIndex(model, "mixamorig:Spine1");
                localCache.spine2 = FindNodeIndex(model, "mixamorig:Spine2");
                localCache.head = FindNodeIndex(model, "mixamorig:Head");
                localCache.rightForeArm = FindNodeIndex(model, "mixamorig:RightForeArm");
                localCache.leftArm = FindNodeIndex(model, "mixamorig:LeftArm");
                localCache.leftForeArm = FindNodeIndex(model, "mixamorig:LeftForeArm");
            } else {
                localCache.torso = FindNodeIndex(model, "Torso");
                localCache.head = FindNodeIndex(model, "Head");
            }
            return localCache;
        }();

        auto blendIdx = [&](int32_t idx, const glm::vec3& eulerDeg, float w) {
            if (idx >= 0 && static_cast<size_t>(idx) < rotsA.size()) {
                const glm::quat target = glm::quat(glm::radians(eulerDeg));
                rotsA[static_cast<size_t>(idx)] = glm::normalize(glm::slerp(
                    rotsA[static_cast<size_t>(idx)], target, w));
            }
        };

        auto addDeltaIdx = [&](int32_t idx, const glm::vec3& eulerDeg, float w) {
            if (idx >= 0 && static_cast<size_t>(idx) < rotsA.size()) {
                const glm::quat delta = glm::quat(glm::radians(eulerDeg));
                const glm::quat target = glm::normalize(rotsA[static_cast<size_t>(idx)] * delta);
                rotsA[static_cast<size_t>(idx)] = glm::normalize(glm::slerp(
                    rotsA[static_cast<size_t>(idx)], target, w));
            }
        };

        const float reloadWave = isReloading ? std::sin(reloadTimeSec * 4.5f) : 0.0f;
        const float reloadDip = isReloading ? 14.0f : 0.0f;

        if (rc.isMixamo) {
            // Geometrically verified Mixamo two-handed rifle hold: elbows outside ribs, hands forward (-Z) at chest height
            blendIdx(rc.spine,  glm::vec3(2.0f, -2.0f, 0.0f), 0.75f);
            blendIdx(rc.spine1, glm::vec3(3.0f, -6.0f, 0.0f), 0.78f);
            blendIdx(rc.spine2, glm::vec3(4.0f + clampedPitch * 0.28f - recoilDeg * 0.35f - flinchDeg + reloadDip * 0.30f, -12.0f + flinchDeg * 0.35f, isReloading ? 6.0f : 0.0f), 0.86f);
            blendIdx(rc.head,   glm::vec3(-5.0f + clampedPitch * 0.42f - flinchDeg * 0.65f, 16.0f, 0.0f), 0.84f);
            blendIdx(rc.rightArm,     glm::vec3(56.0f - clampedPitch * 0.30f - recoilDeg * 0.8f - reloadDip * 0.4f, -22.0f, 26.0f), 0.94f);
            blendIdx(rc.rightForeArm, glm::vec3(78.0f - recoilDeg * 0.4f, 0.0f, 18.0f), 0.94f);
            blendIdx(rc.leftArm,      glm::vec3(-62.0f + clampedPitch * 0.25f + reloadWave * 16.0f, 18.0f, 32.0f - reloadDip * 0.5f), 0.94f);
            blendIdx(rc.leftForeArm,  glm::vec3(-55.0f - reloadWave * 24.0f, 0.0f, 0.0f), 0.94f);
        } else {
            // Quaternius Trooper/Enforcer/Hazmat rigs already use *_Shoot clips; apply additive pitch/recoil/flinch/reload
            addDeltaIdx(rc.torso, glm::vec3(clampedPitch * 0.35f - recoilDeg * 0.4f - flinchDeg + reloadDip * 0.35f, 0.0f, 0.0f), 0.85f);
            addDeltaIdx(rc.head,  glm::vec3(clampedPitch * 0.35f - flinchDeg * 0.5f, 0.0f, 0.0f), 0.80f);
        }

        // Mixamo Soldier parity: crouch knee bend, airborne tuck, and melee slash when dedicated clips are absent
        if (rc.isMixamo) {
            if (isCrouching) {
                const int32_t hipsIdx = FindNodeIndex(model, "mixamorig:Hips");
                if (hipsIdx >= 0 && static_cast<size_t>(hipsIdx) < transA.size()) {
                    transA[static_cast<size_t>(hipsIdx)].y -= 0.34f;
                }
                addDeltaIdx(FindNodeIndex(model, "mixamorig:RightUpLeg"), glm::vec3(-48.0f, 0.0f, 0.0f), 0.85f);
                addDeltaIdx(FindNodeIndex(model, "mixamorig:RightLeg"),   glm::vec3(84.0f, 0.0f, 0.0f), 0.85f);
                addDeltaIdx(FindNodeIndex(model, "mixamorig:LeftUpLeg"),  glm::vec3(-42.0f, 0.0f, 0.0f), 0.85f);
                addDeltaIdx(FindNodeIndex(model, "mixamorig:LeftLeg"),    glm::vec3(76.0f, 0.0f, 0.0f), 0.85f);
            } else if (isAirborne) {
                addDeltaIdx(FindNodeIndex(model, "mixamorig:RightUpLeg"), glm::vec3(-36.0f, 0.0f, 0.0f), 0.80f);
                addDeltaIdx(FindNodeIndex(model, "mixamorig:RightLeg"),   glm::vec3(62.0f, 0.0f, 0.0f), 0.80f);
                addDeltaIdx(FindNodeIndex(model, "mixamorig:LeftUpLeg"),  glm::vec3(-18.0f, 0.0f, 0.0f), 0.80f);
                addDeltaIdx(FindNodeIndex(model, "mixamorig:LeftLeg"),    glm::vec3(38.0f, 0.0f, 0.0f), 0.80f);
            }
            if (meleeSwingAlpha > 0.01f) {
                const float swing = std::sin(reloadTimeSec * 14.0f) * meleeSwingAlpha;
                addDeltaIdx(rc.spine2,       glm::vec3(8.0f, 24.0f * swing, 0.0f), 0.90f);
                addDeltaIdx(rc.rightArm,     glm::vec3(-68.0f, -35.0f * swing, 42.0f), 0.92f);
                addDeltaIdx(rc.rightForeArm, glm::vec3(-45.0f, 0.0f, 0.0f), 0.90f);
            }
        }
    }

    auto& localMats = outPose.scratchLocalMats;
    localMats.resize(nodeCount);
    for (size_t i = 0; i < nodeCount; ++i) {
        if (model.nodes[i].hasMatrixOnly) {
            localMats[i] = model.nodes[i].localBindTransform;
        } else {
            glm::mat4 m = glm::translate(glm::mat4(1.0f), transA[i]);
            m *= glm::mat4_cast(rotsA[i]);
            m = glm::scale(m, scaleA[i]);
            localMats[i] = m;
        }
    }

    if (!model.rootNodes.empty()) {
        for (const int32_t rootIdx : model.rootNodes) {
            AccumulateHierarchy(model, rootIdx, glm::mat4(1.0f), localMats, outPose.nodeWorldMatrices);
        }
    } else {
        for (size_t i = 0; i < nodeCount; ++i) {
            if (model.nodes[i].parentIndex < 0) {
                AccumulateHierarchy(model, static_cast<int32_t>(i), glm::mat4(1.0f), localMats, outPose.nodeWorldMatrices);
            }
        }
    }

    for (size_t s = 0; s < model.skins.size(); ++s) {
        const auto& skin = model.skins[s];
        auto& dst = outPose.skinMatrices[s];
        dst.resize(skin.jointNodeIndices.size(), glm::mat4(1.0f));
        for (size_t j = 0; j < skin.jointNodeIndices.size(); ++j) {
            const int32_t jNode = skin.jointNodeIndices[j];
            if (jNode >= 0 && static_cast<size_t>(jNode) < nodeCount) {
                const glm::mat4 ibm = (j < skin.inverseBindMatrices.size())
                    ? skin.inverseBindMatrices[j]
                    : glm::mat4(1.0f);
                dst[j] = outPose.nodeWorldMatrices[static_cast<size_t>(jNode)] * ibm;
            }
        }
    }
}

} // namespace engine::assets
