#include "http/HttpInternal.hpp"

#if !defined(_WIN32) && !defined(__EMSCRIPTEN__)

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <netdb.h>
#include <poll.h>
#include <sstream>
#include <sys/socket.h>
#include <sys/types.h>
#include <unistd.h>
#if defined(GAME_HAS_CURL)
#include <curl/curl.h>
#endif

namespace engine::networking::detail {

namespace {

#if defined(GAME_HAS_CURL)
size_t CurlWriteCallback(char* ptr, size_t size, size_t nmemb, void* userdata) {
    const size_t total = size * nmemb;
    static_cast<std::string*>(userdata)->append(ptr, total);
    return total;
}

size_t CurlHeaderCallback(char* buffer, size_t size, size_t nitems, void* userdata) {
    const size_t total = size * nitems;
    std::string line(buffer, total);
    const size_t colon = line.find(':');
    if (colon != std::string::npos && colon > 0) {
        auto* headers = static_cast<std::vector<std::pair<std::string, std::string>>*>(userdata);
        std::string key = TrimAscii(line.substr(0, colon));
        std::string val = TrimAscii(line.substr(colon + 1));
        if (!key.empty()) headers->emplace_back(std::move(key), std::move(val));
    }
    return total;
}

HttpResponse ExecuteCurl(const HttpRequest& request) {
    HttpResponse res;
    static std::once_flag s_curlInitFlag;
    std::call_once(s_curlInitFlag, []() { curl_global_init(CURL_GLOBAL_DEFAULT); });

    CURL* curl = curl_easy_init();
    if (!curl) {
        res.error = "curl_easy_init failed";
        return res;
    }

    curl_easy_setopt(curl, CURLOPT_URL, request.url.c_str());
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT_MS, static_cast<long>(std::max<uint32_t>(request.timeoutMs, 100u)));
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT_MS, static_cast<long>(std::max<uint32_t>(request.timeoutMs, 100u)));
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, CurlWriteCallback);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &res.body);
    curl_easy_setopt(curl, CURLOPT_HEADERFUNCTION, CurlHeaderCallback);
    curl_easy_setopt(curl, CURLOPT_HEADERDATA, &res.headers);

    const std::string method = request.method.empty() ? "GET" : request.method;
    if (method == "POST") {
        curl_easy_setopt(curl, CURLOPT_POST, 1L);
        curl_easy_setopt(curl, CURLOPT_POSTFIELDS, request.body.data());
        curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE_LARGE, static_cast<curl_off_t>(request.body.size()));
    } else if (method != "GET") {
        curl_easy_setopt(curl, CURLOPT_CUSTOMREQUEST, method.c_str());
        if (!request.body.empty()) {
            curl_easy_setopt(curl, CURLOPT_POSTFIELDS, request.body.data());
            curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE_LARGE, static_cast<curl_off_t>(request.body.size()));
        }
    }

    struct curl_slist* headerList = nullptr;
    for (const auto& [k, v] : request.headers) {
        if (k.empty()) continue;
        const std::string line = k + ": " + v;
        headerList = curl_slist_append(headerList, line.c_str());
    }
    if (headerList) {
        curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headerList);
    }

    const CURLcode code = curl_easy_perform(curl);
    if (code != CURLE_OK) {
        res.error = curl_easy_strerror(code);
    } else {
        long httpCode = 0;
        curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &httpCode);
        res.statusCode = static_cast<int>(httpCode);
    }

    if (headerList) curl_slist_free_all(headerList);
    curl_easy_cleanup(curl);
    return res;
}
#endif

bool DecodeChunkedBody(const std::string& raw, std::string& outBody) {
    outBody.clear();
    size_t pos = 0;
    while (pos < raw.size()) {
        const size_t lineEnd = raw.find("\r\n", pos);
        if (lineEnd == std::string::npos) return false;
        std::string sizeToken = raw.substr(pos, lineEnd - pos);
        const size_t semi = sizeToken.find(';');
        if (semi != std::string::npos) sizeToken.resize(semi);
        sizeToken = TrimAscii(sizeToken);
        if (sizeToken.empty()) return false;

        char* endPtr = nullptr;
        const unsigned long chunkSize = std::strtoul(sizeToken.c_str(), &endPtr, 16);
        if (endPtr == sizeToken.c_str()) return false;

        pos = lineEnd + 2;
        if (chunkSize == 0) {
            return true;
        }
        if (pos + chunkSize + 2 > raw.size()) return false;
        outBody.append(raw, pos, chunkSize);
        pos += chunkSize;
        if (raw[pos] != '\r' || raw[pos + 1] != '\n') return false;
        pos += 2;
    }
    return false;
}

int RemainingMs(std::chrono::steady_clock::time_point deadline) {
    const auto now = std::chrono::steady_clock::now();
    if (now >= deadline) return 0;
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - now).count();
    return static_cast<int>(std::max<long long>(1, ms));
}


} // namespace

HttpResponse ExecutePosixHttp(const HttpRequest& request, const ParsedUrl& parsed) {
    HttpResponse res;
    if (parsed.isHttps) {
#if defined(GAME_HAS_CURL)
        return ExecuteCurl(request);
#else
        res.error = "HTTPS requires libcurl on POSIX targets";
        return res;
#endif
    }

    const auto deadline = std::chrono::steady_clock::now() +
        std::chrono::milliseconds(std::max<uint32_t>(request.timeoutMs, 100u));

    struct addrinfo hints{};
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;

    struct addrinfo* addrs = nullptr;
    const std::string portStr = std::to_string(parsed.port);
    const int gai = getaddrinfo(parsed.host.c_str(), portStr.c_str(), &hints, &addrs);
    if (gai != 0 || !addrs) {
        res.error = std::string("getaddrinfo failed: ") + gai_strerror(gai);
        return res;
    }

    int sock = -1;
    for (struct addrinfo* p = addrs; p != nullptr; p = p->ai_next) {
        const int s = socket(p->ai_family, p->ai_socktype, p->ai_protocol);
        if (s < 0) continue;

        const int flags = fcntl(s, F_GETFL, 0);
        if (flags >= 0) {
            fcntl(s, F_SETFL, flags | O_NONBLOCK);
        }

        const int rc = connect(s, p->ai_addr, p->ai_addrlen);
        if (rc == 0) {
            sock = s;
            break;
        }
        if (errno == EINPROGRESS) {
            struct pollfd pfd{};
            pfd.fd = s;
            pfd.events = POLLOUT;
            const int rem = RemainingMs(deadline);
            if (rem > 0 && poll(&pfd, 1, rem) > 0 && (pfd.revents & POLLOUT) != 0) {
                int soErr = 0;
                socklen_t errLen = sizeof(soErr);
                if (getsockopt(s, SOL_SOCKET, SO_ERROR, &soErr, &errLen) == 0 && soErr == 0) {
                    sock = s;
                    break;
                }
            }
        }
        close(s);
    }
    freeaddrinfo(addrs);

    if (sock < 0) {
        res.error = "Failed to connect to " + parsed.host + ":" + portStr;
        return res;
    }

    const std::string method = request.method.empty() ? "GET" : request.method;
    std::ostringstream reqStream;
    reqStream << method << " " << (parsed.path.empty() ? "/" : parsed.path) << " HTTP/1.1\r\n";
    if (!HasHeader(request.headers, "Host")) {
        const bool defaultPort = (parsed.port == 80 && !parsed.isHttps) || (parsed.port == 443 && parsed.isHttps);
        reqStream << "Host: " << parsed.host;
        if (!defaultPort) reqStream << ":" << parsed.port;
        reqStream << "\r\n";
    }
    if (!HasHeader(request.headers, "Connection")) {
        reqStream << "Connection: close\r\n";
    }
    if (!request.body.empty() && !HasHeader(request.headers, "Content-Length")) {
        reqStream << "Content-Length: " << request.body.size() << "\r\n";
    }
    for (const auto& [k, v] : request.headers) {
        if (!k.empty()) {
            reqStream << k << ": " << v << "\r\n";
        }
    }
    reqStream << "\r\n";
    std::string wire = reqStream.str();
    wire.append(request.body);

    size_t sentTotal = 0;
    while (sentTotal < wire.size()) {
        struct pollfd pfd{};
        pfd.fd = sock;
        pfd.events = POLLOUT;
        const int rem = RemainingMs(deadline);
        if (rem <= 0 || poll(&pfd, 1, rem) <= 0) {
            res.error = "Timed out sending HTTP request";
            close(sock);
            return res;
        }
        const ssize_t n = send(sock, wire.data() + sentTotal, wire.size() - sentTotal, 0);
        if (n < 0) {
            if (errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK) continue;
            res.error = "Socket send failed";
            close(sock);
            return res;
        }
        sentTotal += static_cast<size_t>(n);
    }

    std::string rawResp;
    size_t headerEndPos = std::string::npos;
    bool hasContentLength = false;
    size_t contentLength = 0;
    bool isChunked = false;
    char buf[4096];

    for (;;) {
        if (headerEndPos != std::string::npos) {
            const size_t bodyStart = headerEndPos + 4;
            if (hasContentLength && rawResp.size() - bodyStart >= contentLength) {
                break;
            }
            if (isChunked && rawResp.find("0\r\n\r\n", bodyStart) != std::string::npos) {
                break;
            }
        }

        struct pollfd pfd{};
        pfd.fd = sock;
        pfd.events = POLLIN;
        const int rem = RemainingMs(deadline);
        if (rem <= 0) {
            res.error = "Timed out waiting for HTTP response";
            close(sock);
            return res;
        }
        const int pr = poll(&pfd, 1, rem);
        if (pr <= 0) {
            res.error = "Timed out waiting for HTTP response";
            close(sock);
            return res;
        }

        const ssize_t n = recv(sock, buf, sizeof(buf), 0);
        if (n < 0) {
            if (errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK) continue;
            res.error = "Socket recv failed";
            close(sock);
            return res;
        }
        if (n == 0) {
            break;
        }
        rawResp.append(buf, static_cast<size_t>(n));

        if (headerEndPos == std::string::npos) {
            headerEndPos = rawResp.find("\r\n\r\n");
            if (headerEndPos != std::string::npos) {
                const std::string hdrBlock = rawResp.substr(0, headerEndPos);
                const size_t firstCrLf = hdrBlock.find("\r\n");
                const std::string statusLine = (firstCrLf == std::string::npos)
                    ? hdrBlock
                    : hdrBlock.substr(0, firstCrLf);
                const size_t sp1 = statusLine.find(' ');
                if (sp1 != std::string::npos) {
                    res.statusCode = std::atoi(statusLine.c_str() + sp1 + 1);
                }
                if (firstCrLf != std::string::npos) {
                    ParseRawHeaderBlock(hdrBlock.substr(firstCrLf + 2), res.headers);
                }
                const std::string cl = res.HeaderValue("Content-Length");
                if (!cl.empty()) {
                    hasContentLength = true;
                    contentLength = static_cast<size_t>(std::strtoull(cl.c_str(), nullptr, 10));
                }
                const std::string te = ToLowerAscii(res.HeaderValue("Transfer-Encoding"));
                if (te.find("chunked") != std::string::npos) {
                    isChunked = true;
                }
            }
        }
    }
    close(sock);

    if (headerEndPos == std::string::npos || res.statusCode <= 0) {
        res.error = "Invalid HTTP response";
        return res;
    }

    const std::string rawBody = rawResp.substr(headerEndPos + 4);
    if (isChunked) {
        if (!DecodeChunkedBody(rawBody, res.body)) {
            res.error = "Malformed chunked HTTP body";
        }
    } else if (hasContentLength) {
        res.body = rawBody.substr(0, std::min(contentLength, rawBody.size()));
    } else {
        res.body = rawBody;
    }
    return res;
}

} // namespace engine::networking::detail

#endif // !defined(_WIN32) && !defined(__EMSCRIPTEN__)
