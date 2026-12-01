#include "engine/renderer/Mesh.hpp"
#include "engine/core/Log.hpp"

#include <algorithm>
#include <cstring>
#include <utility>

namespace engine::renderer {

const bgfx::VertexLayout& GpuModel::GetVertexLayout() {
    static bgfx::VertexLayout layout;
    static bool initialized = false;
    if (!initialized) {
        layout.begin()
            .add(bgfx::Attrib::Position, 3, bgfx::AttribType::Float)
            .add(bgfx::Attrib::Normal, 3, bgfx::AttribType::Float)
            .add(bgfx::Attrib::TexCoord0, 2, bgfx::AttribType::Float)
            .end();
        initialized = true;
    }
    return layout;
}

GpuModel::~GpuModel() {
    Destroy();
}

GpuModel::GpuModel(GpuModel&& other) noexcept {
    *this = std::move(other);
}

GpuModel& GpuModel::operator=(GpuModel&& other) noexcept {
    if (this != &other) {
        Destroy();
        m_textures = std::move(other.m_textures);
        m_materials = std::move(other.m_materials);
        m_instances = std::move(other.m_instances);
        m_aabbMin = other.m_aabbMin;
        m_aabbMax = other.m_aabbMax;
        m_totalVertices = other.m_totalVertices;
        m_totalIndices = other.m_totalIndices;
        other.m_totalVertices = 0;
        other.m_totalIndices = 0;
    }
    return *this;
}

bgfx::TextureHandle CreateMipmappedTextureRGBA8(
    uint32_t width,
    uint32_t height,
    const uint8_t* rgba8,
    uint64_t samplerFlags) {
    if (width == 0 || height == 0 || !rgba8) {
        return BGFX_INVALID_HANDLE;
    }

    uint32_t totalBytes = 0;
    {
        uint32_t mw = width;
        uint32_t mh = height;
        while (true) {
            totalBytes += mw * mh * 4u;
            if (mw == 1u && mh == 1u) break;
            mw = std::max(1u, mw >> 1u);
            mh = std::max(1u, mh >> 1u);
        }
    }
    const bgfx::Memory* mem = bgfx::alloc(totalBytes);
    std::memcpy(mem->data, rgba8, static_cast<size_t>(width) * height * 4u);

    uint32_t prevW = width;
    uint32_t prevH = height;
    const uint8_t* prevPtr = mem->data;
    uint8_t* dstPtr = mem->data + static_cast<size_t>(prevW) * prevH * 4u;
    while (prevW > 1u || prevH > 1u) {
        const uint32_t nextW = std::max(1u, prevW >> 1u);
        const uint32_t nextH = std::max(1u, prevH >> 1u);
        const size_t rowStride = static_cast<size_t>(prevW) * 4u;
        const bool evenW = (prevW >= nextW * 2u);
        for (uint32_t y = 0; y < nextH; ++y) {
            const uint32_t sy0 = y * 2u;
            const uint32_t sy1 = (sy0 + 1u < prevH) ? (sy0 + 1u) : (prevH - 1u);
            const uint8_t* row0 = prevPtr + static_cast<size_t>(sy0) * rowStride;
            const uint8_t* row1 = prevPtr + static_cast<size_t>(sy1) * rowStride;
            uint8_t* out = dstPtr + static_cast<size_t>(y) * nextW * 4u;
            const uint32_t fastXEnd = evenW ? nextW : (nextW - 1u);
            for (uint32_t x = 0; x < fastXEnd; ++x) {
                const uint8_t* p00 = row0;
                const uint8_t* p10 = row0 + 4;
                const uint8_t* p01 = row1;
                const uint8_t* p11 = row1 + 4;
                out[0] = static_cast<uint8_t>((uint32_t(p00[0]) + p10[0] + p01[0] + p11[0] + 2u) >> 2u);
                out[1] = static_cast<uint8_t>((uint32_t(p00[1]) + p10[1] + p01[1] + p11[1] + 2u) >> 2u);
                out[2] = static_cast<uint8_t>((uint32_t(p00[2]) + p10[2] + p01[2] + p11[2] + 2u) >> 2u);
                out[3] = static_cast<uint8_t>((uint32_t(p00[3]) + p10[3] + p01[3] + p11[3] + 2u) >> 2u);
                row0 += 8;
                row1 += 8;
                out += 4;
            }
            if (!evenW) {
                const uint8_t* p00 = row0;
                const uint8_t* p01 = row1;
                out[0] = static_cast<uint8_t>((uint32_t(p00[0]) + p01[0] + 1u) >> 1u);
                out[1] = static_cast<uint8_t>((uint32_t(p00[1]) + p01[1] + 1u) >> 1u);
                out[2] = static_cast<uint8_t>((uint32_t(p00[2]) + p01[2] + 1u) >> 1u);
                out[3] = static_cast<uint8_t>((uint32_t(p00[3]) + p01[3] + 1u) >> 1u);
            }
        }
        prevPtr = dstPtr;
        dstPtr += static_cast<size_t>(nextW) * nextH * 4u;
        prevW = nextW;
        prevH = nextH;
    }

    return bgfx::createTexture2D(
        static_cast<uint16_t>(width),
        static_cast<uint16_t>(height),
        true,
        1,
        bgfx::TextureFormat::RGBA8,
        samplerFlags,
        mem);
}

bool GpuModel::Upload(const engine::assets::ModelData& cpuModel) {
    Destroy();

    const bgfx::VertexLayout& layout = GetVertexLayout();

    // Upload textures with full CPU-generated mipmap pyramid & anisotropic filtering
    m_textures.reserve(cpuModel.textures.size());
    for (const auto& tex : cpuModel.textures) {
        if (tex.width == 0 || tex.height == 0 || tex.rgba8.empty()) {
            m_textures.push_back(BGFX_INVALID_HANDLE);
            continue;
        }
        bgfx::TextureHandle th = CreateMipmappedTextureRGBA8(
            tex.width,
            tex.height,
            tex.rgba8.data(),
            BGFX_SAMPLER_MIN_ANISOTROPIC | BGFX_SAMPLER_MAG_ANISOTROPIC);
        m_textures.push_back(th);
    }

    // Copy materials
    m_materials.reserve(cpuModel.materials.size());
    for (const auto& mat : cpuModel.materials) {
        GpuMaterial gm;
        gm.baseColorFactor = mat.baseColorFactor;
        gm.emissiveFactor = mat.emissiveFactor;
        gm.metallicFactor = mat.metallicFactor;
        gm.roughnessFactor = mat.roughnessFactor;
        gm.textureIndex = mat.baseColorTextureIndex;
        gm.normalTextureIndex = mat.normalTextureIndex;
        gm.ormTextureIndex = mat.ormTextureIndex;
        gm.emissiveTextureIndex = mat.emissiveTextureIndex;
        gm.alphaMode = mat.alphaMode;
        gm.alphaCutoff = mat.alphaCutoff;
        gm.doubleSided = mat.doubleSided;
        m_materials.push_back(gm);
    }

    // Upload mesh primitives
    m_instances.reserve(cpuModel.instances.size());
    for (const auto& inst : cpuModel.instances) {
        GpuMeshInstance gpuInst;
        gpuInst.name = inst.name;
        gpuInst.worldTransform = inst.worldTransform;
        gpuInst.nodeIndex = inst.nodeIndex;
        gpuInst.skinIndex = inst.skinIndex;
        glm::vec3 instMin(1e9f);
        glm::vec3 instMax(-1e9f);
        bool instHasVerts = false;

        for (const auto& prim : inst.primitives) {
            if (prim.vertices.empty() || prim.indices.empty()) {
                continue;
            }
            for (const auto& v : prim.vertices) {
                instMin = glm::min(instMin, v.position);
                instMax = glm::max(instMax, v.position);
                instHasVerts = true;
            }
            GpuPrimitive gp;
            gp.materialIndex = prim.materialIndex;
            gp.vertexCount = static_cast<uint32_t>(prim.vertices.size());
            gp.indexCount = static_cast<uint32_t>(prim.indices.size());

            const bgfx::Memory* vbMem = bgfx::copy(
                prim.vertices.data(),
                static_cast<uint32_t>(prim.vertices.size() * sizeof(engine::assets::VertexPNUV)));
            gp.vbh = bgfx::createVertexBuffer(vbMem, layout);

            const bgfx::Memory* ibMem = bgfx::copy(
                prim.indices.data(),
                static_cast<uint32_t>(prim.indices.size() * sizeof(uint32_t)));
            gp.ibh = bgfx::createIndexBuffer(ibMem, BGFX_BUFFER_INDEX32);

            if (!bgfx::isValid(gp.vbh) || !bgfx::isValid(gp.ibh)) {
                ENGINE_ERROR("GpuModel: failed creating buffers for instance '{}'", inst.name);
                if (bgfx::isValid(gp.vbh)) {
                    bgfx::destroy(gp.vbh);
                }
                if (bgfx::isValid(gp.ibh)) {
                    bgfx::destroy(gp.ibh);
                }
                continue;
            }
            gpuInst.primitives.push_back(gp);
        }

        if (!gpuInst.primitives.empty()) {
            if (instHasVerts) {
                gpuInst.aabbMin = instMin;
                gpuInst.aabbMax = instMax;
            }
            m_instances.push_back(std::move(gpuInst));
        }
    }

    m_aabbMin = cpuModel.aabbMin;
    m_aabbMax = cpuModel.aabbMax;
    m_totalVertices = cpuModel.totalVertices;
    m_totalIndices = cpuModel.totalIndices;

    return !m_instances.empty();
}

void GpuModel::Destroy() {
    for (auto& inst : m_instances) {
        for (auto& prim : inst.primitives) {
            if (bgfx::isValid(prim.vbh)) {
                bgfx::destroy(prim.vbh);
            }
            if (bgfx::isValid(prim.ibh)) {
                bgfx::destroy(prim.ibh);
            }
        }
    }
    m_instances.clear();

    for (auto& th : m_textures) {
        if (bgfx::isValid(th)) {
            bgfx::destroy(th);
        }
    }
    m_textures.clear();
    m_materials.clear();
    m_totalVertices = 0;
    m_totalIndices = 0;
}

} // namespace engine::renderer
