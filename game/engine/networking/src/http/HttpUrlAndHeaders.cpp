#include "http/HttpInternal.hpp"

#include <algorithm>
#include <cctype>
#include <sstream>

namespace engine::networking {

namespace detail {

std::string ToLowerAscii(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return s;
}

std::string TrimAscii(const std::string& s) {
    size_t start = 0;
    while (start < s.size() && (s[start] == ' ' || s[start] == '\t' || s[start] == '\r' || s[start] == '\n')) {
        ++start;
    }
    size_t end = s.size();
    while (end > start && (s[end - 1] == ' ' || s[end - 1] == '\t' || s[end - 1] == '\r' || s[end - 1] == '\n')) {
        --end;
    }
    return s.substr(start, end - start);
}

bool EqualsIgnoreCase(const std::string& a, const std::string& b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) {
        if (std::tolower(static_cast<unsigned char>(a[i])) !=
            std::tolower(static_cast<unsigned char>(b[i]))) {
            return false;
        }
    }
    return true;
}

bool HasHeader(const std::vector<std::pair<std::string, std::string>>& headers, const std::string& name) {
    for (const auto& [k, v] : headers) {
        (void)v;
        if (EqualsIgnoreCase(k, name)) return true;
    }
    return false;
}

void ParseRawHeaderBlock(const std::string& rawHeaders, std::vector<std::pair<std::string, std::string>>& outHeaders) {
    std::istringstream iss(rawHeaders);
    std::string line;
    while (std::getline(iss, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        const size_t colon = line.find(':');
        if (colon == std::string::npos || colon == 0) continue;
        std::string key = TrimAscii(line.substr(0, colon));
        std::string val = TrimAscii(line.substr(colon + 1));
        if (!key.empty()) {
            outHeaders.emplace_back(std::move(key), std::move(val));
        }
    }
}

} // namespace detail

using detail::EqualsIgnoreCase;
using detail::TrimAscii;
using detail::ToLowerAscii;

std::string HttpResponse::HeaderValue(const std::string& name) const {
    for (const auto& [k, v] : headers) {
        if (EqualsIgnoreCase(k, name)) {
            return v;
        }
    }
    return {};
}

ParsedUrl HttpClient::ParseUrl(const std::string& url) {
    ParsedUrl out;
    const std::string trimmed = TrimAscii(url);
    const size_t schemePos = trimmed.find("://");
    if (schemePos == std::string::npos || schemePos == 0) {
        return out;
    }

    out.scheme = ToLowerAscii(trimmed.substr(0, schemePos));
    if (out.scheme == "http") {
        out.isHttps = false;
        out.port = 80;
    } else if (out.scheme == "https") {
        out.isHttps = true;
        out.port = 443;
    } else {
        return out;
    }

    const size_t authStart = schemePos + 3;
    const size_t pathPos = trimmed.find_first_of("/?#", authStart);
    const std::string authority = (pathPos == std::string::npos)
        ? trimmed.substr(authStart)
        : trimmed.substr(authStart, pathPos - authStart);
    if (authority.empty()) {
        return out;
    }

    if (pathPos == std::string::npos) {
        out.path = "/";
    } else if (trimmed[pathPos] == '/') {
        out.path = trimmed.substr(pathPos);
    } else {
        out.path = "/" + trimmed.substr(pathPos);
    }

    if (authority.front() == '[') {
        const size_t closeBracket = authority.find(']');
        if (closeBracket == std::string::npos || closeBracket == 1) {
            return out;
        }
        out.host = authority.substr(1, closeBracket - 1);
        if (closeBracket + 1 < authority.size()) {
            if (authority[closeBracket + 1] != ':') return out;
            const std::string portStr = authority.substr(closeBracket + 2);
            const long p = std::strtol(portStr.c_str(), nullptr, 10);
            if (p <= 0 || p > 65535) return out;
            out.port = static_cast<uint16_t>(p);
        }
    } else {
        const size_t colon = authority.rfind(':');
        if (colon != std::string::npos) {
            out.host = authority.substr(0, colon);
            const std::string portStr = authority.substr(colon + 1);
            if (portStr.empty()) return out;
            char* endPtr = nullptr;
            const long p = std::strtol(portStr.c_str(), &endPtr, 10);
            if (*endPtr != '\0' || p <= 0 || p > 65535) return out;
            out.port = static_cast<uint16_t>(p);
        } else {
            out.host = authority;
        }
    }

    out.valid = !out.host.empty();
    return out;
}

std::string HttpClient::JoinUrl(const std::string& baseUrl, const std::string& path) {
    std::string base = TrimAscii(baseUrl);
    while (!base.empty() && base.back() == '/') {
        base.pop_back();
    }
    if (path.empty()) return base + "/";
    if (path.front() == '/') return base + path;
    return base + "/" + path;
}


} // namespace engine::networking
