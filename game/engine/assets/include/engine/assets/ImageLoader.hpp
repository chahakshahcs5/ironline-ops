#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace engine::assets {

struct DecodedImage {
    uint32_t width = 0;
    uint32_t height = 0;
    std::vector<uint8_t> rgba8; // top-down RGBA8
};

struct DecodedHdr {
    uint32_t width = 0;
    uint32_t height = 0;
    std::vector<float> rgb; // top-down linear HDR RGB (3 floats per pixel)
};

/// Decodes an equirectangular Radiance .hdr environment from the VFS.
bool LoadHdrFromVfs(const std::string& path, DecodedHdr& out);

/// Decodes a PNG/JPG asset from the VFS into top-down RGBA8.
/// stb_image's implementation lives in GltfLoader.cpp, so this is a thin
/// shared entry point for other modules (VFX atlas, UI textures).
bool LoadImageFromVfs(const std::string& path, DecodedImage& out);

} // namespace engine::assets
