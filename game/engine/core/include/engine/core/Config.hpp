#pragma once

#include <cstdint>
#include <string>

namespace engine::core {

struct EngineConfig {
    std::string windowTitle = "Ironline Ops — 3D Tactical Arena";
    uint32_t windowWidth = 1280;
    uint32_t windowHeight = 720;
    bool fullscreen = true;
    bool borderless = true;
    bool vsync = true;
    std::string rendererBackend = "auto"; // auto, d3d11, d3d12, vulkan, opengl, opengles
    std::string initialModel = "models/props/tactical_crate.glb";
    float cameraMoveSpeed = 6.0f;
    float cameraLookSensitivity = 0.15f;
};

class ConfigLoader {
public:
    static EngineConfig LoadEngineConfig(const std::string& relativePath = "config/engine.json");
    static std::string GetEnvVar(const char* name);
};

} // namespace engine::core
