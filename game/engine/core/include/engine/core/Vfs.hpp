#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace engine::core {

/// Cross-platform Virtual File System for reading assets from disk,
/// Android APK assets, or Emscripten preloaded files via SDL3 I/O.
class Vfs {
public:
    static void Init(const std::string& assetRootOverride = "");
    static const std::string& AssetRoot() { return s_assetRoot; }

    /// Resolves a relative asset path (e.g. "models/crate.glb") into a readable path.
    [[nodiscard]] static std::string Resolve(const std::string& relativePath);

    /// Reads an entire binary file via SDL_LoadFile.
    [[nodiscard]] static bool ReadBinary(const std::string& relativePath, std::vector<uint8_t>& outBytes);

    /// Reads an entire text file via SDL_LoadFile.
    [[nodiscard]] static bool ReadText(const std::string& relativePath, std::string& outText);

private:
    static std::string s_assetRoot;
};

} // namespace engine::core
