#pragma once

#include <cstdint>
#include <glm/glm.hpp>
#include <string>
#include <unordered_map>

namespace engine::renderer {

enum class GraphicsQualityPreset : uint8_t {
    Low = 0,
    Medium = 1,
    High = 2,
    Ultra = 3
};

enum class WeatherPreset : uint8_t {
    Daylight = 0,
    OvercastRain = 1,
    DesertSandstorm = 2,
    NightRaid = 3
};

struct WeatherAtmosphere {
    glm::vec3 sunDirectionToLight{0.55f, 0.78f, 0.30f};
    glm::vec3 sunColor{1.0f, 0.94f, 0.84f};
    float sunIntensity = 1.85f;
    glm::vec3 ambientColor{0.19f, 0.23f, 0.29f};
    glm::vec3 skyZenith{0.17f, 0.38f, 0.72f};
    glm::vec3 skyHorizon{0.56f, 0.68f, 0.84f};
    glm::vec3 fogColor{0.42f, 0.51f, 0.62f};
    float fogDensityScale = 1.0f;
    float cloudDensity = 0.42f;
    float haze = 0.12f;
};

[[nodiscard]] const char* WeatherPresetName(WeatherPreset preset);
[[nodiscard]] WeatherAtmosphere BuildWeatherAtmosphere(WeatherPreset preset);

struct GraphicsQualitySettings {
    GraphicsQualityPreset preset = GraphicsQualityPreset::High;
    float renderScale = 1.0f;
    uint32_t msaaSamples = 4;
    bool shadowsEnabled = true;
    uint32_t shadowResolution = 2048;
    bool aoEnabled = true;
    bool bloomEnabled = true;
    bool fogEnabled = true;
    float fogDensity = 0.011f;
    bool acesToneMapping = true;
    float lodBias = 0.0f;
    uint32_t maxDynamicLights = 8;

    static const char* PresetName(GraphicsQualityPreset p);
};

class GraphicsPresetCatalog {
public:
    bool LoadFromVfs(const std::string& path = "config/graphics_presets.json");
    [[nodiscard]] GraphicsQualitySettings GetPreset(GraphicsQualityPreset preset) const;

private:
    std::unordered_map<GraphicsQualityPreset, GraphicsQualitySettings> m_presets;
};

} // namespace engine::renderer
