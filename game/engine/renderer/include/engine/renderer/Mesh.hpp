#pragma once

#include "engine/assets/ModelData.hpp"

#include <bgfx/bgfx.h>
#include <glm/glm.hpp>
#include <string>
#include <vector>

namespace engine::renderer {

struct GpuMaterial {
    glm::vec4 baseColorFactor{1.0f};
    glm::vec3 emissiveFactor{0.0f};
    float metallicFactor = 0.0f;
    float roughnessFactor = 0.8f;
    int32_t textureIndex = -1;
    int32_t normalTextureIndex = -1;
    int32_t ormTextureIndex = -1;
    int32_t emissiveTextureIndex = -1;
    engine::assets::AlphaMode alphaMode = engine::assets::AlphaMode::Opaque;
    float alphaCutoff = 0.5f;
    bool doubleSided = false;
};

struct GpuPrimitive {
    bgfx::VertexBufferHandle vbh = BGFX_INVALID_HANDLE;
    bgfx::IndexBufferHandle ibh = BGFX_INVALID_HANDLE;
    int32_t materialIndex = -1;
    uint32_t vertexCount = 0;
    uint32_t indexCount = 0;
};

struct GpuMeshInstance {
    std::string name;
    glm::mat4 worldTransform{1.0f};
    glm::vec3 aabbMin{0.0f};
    glm::vec3 aabbMax{0.0f};
    int32_t nodeIndex = -1;
    int32_t skinIndex = -1;
    std::vector<GpuPrimitive> primitives;
};

class GpuModel {
public:
    GpuModel() = default;
    ~GpuModel();

    GpuModel(const GpuModel&) = delete;
    GpuModel& operator=(const GpuModel&) = delete;
    GpuModel(GpuModel&& other) noexcept;
    GpuModel& operator=(GpuModel&& other) noexcept;

    bool Upload(const engine::assets::ModelData& cpuModel);
    void Destroy();

    [[nodiscard]] bool IsValid() const { return !m_instances.empty(); }
    [[nodiscard]] const std::vector<GpuMeshInstance>& Instances() const { return m_instances; }
    [[nodiscard]] const std::vector<GpuMaterial>& Materials() const { return m_materials; }
    [[nodiscard]] const std::vector<bgfx::TextureHandle>& Textures() const { return m_textures; }
    [[nodiscard]] const glm::vec3& AabbMin() const { return m_aabbMin; }
    [[nodiscard]] const glm::vec3& AabbMax() const { return m_aabbMax; }
    [[nodiscard]] size_t TotalVertices() const { return m_totalVertices; }
    [[nodiscard]] size_t TotalTriangles() const { return m_totalIndices / 3; }

    static const bgfx::VertexLayout& GetVertexLayout();

private:
    std::vector<bgfx::TextureHandle> m_textures;
    std::vector<GpuMaterial> m_materials;
    std::vector<GpuMeshInstance> m_instances;
    glm::vec3 m_aabbMin{0.0f};
    glm::vec3 m_aabbMax{0.0f};
    size_t m_totalVertices = 0;
    size_t m_totalIndices = 0;
};

/// Uploads an RGBA8 texture and generates a full CPU mipmap chain for bgfx.
bgfx::TextureHandle CreateMipmappedTextureRGBA8(
    uint32_t width,
    uint32_t height,
    const uint8_t* rgba8,
    uint64_t samplerFlags);

} // namespace engine::renderer
