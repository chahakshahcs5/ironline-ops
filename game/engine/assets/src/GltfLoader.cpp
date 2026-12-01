#define CGLTF_IMPLEMENTATION
#include <cgltf.h>

#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>

#include "engine/assets/GltfLoader.hpp"
#include "engine/core/Log.hpp"
#include "engine/core/Vfs.hpp"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <filesystem>
#include <glm/gtc/type_ptr.hpp>
#include <limits>
#include <unordered_map>

namespace engine::assets {

namespace {

struct VfsFileContext {
    std::string baseDir;
};

cgltf_result VfsReadCallback(
    const cgltf_memory_options* /*memory_options*/,
    const cgltf_file_options* file_options,
    const char* path,
    cgltf_size* size,
    void** data) {
    if (!path || !data || !size) {
        return cgltf_result_invalid_options;
    }

    const auto* ctx = static_cast<const VfsFileContext*>(file_options->user_data);
    std::vector<uint8_t> bytes;
    // cgltf_load_buffers already combines gltf_path's directory with buffer->uri, so try raw `path` first.
    if (!engine::core::Vfs::ReadBinary(path, bytes)) {
        if (!ctx || ctx->baseDir.empty()) {
            return cgltf_result_file_not_found;
        }
        const std::string relPath = (std::filesystem::path(ctx->baseDir) / path).generic_string();
        if (!engine::core::Vfs::ReadBinary(relPath, bytes)) {
            return cgltf_result_file_not_found;
        }
    }

    void* buffer = std::malloc(bytes.size());
    if (!buffer) {
        return cgltf_result_out_of_memory;
    }
    if (!bytes.empty()) {
        std::memcpy(buffer, bytes.data(), bytes.size());
    }
    *size = bytes.size();
    *data = buffer;
    return cgltf_result_success;
}

void VfsReleaseCallback(
    const cgltf_memory_options* /*memory_options*/,
    const cgltf_file_options* /*file_options*/,
    void* data) {
    std::free(data);
}

void DownsampleRgba8IfNeeded(TextureImage& tex, uint32_t maxDim) {
    if (maxDim == 0 || (tex.width <= maxDim && tex.height <= maxDim) || tex.rgba8.empty()) {
        return;
    }
    while (tex.width > maxDim || tex.height > maxDim) {
        const uint32_t nextW = std::max(1u, tex.width >> 1u);
        const uint32_t nextH = std::max(1u, tex.height >> 1u);
        std::vector<uint8_t> down(static_cast<size_t>(nextW) * nextH * 4u);
        const size_t prevStride = static_cast<size_t>(tex.width) * 4u;
        const bool evenW = (tex.width >= nextW * 2u);
        for (uint32_t y = 0; y < nextH; ++y) {
            const uint32_t sy0 = y * 2u;
            const uint32_t sy1 = (sy0 + 1u < tex.height) ? (sy0 + 1u) : (tex.height - 1u);
            const uint8_t* r0 = tex.rgba8.data() + static_cast<size_t>(sy0) * prevStride;
            const uint8_t* r1 = tex.rgba8.data() + static_cast<size_t>(sy1) * prevStride;
            uint8_t* dst = down.data() + static_cast<size_t>(y) * nextW * 4u;
            const uint32_t fastEnd = evenW ? nextW : (nextW - 1u);
            for (uint32_t x = 0; x < fastEnd; ++x) {
                dst[0] = static_cast<uint8_t>((uint32_t(r0[0]) + r0[4] + r1[0] + r1[4] + 2u) >> 2u);
                dst[1] = static_cast<uint8_t>((uint32_t(r0[1]) + r0[5] + r1[1] + r1[5] + 2u) >> 2u);
                dst[2] = static_cast<uint8_t>((uint32_t(r0[2]) + r0[6] + r1[2] + r1[6] + 2u) >> 2u);
                dst[3] = static_cast<uint8_t>((uint32_t(r0[3]) + r0[7] + r1[3] + r1[7] + 2u) >> 2u);
                r0 += 8;
                r1 += 8;
                dst += 4;
            }
            if (!evenW) {
                dst[0] = static_cast<uint8_t>((uint32_t(r0[0]) + r1[0] + 1u) >> 1u);
                dst[1] = static_cast<uint8_t>((uint32_t(r0[1]) + r1[1] + 1u) >> 1u);
                dst[2] = static_cast<uint8_t>((uint32_t(r0[2]) + r1[2] + 1u) >> 1u);
                dst[3] = static_cast<uint8_t>((uint32_t(r0[3]) + r1[3] + 1u) >> 1u);
            }
        }
        tex.rgba8 = std::move(down);
        tex.width = nextW;
        tex.height = nextH;
    }
}

std::optional<TextureImage> DecodeImage(
    const cgltf_image* image,
    const std::string& baseDir,
    uint32_t maxTextureDim) {
    if (!image) {
        return std::nullopt;
    }

    int width = 0;
    int height = 0;
    int channels = 0;
    stbi_uc* pixels = nullptr;

    if (image->buffer_view && image->buffer_view->buffer && image->buffer_view->buffer->data) {
        const auto* basePtr = static_cast<const uint8_t*>(image->buffer_view->buffer->data);
        const uint8_t* imgPtr = basePtr + image->buffer_view->offset;
        pixels = stbi_load_from_memory(
            imgPtr,
            static_cast<int>(image->buffer_view->size),
            &width,
            &height,
            &channels,
            4);
    } else if (image->uri) {
        // Data URIs handled by cgltf_load_buffer_base64 if needed; here handle relative file URIs.
        const std::string uriStr = image->uri;
        if (uriStr.rfind("data:", 0) == 0) {
            ENGINE_WARN("Data URI images not directly supported; prefer embedded GLB bufferView");
            return std::nullopt;
        }
        const std::string relPath = baseDir.empty()
            ? uriStr
            : (std::filesystem::path(baseDir) / uriStr).generic_string();
        std::vector<uint8_t> fileBytes;
        if (engine::core::Vfs::ReadBinary(relPath, fileBytes)) {
            pixels = stbi_load_from_memory(
                fileBytes.data(),
                static_cast<int>(fileBytes.size()),
                &width,
                &height,
                &channels,
                4);
        }
    }

    if (!pixels || width <= 0 || height <= 0) {
        if (pixels) {
            stbi_image_free(pixels);
        }
        return std::nullopt;
    }

    TextureImage tex;
    tex.width = static_cast<uint32_t>(width);
    tex.height = static_cast<uint32_t>(height);
    tex.debugName = image->name ? image->name : (image->uri ? image->uri : "embedded_tex");
    tex.rgba8.assign(pixels, pixels + static_cast<size_t>(width) * static_cast<size_t>(height) * 4);
    stbi_image_free(pixels);
    DownsampleRgba8IfNeeded(tex, maxTextureDim);
    return tex;
}

void ComputeFlatNormals(PrimitiveData& prim) {
    if (prim.indices.size() < 3) {
        return;
    }
    for (auto& v : prim.vertices) {
        v.normal = glm::vec3(0.0f);
    }
    for (size_t i = 0; i + 2 < prim.indices.size(); i += 3) {
        const uint32_t i0 = prim.indices[i];
        const uint32_t i1 = prim.indices[i + 1];
        const uint32_t i2 = prim.indices[i + 2];
        if (i0 >= prim.vertices.size() || i1 >= prim.vertices.size() || i2 >= prim.vertices.size()) {
            continue;
        }
        const glm::vec3 e1 = prim.vertices[i1].position - prim.vertices[i0].position;
        const glm::vec3 e2 = prim.vertices[i2].position - prim.vertices[i0].position;
        const glm::vec3 n = glm::cross(e1, e2);
        prim.vertices[i0].normal += n;
        prim.vertices[i1].normal += n;
        prim.vertices[i2].normal += n;
    }
    for (auto& v : prim.vertices) {
        const float len = glm::length(v.normal);
        v.normal = (len > 1e-6f) ? (v.normal / len) : glm::vec3(0.0f, 1.0f, 0.0f);
    }
}

PrimitiveData ExtractPrimitive(
    const cgltf_primitive& prim,
    const std::unordered_map<const cgltf_material*, int32_t>& materialMap) {
    PrimitiveData out;

    if (prim.material) {
        auto it = materialMap.find(prim.material);
        if (it != materialMap.end()) {
            out.materialIndex = it->second;
        }
    }

    const cgltf_accessor* posAccessor = nullptr;
    const cgltf_accessor* normAccessor = nullptr;
    const cgltf_accessor* uvAccessor = nullptr;
    const cgltf_accessor* jointsAccessor = nullptr;
    const cgltf_accessor* weightsAccessor = nullptr;

    for (cgltf_size i = 0; i < prim.attributes_count; ++i) {
        const auto& attr = prim.attributes[i];
        if (attr.type == cgltf_attribute_type_position) {
            posAccessor = attr.data;
        } else if (attr.type == cgltf_attribute_type_normal) {
            normAccessor = attr.data;
        } else if (attr.type == cgltf_attribute_type_texcoord && attr.index == 0) {
            uvAccessor = attr.data;
        } else if (attr.type == cgltf_attribute_type_joints && attr.index == 0) {
            jointsAccessor = attr.data;
        } else if (attr.type == cgltf_attribute_type_weights && attr.index == 0) {
            weightsAccessor = attr.data;
        }
    }

    if (!posAccessor || posAccessor->count == 0) {
        return out;
    }

    const cgltf_size vertCount = posAccessor->count;
    out.vertices.resize(vertCount);
    const bool hasSkin = (jointsAccessor && weightsAccessor);
    if (hasSkin) {
        out.skinVertices.resize(vertCount);
    }

    for (cgltf_size i = 0; i < vertCount; ++i) {
        float p[3]{0.0f, 0.0f, 0.0f};
        cgltf_accessor_read_float(posAccessor, i, p, 3);
        out.vertices[i].position = glm::vec3(p[0], p[1], p[2]);

        if (normAccessor) {
            float n[3]{0.0f, 1.0f, 0.0f};
            cgltf_accessor_read_float(normAccessor, i, n, 3);
            out.vertices[i].normal = glm::vec3(n[0], n[1], n[2]);
        }

        if (uvAccessor) {
            float uv[2]{0.0f, 0.0f};
            cgltf_accessor_read_float(uvAccessor, i, uv, 2);
            out.vertices[i].texcoord = glm::vec2(uv[0], uv[1]);
        }

        if (hasSkin) {
            cgltf_uint jIdx[4]{0, 0, 0, 0};
            cgltf_float wVal[4]{1.0f, 0.0f, 0.0f, 0.0f};
            cgltf_accessor_read_uint(jointsAccessor, i, jIdx, 4);
            cgltf_accessor_read_float(weightsAccessor, i, wVal, 4);
            const float sum = wVal[0] + wVal[1] + wVal[2] + wVal[3];
            const float inv = (sum > 1e-5f) ? (1.0f / sum) : 1.0f;
            auto& sk = out.skinVertices[i];
            for (int k = 0; k < 4; ++k) {
                sk.joints[k] = static_cast<uint16_t>(jIdx[k]);
                sk.weights[k] = (sum > 1e-5f) ? (static_cast<float>(wVal[k]) * inv) : (k == 0 ? 1.0f : 0.0f);
            }
        }
    }

    if (prim.indices) {
        out.indices.resize(prim.indices->count);
        for (cgltf_size i = 0; i < prim.indices->count; ++i) {
            out.indices[i] = static_cast<uint32_t>(cgltf_accessor_read_index(prim.indices, i));
        }
    } else {
        out.indices.resize(vertCount);
        for (cgltf_size i = 0; i < vertCount; ++i) {
            out.indices[i] = static_cast<uint32_t>(i);
        }
    }

    if (!normAccessor) {
        ComputeFlatNormals(out);
    }

    return out;
}

} // namespace

namespace {

// glTF stores roughness+metallic in one texture (G/B) and occlusion in a
// separate texture (R). Compose them into the single ORM layout the lit shader
// expects: R=AO, G=roughness, B=metallic. Nearest sampling handles the common
// case of differently sized source maps without any GPU work.
TextureImage ComposeOrmTexture(const TextureImage* ao, const TextureImage* mr) {
    TextureImage out;
    out.width = mr ? mr->width : (ao ? ao->width : 1u);
    out.height = mr ? mr->height : (ao ? ao->height : 1u);
    out.width = std::max(1u, out.width);
    out.height = std::max(1u, out.height);
    out.debugName = "composed_orm";
    out.rgba8.assign(static_cast<size_t>(out.width) * out.height * 4u, 0);

    const auto sampleChannel = [&](const TextureImage* img, uint32_t x, uint32_t y,
                                   uint32_t channel, uint8_t fallback) -> uint8_t {
        if (!img || img->width == 0 || img->height == 0 || img->rgba8.empty()) return fallback;
        const uint32_t sx = std::min(img->width - 1u,
            static_cast<uint32_t>((static_cast<uint64_t>(x) * img->width) / out.width));
        const uint32_t sy = std::min(img->height - 1u,
            static_cast<uint32_t>((static_cast<uint64_t>(y) * img->height) / out.height));
        return img->rgba8[(static_cast<size_t>(sy) * img->width + sx) * 4u + channel];
    };

    for (uint32_t y = 0; y < out.height; ++y) {
        for (uint32_t x = 0; x < out.width; ++x) {
            uint8_t* dst = &out.rgba8[(static_cast<size_t>(y) * out.width + x) * 4u];
            dst[0] = sampleChannel(ao, x, y, 0, 255); // AO
            dst[1] = sampleChannel(mr, x, y, 1, 255); // roughness
            dst[2] = sampleChannel(mr, x, y, 2, 0);   // metallic
            dst[3] = 255;
        }
    }
    return out;
}

} // namespace

std::optional<ModelData> GltfLoader::LoadFromVfs(
    const std::string& relativePath,
    uint32_t maxTextureDim) {
    std::vector<uint8_t> bytes;
    if (!engine::core::Vfs::ReadBinary(relativePath, bytes) || bytes.empty()) {
        ENGINE_ERROR("GltfLoader: failed to read '{}'", relativePath);
        return std::nullopt;
    }

    const std::string baseDir = std::filesystem::path(relativePath).parent_path().generic_string();
    VfsFileContext vfsCtx{baseDir};

    cgltf_options options{};
    options.file.read = &VfsReadCallback;
    options.file.release = &VfsReleaseCallback;
    options.file.user_data = &vfsCtx;

    cgltf_data* data = nullptr;
    const cgltf_result parseRes = cgltf_parse(&options, bytes.data(), bytes.size(), &data);
    if (parseRes != cgltf_result_success || !data) {
        ENGINE_ERROR("GltfLoader: cgltf_parse failed for '{}' (err={})", relativePath, static_cast<int>(parseRes));
        return std::nullopt;
    }

    const cgltf_result bufRes = cgltf_load_buffers(&options, data, relativePath.c_str());
    if (bufRes != cgltf_result_success) {
        ENGINE_ERROR("GltfLoader: cgltf_load_buffers failed for '{}' (err={})", relativePath, static_cast<int>(bufRes));
        cgltf_free(data);
        return std::nullopt;
    }

    ModelData model;
    model.sourcePath = relativePath;

    // Decode images (capped to maxTextureDim to prevent multi-megabyte mipmap bloat)
    std::unordered_map<const cgltf_image*, int32_t> imageMap;
    for (cgltf_size i = 0; i < data->images_count; ++i) {
        if (auto tex = DecodeImage(&data->images[i], baseDir, maxTextureDim)) {
            imageMap[&data->images[i]] = static_cast<int32_t>(model.textures.size());
            model.textures.push_back(std::move(*tex));
        }
    }

    // Extract materials. glTF keeps occlusion (R) and metallic/roughness (G/B) in
    // separate textures, so compose a single ORM texture per unique pair.
    std::unordered_map<const cgltf_material*, int32_t> materialMap;
    std::unordered_map<uint64_t, int32_t> composedOrmCache;
    for (cgltf_size i = 0; i < data->materials_count; ++i) {
        const cgltf_material& src = data->materials[i];
        MaterialData mat;
        mat.name = src.name ? src.name : ("mat_" + std::to_string(i));
        if (src.has_pbr_metallic_roughness) {
            const auto& pbr = src.pbr_metallic_roughness;
            mat.baseColorFactor = glm::vec4(
                pbr.base_color_factor[0],
                pbr.base_color_factor[1],
                pbr.base_color_factor[2],
                pbr.base_color_factor[3]);
            mat.metallicFactor = pbr.metallic_factor;
            mat.roughnessFactor = pbr.roughness_factor;
            if (pbr.base_color_texture.texture && pbr.base_color_texture.texture->image) {
                auto it = imageMap.find(pbr.base_color_texture.texture->image);
                if (it != imageMap.end()) {
                    mat.baseColorTextureIndex = it->second;
                }
            }

            int32_t mrIndex = -1;
            if (pbr.metallic_roughness_texture.texture && pbr.metallic_roughness_texture.texture->image) {
                auto it = imageMap.find(pbr.metallic_roughness_texture.texture->image);
                if (it != imageMap.end()) mrIndex = it->second;
            }
            int32_t aoIndex = -1;
            if (src.occlusion_texture.texture && src.occlusion_texture.texture->image) {
                auto it = imageMap.find(src.occlusion_texture.texture->image);
                if (it != imageMap.end()) aoIndex = it->second;
            }
            if (mrIndex >= 0 || aoIndex >= 0) {
                const uint64_t key = (static_cast<uint64_t>(static_cast<uint32_t>(mrIndex)) << 32) |
                                     static_cast<uint32_t>(aoIndex);
                auto cached = composedOrmCache.find(key);
                if (cached != composedOrmCache.end()) {
                    mat.ormTextureIndex = cached->second;
                } else {
                    const TextureImage* mrImg = mrIndex >= 0 ? &model.textures[static_cast<size_t>(mrIndex)] : nullptr;
                    const TextureImage* aoImg = aoIndex >= 0 ? &model.textures[static_cast<size_t>(aoIndex)] : nullptr;
                    TextureImage composed = ComposeOrmTexture(aoImg, mrImg);
                    const int32_t composedIndex = static_cast<int32_t>(model.textures.size());
                    model.textures.push_back(std::move(composed));
                    mat.ormTextureIndex = composedIndex;
                    composedOrmCache.emplace(key, composedIndex);
                }
            }
        }
        if (src.normal_texture.texture && src.normal_texture.texture->image) {
            auto it = imageMap.find(src.normal_texture.texture->image);
            if (it != imageMap.end()) {
                mat.normalTextureIndex = it->second;
            }
        }
        mat.emissiveFactor = glm::vec3(
            src.emissive_factor[0], src.emissive_factor[1], src.emissive_factor[2]);
        if (src.emissive_texture.texture && src.emissive_texture.texture->image) {
            auto it = imageMap.find(src.emissive_texture.texture->image);
            if (it != imageMap.end()) mat.emissiveTextureIndex = it->second;
        }
        switch (src.alpha_mode) {
        case cgltf_alpha_mode_mask:
            mat.alphaMode = AlphaMode::Mask;
            mat.alphaCutoff = src.alpha_cutoff > 0.0f ? src.alpha_cutoff : 0.5f;
            break;
        case cgltf_alpha_mode_blend:
            mat.alphaMode = AlphaMode::Blend;
            break;
        default:
            break;
        }
        mat.doubleSided = src.double_sided != 0 || mat.alphaMode != AlphaMode::Opaque;
        materialMap[&src] = static_cast<int32_t>(model.materials.size());
        model.materials.push_back(std::move(mat));
    }

    // Build pointer-to-index maps for nodes and skins so animations & skeletons link cleanly
    std::unordered_map<const cgltf_node*, int32_t> nodePtrToIndex;
    std::unordered_map<const cgltf_skin*, int32_t> skinPtrToIndex;
    if (data->nodes_count > 0) {
        model.nodes.resize(data->nodes_count);
        for (cgltf_size i = 0; i < data->nodes_count; ++i) {
            nodePtrToIndex[&data->nodes[i]] = static_cast<int32_t>(i);
        }
        for (cgltf_size i = 0; i < data->nodes_count; ++i) {
            const cgltf_node& srcNode = data->nodes[i];
            SkeletonNode& dstNode = model.nodes[i];
            dstNode.name = srcNode.name ? srcNode.name : ("node_" + std::to_string(i));
            if (srcNode.parent) {
                auto it = nodePtrToIndex.find(srcNode.parent);
                if (it != nodePtrToIndex.end()) {
                    dstNode.parentIndex = it->second;
                }
            } else {
                model.rootNodes.push_back(static_cast<int32_t>(i));
            }
            for (cgltf_size c = 0; c < srcNode.children_count; ++c) {
                auto it = nodePtrToIndex.find(srcNode.children[c]);
                if (it != nodePtrToIndex.end()) {
                    dstNode.children.push_back(it->second);
                }
            }
            if (srcNode.has_matrix) {
                dstNode.hasMatrixOnly = true;
                dstNode.localBindTransform = glm::make_mat4(srcNode.matrix);
            } else {
                if (srcNode.has_translation) {
                    dstNode.translation = glm::vec3(srcNode.translation[0], srcNode.translation[1], srcNode.translation[2]);
                }
                if (srcNode.has_rotation) {
                    dstNode.rotation = glm::normalize(glm::quat(
                        srcNode.rotation[3], srcNode.rotation[0], srcNode.rotation[1], srcNode.rotation[2]));
                }
                if (srcNode.has_scale) {
                    dstNode.scale = glm::vec3(srcNode.scale[0], srcNode.scale[1], srcNode.scale[2]);
                }
                cgltf_float localMtx[16];
                cgltf_node_transform_local(&srcNode, localMtx);
                dstNode.localBindTransform = glm::make_mat4(localMtx);
            }
        }
    }

    for (cgltf_size s = 0; s < data->skins_count; ++s) {
        const cgltf_skin& srcSkin = data->skins[s];
        SkinData skinData;
        skinData.name = srcSkin.name ? srcSkin.name : ("skin_" + std::to_string(s));
        skinData.jointNodeIndices.reserve(srcSkin.joints_count);
        skinData.inverseBindMatrices.resize(srcSkin.joints_count, glm::mat4(1.0f));
        for (cgltf_size j = 0; j < srcSkin.joints_count; ++j) {
            auto it = nodePtrToIndex.find(srcSkin.joints[j]);
            skinData.jointNodeIndices.push_back(it != nodePtrToIndex.end() ? it->second : -1);
            if (srcSkin.inverse_bind_matrices) {
                cgltf_float m[16]{};
                if (cgltf_accessor_read_float(srcSkin.inverse_bind_matrices, j, m, 16)) {
                    skinData.inverseBindMatrices[j] = glm::make_mat4(m);
                }
            }
        }
        skinPtrToIndex[&srcSkin] = static_cast<int32_t>(model.skins.size());
        model.skins.push_back(std::move(skinData));
    }

    for (cgltf_size a = 0; a < data->animations_count; ++a) {
        const cgltf_animation& srcAnim = data->animations[a];
        AnimationClipData clip;
        clip.name = srcAnim.name ? srcAnim.name : ("anim_" + std::to_string(a));
        for (cgltf_size c = 0; c < srcAnim.channels_count; ++c) {
            const cgltf_animation_channel& srcCh = srcAnim.channels[c];
            if (!srcCh.target_node || !srcCh.sampler || !srcCh.sampler->input || !srcCh.sampler->output) {
                continue;
            }
            auto nodeIt = nodePtrToIndex.find(srcCh.target_node);
            if (nodeIt == nodePtrToIndex.end()) {
                continue;
            }
            AnimChannelData ch;
            ch.nodeIndex = nodeIt->second;
            if (srcCh.target_path == cgltf_animation_path_type_translation) {
                ch.path = AnimPath::Translation;
            } else if (srcCh.target_path == cgltf_animation_path_type_rotation) {
                ch.path = AnimPath::Rotation;
            } else if (srcCh.target_path == cgltf_animation_path_type_scale) {
                ch.path = AnimPath::Scale;
            } else {
                continue;
            }
            const cgltf_size keyCount = srcCh.sampler->input->count;
            ch.times.resize(keyCount);
            ch.values.resize(keyCount, glm::vec4(0.0f));
            for (cgltf_size k = 0; k < keyCount; ++k) {
                cgltf_float tVal = 0.0f;
                cgltf_accessor_read_float(srcCh.sampler->input, k, &tVal, 1);
                ch.times[k] = tVal;
                clip.durationSec = std::max(clip.durationSec, static_cast<float>(tVal));
                cgltf_float v[4]{0.0f, 0.0f, 0.0f, 1.0f};
                const cgltf_size numComp = (ch.path == AnimPath::Rotation) ? 4 : 3;
                cgltf_accessor_read_float(srcCh.sampler->output, k, v, numComp);
                ch.values[k] = glm::vec4(v[0], v[1], v[2], v[3]);
            }
            clip.channels.push_back(std::move(ch));
        }
        model.animations.push_back(std::move(clip));
    }

    // Extract mesh instances via scene nodes (or fallback to raw meshes if no nodes exist)
    if (data->nodes_count > 0) {
        for (cgltf_size i = 0; i < data->nodes_count; ++i) {
            const cgltf_node& node = data->nodes[i];
            if (!node.mesh) {
                continue;
            }
            MeshInstanceData inst;
            inst.name = node.name ? node.name : ("node_" + std::to_string(i));
            inst.nodeIndex = static_cast<int32_t>(i);
            if (node.skin) {
                auto skIt = skinPtrToIndex.find(node.skin);
                if (skIt != skinPtrToIndex.end()) {
                    inst.skinIndex = skIt->second;
                }
            }
            cgltf_float worldMtx[16];
            cgltf_node_transform_world(&node, worldMtx);
            inst.worldTransform = glm::make_mat4(worldMtx);

            for (cgltf_size p = 0; p < node.mesh->primitives_count; ++p) {
                const cgltf_primitive& prim = node.mesh->primitives[p];
                if (prim.type != cgltf_primitive_type_triangles) {
                    continue;
                }
                PrimitiveData primData = ExtractPrimitive(prim, materialMap);
                if (!primData.vertices.empty()) {
                    inst.primitives.push_back(std::move(primData));
                }
            }
            if (!inst.primitives.empty()) {
                model.instances.push_back(std::move(inst));
            }
        }
    } else {
        for (cgltf_size m = 0; m < data->meshes_count; ++m) {
            MeshInstanceData inst;
            inst.name = data->meshes[m].name ? data->meshes[m].name : ("mesh_" + std::to_string(m));
            for (cgltf_size p = 0; p < data->meshes[m].primitives_count; ++p) {
                const cgltf_primitive& prim = data->meshes[m].primitives[p];
                if (prim.type != cgltf_primitive_type_triangles) {
                    continue;
                }
                PrimitiveData primData = ExtractPrimitive(prim, materialMap);
                if (!primData.vertices.empty()) {
                    inst.primitives.push_back(std::move(primData));
                }
            }
            if (!inst.primitives.empty()) {
                model.instances.push_back(std::move(inst));
            }
        }
    }

    // Compute bounds and counts
    glm::vec3 bMin(std::numeric_limits<float>::max());
    glm::vec3 bMax(std::numeric_limits<float>::lowest());
    for (const auto& inst : model.instances) {
        for (const auto& prim : inst.primitives) {
            model.totalVertices += prim.vertices.size();
            model.totalIndices += prim.indices.size();
            for (const auto& v : prim.vertices) {
                const glm::vec3 wp = glm::vec3(inst.worldTransform * glm::vec4(v.position, 1.0f));
                bMin = glm::min(bMin, wp);
                bMax = glm::max(bMax, wp);
            }
        }
    }
    if (model.totalVertices > 0) {
        model.aabbMin = bMin;
        model.aabbMax = bMax;
    }

    cgltf_free(data);

    // Prune orphaned metallic-roughness / occlusion source images that were baked into
    // composed ORM textures and aren't directly bound by any material, avoiding redundant
    // CPU mipmap generation and GPU texture uploads in GpuModel::Upload.
    {
        std::vector<bool> textureUsed(model.textures.size(), false);
        auto markUsed = [&](int32_t idx) {
            if (idx >= 0 && static_cast<size_t>(idx) < textureUsed.size()) {
                textureUsed[static_cast<size_t>(idx)] = true;
            }
        };
        for (const auto& mat : model.materials) {
            markUsed(mat.baseColorTextureIndex);
            markUsed(mat.normalTextureIndex);
            markUsed(mat.ormTextureIndex);
            markUsed(mat.emissiveTextureIndex);
        }
        for (size_t i = 0; i < model.textures.size(); ++i) {
            if (!textureUsed[i]) {
                model.textures[i].rgba8.clear();
                model.textures[i].rgba8.shrink_to_fit();
                model.textures[i].width = 0;
                model.textures[i].height = 0;
            }
        }
    }

    // Precompute skeletal bone lookup indices once at load time (zero per-frame string scans).
    {
        auto findSub = [&](const char* needle) -> int32_t {
            for (size_t i = 0; i < model.nodes.size(); ++i) {
                const std::string& s = model.nodes[i].name;
                auto it = std::search(s.begin(), s.end(), needle, needle + std::strlen(needle),
                    [](char a, char b) {
                        return std::tolower(static_cast<unsigned char>(a)) ==
                               std::tolower(static_cast<unsigned char>(b));
                    });
                if (it != s.end()) return static_cast<int32_t>(i);
            }
            return -1;
        };
        auto& rc = model.rigCache;
        rc.populated = true;
        rc.rightArm = findSub("mixamorig:RightArm");
        rc.isMixamo = (rc.rightArm >= 0);
        if (rc.isMixamo) {
            rc.spine = findSub("mixamorig:Spine");
            rc.spine1 = findSub("mixamorig:Spine1");
            rc.spine2 = findSub("mixamorig:Spine2");
            rc.head = findSub("mixamorig:Head");
            rc.rightForeArm = findSub("mixamorig:RightForeArm");
            rc.rightHand = findSub("mixamorig:RightHand");
            rc.leftArm = findSub("mixamorig:LeftArm");
            rc.leftForeArm = findSub("mixamorig:LeftForeArm");
            rc.leftHand = findSub("mixamorig:LeftHand");
        } else {
            rc.torso = findSub("Torso");
            rc.head = findSub("Head");
            rc.rightHand = findSub("Index1.R");
            if (rc.rightHand < 0) rc.rightHand = findSub("Wrist.R");
            rc.leftHand = findSub("Index1.L");
            if (rc.leftHand < 0) rc.leftHand = findSub("Wrist.L");
        }
    }

    ENGINE_INFO("Loaded glTF '{}': {} instances, {} verts, {} tris, {} textures, {} materials",
        relativePath,
        model.instances.size(),
        model.totalVertices,
        model.totalIndices / 3,
        model.textures.size(),
        model.materials.size());

    return model;
}

std::optional<TextureImage> GltfLoader::LoadImageFromVfs(const std::string& relativePath) {
    std::vector<uint8_t> bytes;
    if (!engine::core::Vfs::ReadBinary(relativePath, bytes) || bytes.empty()) {
        return std::nullopt;
    }

    int w = 0;
    int h = 0;
    int channels = 0;
    stbi_uc* pixels = stbi_load_from_memory(
        bytes.data(),
        static_cast<int>(bytes.size()),
        &w,
        &h,
        &channels,
        4);
    if (!pixels || w <= 0 || h <= 0) {
        if (pixels) {
            stbi_image_free(pixels);
        }
        return std::nullopt;
    }

    TextureImage img;
    img.width = static_cast<uint32_t>(w);
    img.height = static_cast<uint32_t>(h);
    img.debugName = relativePath;
    img.rgba8.assign(pixels, pixels + static_cast<size_t>(w) * static_cast<size_t>(h) * 4u);
    stbi_image_free(pixels);
    return img;
}

} // namespace engine::assets
