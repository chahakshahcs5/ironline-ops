#include "engine/core/Config.hpp"
#include "engine/core/Log.hpp"
#include "engine/core/Vfs.hpp"

#include <cstdlib>
#include <nlohmann/json.hpp>

namespace engine::core {

std::string ConfigLoader::GetEnvVar(const char* name) {
    if (!name || name[0] == '\0') return {};
#if defined(_WIN32)
    char* buf = nullptr;
    size_t len = 0;
    if (_dupenv_s(&buf, &len, name) == 0 && buf != nullptr) {
        std::string out(buf);
        std::free(buf);
        return out;
    }
    return {};
#else
    const char* val = std::getenv(name);
    return val ? std::string(val) : std::string{};
#endif
}

EngineConfig ConfigLoader::LoadEngineConfig(const std::string& relativePath) {
    EngineConfig cfg;
    std::string text;
    if (!Vfs::ReadText(relativePath, text)) {
        ENGINE_WARN("Using default EngineConfig ({} not found)", relativePath);
        return cfg;
    }

    try {
        const auto json = nlohmann::json::parse(text);
        if (json.contains("window")) {
            const auto& w = json["window"];
            cfg.windowTitle = w.value("title", cfg.windowTitle);
            cfg.windowWidth = w.value("width", cfg.windowWidth);
            cfg.windowHeight = w.value("height", cfg.windowHeight);
            cfg.fullscreen = w.value("fullscreen", cfg.fullscreen);
            cfg.borderless = w.value("borderless", cfg.borderless);
            cfg.vsync = w.value("vsync", cfg.vsync);
        }
        if (json.contains("renderer")) {
            cfg.rendererBackend = json["renderer"].value("backend", cfg.rendererBackend);
        }
        if (json.contains("scene")) {
            cfg.initialModel = json["scene"].value("initialModel", cfg.initialModel);
        }
        if (json.contains("camera")) {
            const auto& c = json["camera"];
            cfg.cameraMoveSpeed = c.value("moveSpeed", cfg.cameraMoveSpeed);
            cfg.cameraLookSensitivity = c.value("lookSensitivity", cfg.cameraLookSensitivity);
        }
        ENGINE_INFO("Loaded EngineConfig from {}", relativePath);
    } catch (const std::exception& e) {
        ENGINE_ERROR("Failed to parse {}: {}. Using defaults.", relativePath, e.what());
    }

    return cfg;
}

} // namespace engine::core
