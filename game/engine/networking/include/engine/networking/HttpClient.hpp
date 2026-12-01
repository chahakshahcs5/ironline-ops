#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace engine::networking {

struct ParsedUrl {
    bool valid = false;
    bool isHttps = false;
    std::string scheme;
    std::string host;
    uint16_t port = 80;
    std::string path = "/";
};

struct HttpRequest {
    std::string method = "GET";
    std::string url;
    std::vector<std::pair<std::string, std::string>> headers;
    std::string body;
    uint32_t timeoutMs = 5000;
};

struct HttpResponse {
    int statusCode = 0;
    std::vector<std::pair<std::string, std::string>> headers;
    std::string body;
    std::string error;

    [[nodiscard]] bool Ok() const {
        return error.empty() && statusCode >= 200 && statusCode < 300;
    }

    [[nodiscard]] std::string HeaderValue(const std::string& name) const;
};

/// Cross-platform HTTP/HTTPS client:
/// - Windows: WinHTTP (HTTP + HTTPS via OS TLS)
/// - Linux / macOS / Android: POSIX HTTP/1.1 sockets (+ optional libcurl for HTTPS)
/// - WebAssembly (Emscripten): browser Fetch API via emscripten_fetch
/// Async requests run off the render/sim thread and dispatch callbacks on PollCallbacks().
class HttpClient {
public:
    HttpClient();
    ~HttpClient();

    HttpClient(const HttpClient&) = delete;
    HttpClient& operator=(const HttpClient&) = delete;
    HttpClient(HttpClient&&) = delete;
    HttpClient& operator=(HttpClient&&) = delete;

    [[nodiscard]] static ParsedUrl ParseUrl(const std::string& url);
    [[nodiscard]] static std::string JoinUrl(const std::string& baseUrl, const std::string& path);

    [[nodiscard]] HttpResponse RequestSync(const HttpRequest& request) const;

    uint64_t RequestAsync(const HttpRequest& request, std::function<void(HttpResponse)> callback);
    uint64_t GetAsync(
        const std::string& url,
        std::function<void(HttpResponse)> callback,
        const std::vector<std::pair<std::string, std::string>>& headers = {},
        uint32_t timeoutMs = 5000);
    uint64_t PostJsonAsync(
        const std::string& url,
        const std::string& jsonBody,
        std::function<void(HttpResponse)> callback,
        const std::vector<std::pair<std::string, std::string>>& headers = {},
        uint32_t timeoutMs = 5000);

    /// Invokes completed async callbacks on the caller thread.
    void PollCallbacks();

    /// Stops any worker thread and clears pending/queued callbacks cleanly.
    void Shutdown();

    [[nodiscard]] size_t PendingCount() const;

private:
    struct Impl;
    std::shared_ptr<Impl> m_impl;
};

} // namespace engine::networking
