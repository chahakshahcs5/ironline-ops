#pragma once

#include "engine/networking/HttpClient.hpp"

#include <string>
#include <utility>
#include <vector>

namespace engine::networking::detail {

std::string ToLowerAscii(std::string s);
std::string TrimAscii(const std::string& s);
bool EqualsIgnoreCase(const std::string& a, const std::string& b);
bool HasHeader(const std::vector<std::pair<std::string, std::string>>& headers, const std::string& name);
void ParseRawHeaderBlock(const std::string& rawHeaders, std::vector<std::pair<std::string, std::string>>& outHeaders);

#if defined(_WIN32)
HttpResponse ExecuteWinHttp(const HttpRequest& request, const ParsedUrl& parsed);
#elif !defined(__EMSCRIPTEN__)
HttpResponse ExecutePosixHttp(const HttpRequest& request, const ParsedUrl& parsed);
#endif

} // namespace engine::networking::detail
