#include "engine/core/Vfs.hpp"
#include "engine/core/Log.hpp"

#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_iostream.h>
#include <cstring>
#include <filesystem>

namespace engine::core {

std::string Vfs::s_assetRoot = "assets";

void Vfs::Init(const std::string& assetRootOverride) {
    if (!assetRootOverride.empty()) {
        s_assetRoot = assetRootOverride;
        ENGINE_INFO("Vfs asset root (override): {}", s_assetRoot);
        return;
    }

#if defined(__ANDROID__)
    // SDL3 on Android maps relative paths directly inside APK assets/.
    s_assetRoot = "";
    ENGINE_INFO("Vfs asset root (Android APK assets)");
#elif defined(__EMSCRIPTEN__)
    s_assetRoot = "assets";
    ENGINE_INFO("Vfs asset root (Emscripten preloaded assets): {}", s_assetRoot);
#else
    namespace fs = std::filesystem;
    std::vector<fs::path> candidates;
    candidates.emplace_back(fs::current_path() / "assets");

    if (const char* base = SDL_GetBasePath()) {
        fs::path basePath(base);
        candidates.emplace_back(basePath / "assets");
        candidates.emplace_back(basePath.parent_path() / "assets");
        candidates.emplace_back(basePath.parent_path().parent_path() / "assets");
        candidates.emplace_back(basePath.parent_path().parent_path().parent_path() / "assets");
        candidates.emplace_back(basePath.parent_path().parent_path().parent_path().parent_path() / "assets");
    }

    for (const auto& candidate : candidates) {
        std::error_code ec;
        if (fs::exists(candidate, ec) && fs::is_directory(candidate, ec)) {
            s_assetRoot = fs::weakly_canonical(candidate, ec).string();
            ENGINE_INFO("Vfs asset root resolved: {}", s_assetRoot);
            return;
        }
    }

    ENGINE_WARN("Vfs could not locate 'assets' directory; defaulting to relative 'assets'");
    s_assetRoot = "assets";
#endif
}

std::string Vfs::Resolve(const std::string& relativePath) {
    if (relativePath.empty()) {
        return s_assetRoot;
    }
    std::filesystem::path p(relativePath);
    if (p.is_absolute()) {
        return p.string();
    }
    return (std::filesystem::path(s_assetRoot) / p).generic_string();
}

bool Vfs::ReadBinary(const std::string& relativePath, std::vector<uint8_t>& outBytes) {
    const std::string fullPath = Resolve(relativePath);
    size_t size = 0;
    void* data = SDL_LoadFile(fullPath.c_str(), &size);
    if (!data) {
        ENGINE_ERROR("Vfs::ReadBinary failed for '{}': {}", fullPath, SDL_GetError());
        return false;
    }

    outBytes.resize(size);
    if (size > 0) {
        std::memcpy(outBytes.data(), data, size);
    }
    SDL_free(data);
    return true;
}

bool Vfs::ReadText(const std::string& relativePath, std::string& outText) {
    std::vector<uint8_t> bytes;
    if (!ReadBinary(relativePath, bytes)) {
        return false;
    }
    outText.assign(reinterpret_cast<const char*>(bytes.data()), bytes.size());
    return true;
}

} // namespace engine::core
