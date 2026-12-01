#include "engine/scene/ArenaCatalog.hpp"
#include "engine/core/Log.hpp"
#include "engine/core/Vfs.hpp"

#include <algorithm>
#include <nlohmann/json.hpp>

namespace engine::scene {

namespace {
glm::vec4 ReadVec4(const nlohmann::json& arr, const glm::vec4& fallback) {
    if (!arr.is_array() || arr.size() < 4) return fallback;
    return glm::vec4(
        arr[0].get<float>(),
        arr[1].get<float>(),
        arr[2].get<float>(),
        arr[3].get<float>());
}
} // namespace

bool ArenaCatalog::LoadFromVfs(const std::string& path) {
    m_arenas.clear();
    std::string text;
    if (!engine::core::Vfs::ReadText(path, text)) {
        ENGINE_WARN("ArenaCatalog: failed to read '{}', using built-in defaults", path);
        m_arenas = {
            {"training_compound", "maps/training_compound.json", "Training Compound", "Tactical Proving Grounds · Daylight",
             "Symmetrical concrete tactical proving grounds with clean sightlines.", 0, {0.24f, 0.90f, 0.71f, 1.0f}, 0, 1},
            {"urban_courtyard", "maps/urban_courtyard.json", "Urban Courtyard", "City Plaza · Golden Hour",
             "Sun-baked plaza flanked by twin masonry buildings and flank lanes.", 1, {0.96f, 0.65f, 0.25f, 1.0f}, 250, 1},
            {"cargo_depot", "maps/cargo_depot.json", "Cargo Depot", "Shipping Yard · Coastal Overcast",
             "Dense shipping container yard built for fast close-quarters flanking.", 2, {0.27f, 0.73f, 0.98f, 1.0f}, 600, 2},
            {"industrial_foundry", "maps/industrial_foundry.json", "Industrial Foundry", "Smelting Complex · Amber Dusk",
             "Heavy steel smelting facility with an elevated furnace core and catwalks.", 3, {0.98f, 0.27f, 0.33f, 1.0f}, 1100, 3},
            {"desert_outpost", "maps/desert_outpost.json", "Desert Outpost", "Arid Bastion · Harsh Noon",
             "Fortified dune outpost with long-range sniper perches and bunkers.", 4, {0.92f, 0.76f, 0.37f, 1.0f}, 1800, 3},
            {"arctic_outpost", "maps/arctic_outpost.json", "Arctic Research Station", "Polar Sector · Overcast Snow",
             "High-latitude research facility with elevated comms platform and insulated pods.", 2, {0.42f, 0.84f, 0.98f, 1.0f}, 2700, 4},
            {"metro_bunker", "maps/metro_bunker.json", "Metro Transit Bunker", "Subway Concourse · Tunnel Lights",
             "Underground rail station with boarding platforms, tracks, and mezzanine bridge.", 0, {0.36f, 0.78f, 0.98f, 1.0f}, 3800, 5},
            {"skyline_helipad", "maps/skyline_helipad.json", "Skyline Helipad", "Rooftop Penthouse · High Altitude",
             "Corporate helipad roof deck with penthouse catwalks and HVAC cover.", 1, {0.96f, 0.62f, 0.24f, 1.0f}, 5200, 6},
            {"bio_greenhouse", "maps/bio_greenhouse.json", "Botanical Conservatory", "Conservatory Biome · Overcast Flora",
             "Botanical lab dome with terraced beds, planters, and skywalk wings.", 4, {0.26f, 0.90f, 0.56f, 1.0f}, 7000, 7},
        };
        return false;
    }

    try {
        const auto j = nlohmann::json::parse(text);
        if (j.contains("arenas") && j["arenas"].is_array()) {
            for (const auto& item : j["arenas"]) {
                ArenaDefinition def;
                def.id = item.value("id", std::string("arena"));
                def.mapPath = item.value("mapPath", std::string("maps/training_compound.json"));
                def.name = item.value("name", def.id);
                def.environmentTag = item.value("environmentTag", std::string("Tactical Sector"));
                def.description = item.value("description", std::string(""));
                def.biomeIndex = item.value("biomeIndex", 0u);
                if (item.contains("accentColor")) {
                    def.accentColor = ReadVec4(item["accentColor"], def.accentColor);
                }
                def.requiredXp = item.value("requiredXp", uint64_t{0});
                def.requiredRank = item.value("requiredRank", 1u);
                m_arenas.push_back(std::move(def));
            }
        }
        ENGINE_INFO("Loaded ArenaCatalog ({} arenas)", m_arenas.size());
        return !m_arenas.empty();
    } catch (const std::exception& e) {
        ENGINE_ERROR("ArenaCatalog parse error in '{}': {}", path, e.what());
        return false;
    }
}

const ArenaDefinition* ArenaCatalog::FindByPath(const std::string& mapPath) const {
    for (const auto& a : m_arenas) {
        if (a.mapPath == mapPath) return &a;
    }
    return m_arenas.empty() ? nullptr : &m_arenas.front();
}

const ArenaDefinition* ArenaCatalog::FindById(const std::string& id) const {
    for (const auto& a : m_arenas) {
        if (a.id == id) return &a;
    }
    return nullptr;
}

const std::vector<WeatherOptionInfo>& ArenaCatalog::WeatherOptions() {
    static const std::vector<WeatherOptionInfo> kOptions = {
        {0, "daylight",  "Clear Daylight",   "DAY",   "Crisp midday visibility with balanced sunlight.",          {0.36f, 0.68f, 0.96f, 1.0f}},
        {1, "rain",      "Overcast Rain",    "RAIN",  "Stormy slate sky, reduced horizon sightlines, damp haze.", {0.42f, 0.56f, 0.72f, 1.0f}},
        {2, "sandstorm", "Desert Sandstorm", "DUST",  "Warm ochre particulate haze limiting long-range optics.", {0.88f, 0.68f, 0.34f, 1.0f}},
        {3, "night",     "Night Raid",       "NIGHT", "Low-light midnight op favoring flashlights & thermal.",   {0.24f, 0.30f, 0.48f, 1.0f}},
    };
    return kOptions;
}

const WeatherOptionInfo& ArenaCatalog::FindWeather(uint8_t index) {
    const auto& opts = WeatherOptions();
    const size_t clamped = std::min<size_t>(index, opts.size() - 1);
    return opts[clamped];
}

} // namespace engine::scene
