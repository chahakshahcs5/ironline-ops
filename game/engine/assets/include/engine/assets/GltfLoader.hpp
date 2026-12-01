#pragma once

#include "engine/assets/ModelData.hpp"

#include <optional>
#include <string>

namespace engine::assets {

class GltfLoader {
public:
    /// Loads a .glb or .gltf model via Vfs, capping decoded texture dimensions
    /// to maxTextureDim (0 = uncapped) to prevent GPU/CPU memory bloat. Returns std::nullopt on failure.
    [[nodiscard]] static std::optional<ModelData> LoadFromVfs(
        const std::string& relativePath,
        uint32_t maxTextureDim = 512);

    /// Decodes a standalone image file (.png, .jpg, etc.) via Vfs into RGBA8.
    [[nodiscard]] static std::optional<TextureImage> LoadImageFromVfs(const std::string& relativePath);
};

} // namespace engine::assets
