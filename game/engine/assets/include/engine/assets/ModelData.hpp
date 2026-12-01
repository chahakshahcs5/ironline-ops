#pragma once

#include <cstdint>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <string>
#include <vector>

namespace engine::assets {

struct VertexPNUV {
    glm::vec3 position{0.0f};
    glm::vec3 normal{0.0f, 1.0f, 0.0f};
    glm::vec2 texcoord{0.0f};
};

struct VertexSkinData {
    uint16_t joints[4]{0, 0, 0, 0};
    float weights[4]{1.0f, 0.0f, 0.0f, 0.0f};
};

struct TextureImage {
    uint32_t width = 0;
    uint32_t height = 0;
    std::vector<uint8_t> rgba8;
    std::string debugName;
};

enum class AlphaMode : uint8_t {
    Opaque = 0,
    Mask = 1,
    Blend = 2
};

struct MaterialData {
    std::string name;
    glm::vec4 baseColorFactor{1.0f, 1.0f, 1.0f, 1.0f};
    glm::vec3 emissiveFactor{0.0f};
    float metallicFactor = 0.0f;
    float roughnessFactor = 0.8f;
    int32_t baseColorTextureIndex = -1;   // -1 = none
    int32_t normalTextureIndex = -1;      // -1 = none
    int32_t ormTextureIndex = -1;         // -1 = none (R=AO, G=roughness, B=metallic)
    int32_t emissiveTextureIndex = -1;    // -1 = none
    AlphaMode alphaMode = AlphaMode::Opaque;
    float alphaCutoff = 0.5f;
    bool doubleSided = false;
};

struct PrimitiveData {
    std::vector<VertexPNUV> vertices;
    std::vector<VertexSkinData> skinVertices; // empty if static/non-skinned
    std::vector<uint32_t> indices;
    int32_t materialIndex = -1;
};

struct MeshInstanceData {
    std::string name;
    glm::mat4 worldTransform{1.0f};
    int32_t nodeIndex = -1;
    int32_t skinIndex = -1;
    std::vector<PrimitiveData> primitives;
};

struct SkeletonNode {
    std::string name;
    int32_t parentIndex = -1;
    std::vector<int32_t> children;
    glm::vec3 translation{0.0f};
    glm::quat rotation{1.0f, 0.0f, 0.0f, 0.0f};
    glm::vec3 scale{1.0f};
    glm::mat4 localBindTransform{1.0f};
    bool hasMatrixOnly = false;
};

struct SkinData {
    std::string name;
    std::vector<int32_t> jointNodeIndices;
    std::vector<glm::mat4> inverseBindMatrices;
};

enum class AnimPath : uint8_t {
    Translation = 0,
    Rotation = 1,
    Scale = 2
};

struct AnimChannelData {
    int32_t nodeIndex = -1;
    AnimPath path = AnimPath::Rotation;
    std::vector<float> times;
    std::vector<glm::vec4> values;
};

struct AnimationClipData {
    std::string name;
    float durationSec = 0.0f;
    std::vector<AnimChannelData> channels;
};

struct RigBoneCache {
    bool populated = false;
    bool isMixamo = false;
    int32_t spine = -1;
    int32_t spine1 = -1;
    int32_t spine2 = -1;
    int32_t head = -1;
    int32_t torso = -1;
    int32_t rightArm = -1;
    int32_t rightForeArm = -1;
    int32_t rightHand = -1;
    int32_t leftArm = -1;
    int32_t leftForeArm = -1;
    int32_t leftHand = -1;
};

struct ModelData {
    std::string sourcePath;
    std::vector<TextureImage> textures;
    std::vector<MaterialData> materials;
    std::vector<MeshInstanceData> instances;
    std::vector<SkeletonNode> nodes;
    std::vector<int32_t> rootNodes;
    std::vector<SkinData> skins;
    std::vector<AnimationClipData> animations;
    RigBoneCache rigCache{};

    glm::vec3 aabbMin{0.0f};
    glm::vec3 aabbMax{0.0f};
    size_t totalVertices = 0;
    size_t totalIndices = 0;

    [[nodiscard]] bool HasSkins() const { return !skins.empty(); }
};

} // namespace engine::assets
