#include "engine/core/Localization.hpp"
#include "engine/core/Log.hpp"
#include "engine/core/Vfs.hpp"

#include <nlohmann/json.hpp>

namespace engine::core {

std::string Localization::s_currentLang = "en";
std::vector<LanguageOption> Localization::s_languages = {
    {"en", "English"},
    {"es", "Espanol"},
    {"fr", "Francais"},
    {"de", "Deutsch"},
};
std::unordered_map<std::string, std::unordered_map<std::string, std::string>> Localization::s_tables;

bool Localization::LoadFromVfs(const std::string& path) {
    std::string text;
    if (!Vfs::ReadText(path, text)) {
        ENGINE_WARN("Localization: failed to read '{}', using fallback labels", path);
        return false;
    }

    try {
        const auto root = nlohmann::json::parse(text);
        if (root.contains("languages") && root["languages"].is_array()) {
            std::vector<LanguageOption> langs;
            for (const auto& item : root["languages"]) {
                LanguageOption opt;
                opt.code = item.value("code", std::string("en"));
                opt.name = item.value("name", opt.code);
                if (!opt.code.empty()) langs.push_back(std::move(opt));
            }
            if (!langs.empty()) s_languages = std::move(langs);
        }
        if (root.contains("strings") && root["strings"].is_object()) {
            s_tables.clear();
            for (auto it = root["strings"].begin(); it != root["strings"].end(); ++it) {
                if (!it.value().is_object()) continue;
                auto& tbl = s_tables[it.key()];
                for (auto kv = it.value().begin(); kv != it.value().end(); ++kv) {
                    if (kv.value().is_string()) {
                        tbl[kv.key()] = kv.value().get<std::string>();
                    }
                }
            }
        }
        ENGINE_INFO("Loaded Localization tables ({} languages)", s_tables.size());
        return !s_tables.empty();
    } catch (const std::exception& e) {
        ENGINE_ERROR("Localization parse error in '{}': {}", path, e.what());
        return false;
    }
}

bool Localization::SetLanguage(const std::string& code) {
    for (const auto& l : s_languages) {
        if (l.code == code) {
            s_currentLang = code;
            return true;
        }
    }
    if (s_tables.contains(code)) {
        s_currentLang = code;
        return true;
    }
    return false;
}

const std::string& Localization::CurrentLanguage() {
    return s_currentLang;
}

const std::vector<LanguageOption>& Localization::SupportedLanguages() {
    return s_languages;
}

const char* Localization::Tr(const char* key, const char* fallback) {
    if (!key) return fallback ? fallback : "";
    if (const auto langIt = s_tables.find(s_currentLang); langIt != s_tables.end()) {
        if (const auto it = langIt->second.find(key); it != langIt->second.end()) {
            return it->second.c_str();
        }
    }
    if (const auto enIt = s_tables.find("en"); enIt != s_tables.end()) {
        if (const auto it = enIt->second.find(key); it != enIt->second.end()) {
            return it->second.c_str();
        }
    }
    return fallback ? fallback : key;
}

} // namespace engine::core
