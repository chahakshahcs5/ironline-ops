#include "engine/renderer/GraphicsSettings.hpp"
#include "engine/core/Log.hpp"
#include "engine/core/Vfs.hpp"

#include <nlohmann/json.hpp>

namespace engine::renderer {

const char* GraphicsQualitySettings::PresetName(GraphicsQualityPreset p) {
    switch (p) {
    case GraphicsQualityPreset::Low:    return "Low";
    case GraphicsQualityPreset::Medium: return "Medium";
    case GraphicsQualityPreset::High:   return "High";
    case GraphicsQualityPreset::Ultra:  return "Ultra";
    default:                            return "High";
    }
}

const char* WeatherPresetName(WeatherPreset preset) {
    switch (preset) {
    case WeatherPreset::Daylight:        return "Daylight";
    case WeatherPreset::OvercastRain:    return "Overcast Rain";
    case WeatherPreset::DesertSandstorm: return "Desert Sandstorm";
    case WeatherPreset::NightRaid:       return "Night Raid";
    default:                             return "Daylight";
    }
}

WeatherAtmosphere BuildWeatherAtmosphere(WeatherPreset preset) {
    WeatherAtmosphere a;
    switch (preset) {
    case WeatherPreset::OvercastRain:
        a.sunDirectionToLight = glm::normalize(glm::vec3(0.32f, 0.84f, 0.44f));
        a.sunColor = glm::vec3(0.76f, 0.82f, 0.90f);
        a.sunIntensity = 1.05f;
        a.ambientColor = glm::vec3(0.24f, 0.29f, 0.36f);
        a.skyZenith = glm::vec3(0.24f, 0.30f, 0.38f);
        a.skyHorizon = glm::vec3(0.42f, 0.48f, 0.54f);
        a.fogColor = glm::vec3(0.36f, 0.42f, 0.48f);
        a.fogDensityScale = 1.85f;
        a.cloudDensity = 0.88f;
        a.haze = 0.55f;
        break;
    case WeatherPreset::DesertSandstorm:
        a.sunDirectionToLight = glm::normalize(glm::vec3(0.68f, 0.52f, 0.52f));
        a.sunColor = glm::vec3(1.0f, 0.84f, 0.62f);
        a.sunIntensity = 1.45f;
        a.ambientColor = glm::vec3(0.36f, 0.28f, 0.20f);
        a.skyZenith = glm::vec3(0.56f, 0.44f, 0.30f);
        a.skyHorizon = glm::vec3(0.78f, 0.62f, 0.44f);
        a.fogColor = glm::vec3(0.68f, 0.54f, 0.38f);
        a.fogDensityScale = 2.45f;
        a.cloudDensity = 0.35f;
        a.haze = 0.72f;
        break;
    case WeatherPreset::NightRaid:
        a.sunDirectionToLight = glm::normalize(glm::vec3(-0.35f, 0.78f, 0.52f));
        a.sunColor = glm::vec3(0.54f, 0.66f, 0.92f);
        a.sunIntensity = 0.62f;
        a.ambientColor = glm::vec3(0.11f, 0.14f, 0.22f);
        a.skyZenith = glm::vec3(0.04f, 0.06f, 0.14f);
        a.skyHorizon = glm::vec3(0.12f, 0.16f, 0.28f);
        a.fogColor = glm::vec3(0.08f, 0.10f, 0.18f);
        a.fogDensityScale = 1.35f;
        a.cloudDensity = 0.25f;
        a.haze = 0.25f;
        break;
    case WeatherPreset::Daylight:
    default:
        break;
    }
    return a;
}

bool GraphicsPresetCatalog::LoadFromVfs(const std::string& path) {
    std::string text;
    if (!engine::core::Vfs::ReadText(path, text)) {
        ENGINE_WARN("GraphicsPresetCatalog: failed to read '{}', using built-in defaults", path);
        return false;
    }

    try {
        const auto root = nlohmann::json::parse(text);
        if (!root.contains("presets") || !root["presets"].is_object()) {
            return false;
        }
        const auto& presetsObj = root["presets"];
        const std::pair<const char*, GraphicsQualityPreset> keys[] = {
            {"Low", GraphicsQualityPreset::Low},
            {"Medium", GraphicsQualityPreset::Medium},
            {"High", GraphicsQualityPreset::High},
            {"Ultra", GraphicsQualityPreset::Ultra}
        };
        m_presets.clear();
        for (const auto& [name, enumVal] : keys) {
            if (!presetsObj.contains(name)) continue;
            const auto& p = presetsObj[name];
            GraphicsQualitySettings s;
            s.preset = enumVal;
            s.renderScale = p.value("renderScale", s.renderScale);
            s.msaaSamples = p.value("msaaSamples", s.msaaSamples);
            s.shadowsEnabled = p.value("shadowsEnabled", s.shadowsEnabled);
            s.shadowResolution = p.value("shadowResolution", s.shadowResolution);
            s.aoEnabled = p.value("aoEnabled", s.aoEnabled);
            s.bloomEnabled = p.value("bloomEnabled", s.bloomEnabled);
            s.fogEnabled = p.value("fogEnabled", s.fogEnabled);
            s.fogDensity = p.value("fogDensity", s.fogDensity);
            s.acesToneMapping = p.value("acesToneMapping", s.acesToneMapping);
            s.lodBias = p.value("lodBias", s.lodBias);
            s.maxDynamicLights = p.value("maxDynamicLights", s.maxDynamicLights);
            m_presets[enumVal] = s;
        }
        return !m_presets.empty();
    } catch (const std::exception& e) {
        ENGINE_ERROR("GraphicsPresetCatalog parse error: {}", e.what());
        return false;
    }
}

GraphicsQualitySettings GraphicsPresetCatalog::GetPreset(GraphicsQualityPreset preset) const {
    const auto it = m_presets.find(preset);
    if (it != m_presets.end()) {
        return it->second;
    }
    GraphicsQualitySettings fallback;
    fallback.preset = preset;
    if (preset == GraphicsQualityPreset::Low) {
        fallback.renderScale = 0.65f;
        fallback.msaaSamples = 0;
        fallback.fogEnabled = false;
        fallback.acesToneMapping = false;
    }
    return fallback;
}

} // namespace engine::renderer
