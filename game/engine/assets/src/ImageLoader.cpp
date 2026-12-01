#include "engine/assets/ImageLoader.hpp"
#include "engine/core/Vfs.hpp"

#include <stb_image.h>

namespace engine::assets {

bool LoadImageFromVfs(const std::string& path, DecodedImage& out) {
    std::vector<uint8_t> bytes;
    if (!engine::core::Vfs::ReadBinary(path, bytes) || bytes.empty()) {
        return false;
    }

    int width = 0;
    int height = 0;
    int channels = 0;
    stbi_uc* pixels = stbi_load_from_memory(
        bytes.data(), static_cast<int>(bytes.size()),
        &width, &height, &channels, 4);
    if (!pixels || width <= 0 || height <= 0) {
        if (pixels) stbi_image_free(pixels);
        return false;
    }

    out.width = static_cast<uint32_t>(width);
    out.height = static_cast<uint32_t>(height);
    out.rgba8.assign(pixels, pixels + static_cast<size_t>(width) * height * 4u);
    stbi_image_free(pixels);
    return true;
}

bool LoadHdrFromVfs(const std::string& path, DecodedHdr& out) {
    std::vector<uint8_t> bytes;
    if (!engine::core::Vfs::ReadBinary(path, bytes) || bytes.empty()) {
        return false;
    }
    int width = 0;
    int height = 0;
    int channels = 0;
    float* pixels = stbi_loadf_from_memory(
        bytes.data(), static_cast<int>(bytes.size()), &width, &height, &channels, 3);
    if (!pixels || width <= 0 || height <= 0) {
        if (pixels) stbi_image_free(pixels);
        return false;
    }
    out.width = static_cast<uint32_t>(width);
    out.height = static_cast<uint32_t>(height);
    out.rgb.assign(pixels, pixels + static_cast<size_t>(width) * height * 3u);
    stbi_image_free(pixels);
    return true;
}

} // namespace engine::assets
