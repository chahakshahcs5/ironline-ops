#pragma once

#include <string>
#include <unordered_map>
#include <vector>

namespace engine::core {

struct LanguageOption {
    std::string code;
    std::string name;
};

/// Lightweight data-driven localization database loaded from VFS JSON (`config/localization.json`).
class Localization {
public:
    static bool LoadFromVfs(const std::string& path = "config/localization.json");
    static bool SetLanguage(const std::string& code);
    [[nodiscard]] static const std::string& CurrentLanguage();
    [[nodiscard]] static const std::vector<LanguageOption>& SupportedLanguages();
    [[nodiscard]] static const char* Tr(const char* key, const char* fallback = nullptr);

private:
    static std::string s_currentLang;
    static std::vector<LanguageOption> s_languages;
    static std::unordered_map<std::string, std::unordered_map<std::string, std::string>> s_tables;
};

} // namespace engine::core
