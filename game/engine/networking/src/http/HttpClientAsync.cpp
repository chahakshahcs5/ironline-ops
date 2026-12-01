#include "http/HttpInternal.hpp"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <deque>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

#if defined(__EMSCRIPTEN__)
#include <emscripten/fetch.h>
#endif

namespace engine::networking {

using detail::HasHeader;
#if defined(_WIN32)
using detail::ExecuteWinHttp;
#elif !defined(__EMSCRIPTEN__)
using detail::ExecutePosixHttp;
#endif

struct AsyncJob {
    uint64_t id = 0;
    HttpRequest request;
    std::function<void(HttpResponse)> callback;
};

struct CompletedJob {
    uint64_t id = 0;
    std::function<void(HttpResponse)> callback;
    HttpResponse response;
};

struct HttpClient::Impl : public std::enable_shared_from_this<HttpClient::Impl> {
    std::atomic<uint64_t> nextId{1};
    mutable std::mutex mutex;
    bool destroyed = false;
    bool stopping = false;
    std::deque<CompletedJob> completed;
    std::atomic<size_t> inFlightCount{0};

#if !defined(__EMSCRIPTEN__)
    std::condition_variable cv;
    bool workerStarted = false;
    std::thread worker;
    std::deque<AsyncJob> pending;

    void EnsureWorkerStarted() {
        if (workerStarted || stopping || destroyed) return;
        workerStarted = true;
        worker = std::thread([this]() { WorkerLoop(); });
    }

    void WorkerLoop() {
        for (;;) {
            AsyncJob job;
            {
                std::unique_lock<std::mutex> lock(mutex);
                cv.wait(lock, [this]() { return stopping || !pending.empty(); });
                if (stopping && pending.empty()) {
                    return;
                }
                job = std::move(pending.front());
                pending.pop_front();
            }

            HttpResponse resp = ExecuteSync(job.request);
            {
                std::lock_guard<std::mutex> lock(mutex);
                if (!stopping) {
                    completed.push_back(CompletedJob{job.id, std::move(job.callback), std::move(resp)});
                }
            }
            inFlightCount.fetch_sub(1, std::memory_order_relaxed);
        }
    }
#endif

    static HttpResponse ExecuteSync(const HttpRequest& request) {
        const ParsedUrl parsed = HttpClient::ParseUrl(request.url);
        if (!parsed.valid) {
            HttpResponse err;
            err.error = "Invalid HTTP URL: " + request.url;
            return err;
        }
#if defined(_WIN32)
        return ExecuteWinHttp(request, parsed);
#elif defined(__EMSCRIPTEN__)
        (void)parsed;
        HttpResponse err;
        err.error = "Synchronous HTTP is unsupported in WebAssembly; use RequestAsync";
        return err;
#else
        return ExecutePosixHttp(request, parsed);
#endif
    }

#if defined(__EMSCRIPTEN__)
    struct EmscriptenFetchCtx {
        std::weak_ptr<Impl> impl;
        uint64_t id = 0;
        std::function<void(HttpResponse)> callback;
        std::string method;
        std::string body;
        std::vector<std::string> headerStorage;
        std::vector<const char*> headerPtrs;
    };

    static void CompleteEmscriptenFetch(emscripten_fetch_t* fetch, bool failed) {
        std::unique_ptr<EmscriptenFetchCtx> ctx(static_cast<EmscriptenFetchCtx*>(fetch->userData));
        HttpResponse res;
        res.statusCode = fetch->status;
        if (fetch->data && fetch->numBytes > 0) {
            res.body.assign(fetch->data, static_cast<size_t>(fetch->numBytes));
        }
        if (failed && res.statusCode == 0) {
            res.error = "Browser fetch request failed";
        }
        emscripten_fetch_close(fetch);

        if (auto impl = ctx->impl.lock()) {
            std::lock_guard<std::mutex> lock(impl->mutex);
            if (!impl->stopping && !impl->destroyed) {
                impl->completed.push_back(CompletedJob{ctx->id, std::move(ctx->callback), std::move(res)});
            }
            impl->inFlightCount.fetch_sub(1, std::memory_order_relaxed);
        }
    }

    static void OnEmscriptenFetchSuccess(emscripten_fetch_t* fetch) {
        CompleteEmscriptenFetch(fetch, false);
    }

    static void OnEmscriptenFetchError(emscripten_fetch_t* fetch) {
        CompleteEmscriptenFetch(fetch, true);
    }
#endif
};

HttpClient::HttpClient() : m_impl(std::make_shared<Impl>()) {}

HttpClient::~HttpClient() {
    {
        std::lock_guard<std::mutex> lock(m_impl->mutex);
        m_impl->destroyed = true;
    }
    Shutdown();
}

HttpResponse HttpClient::RequestSync(const HttpRequest& request) const {
    return Impl::ExecuteSync(request);
}

uint64_t HttpClient::RequestAsync(const HttpRequest& request, std::function<void(HttpResponse)> callback) {
    const uint64_t id = m_impl->nextId.fetch_add(1, std::memory_order_relaxed);
#if defined(__EMSCRIPTEN__)
    const ParsedUrl parsed = ParseUrl(request.url);
    if (!parsed.valid) {
        std::lock_guard<std::mutex> lock(m_impl->mutex);
        HttpResponse err;
        err.error = "Invalid HTTP URL: " + request.url;
        m_impl->completed.push_back(CompletedJob{id, std::move(callback), std::move(err)});
        return id;
    }

    auto ctx = std::make_unique<Impl::EmscriptenFetchCtx>();
    ctx->impl = m_impl;
    ctx->id = id;
    ctx->callback = std::move(callback);
    ctx->method = request.method.empty() ? "GET" : request.method;
    ctx->body = request.body;

    emscripten_fetch_attr_t attr;
    emscripten_fetch_attr_init(&attr);
    std::snprintf(attr.requestMethod, sizeof(attr.requestMethod), "%s", ctx->method.c_str());
    attr.attributes = EMSCRIPTEN_FETCH_LOAD_TO_MEMORY;
    attr.timeoutMSecs = request.timeoutMs;
    if (!ctx->body.empty()) {
        attr.requestData = ctx->body.data();
        attr.requestDataSize = ctx->body.size();
    }
    for (const auto& [k, v] : request.headers) {
        if (k.empty()) continue;
        ctx->headerStorage.push_back(k);
        ctx->headerStorage.push_back(v);
    }
    if (!ctx->headerStorage.empty()) {
        for (const auto& s : ctx->headerStorage) {
            ctx->headerPtrs.push_back(s.c_str());
        }
        ctx->headerPtrs.push_back(nullptr);
        attr.requestHeaders = ctx->headerPtrs.data();
    }
    attr.onsuccess = Impl::OnEmscriptenFetchSuccess;
    attr.onerror = Impl::OnEmscriptenFetchError;
    attr.userData = ctx.get();

    m_impl->inFlightCount.fetch_add(1, std::memory_order_relaxed);
    emscripten_fetch_t* handle = emscripten_fetch(&attr, request.url.c_str());
    if (!handle) {
        m_impl->inFlightCount.fetch_sub(1, std::memory_order_relaxed);
        std::lock_guard<std::mutex> lock(m_impl->mutex);
        HttpResponse err;
        err.error = "emscripten_fetch failed to start";
        m_impl->completed.push_back(CompletedJob{id, std::move(ctx->callback), std::move(err)});
        return id;
    }
    ctx.release();
    return id;
#else
    {
        std::lock_guard<std::mutex> lock(m_impl->mutex);
        if (m_impl->stopping || m_impl->destroyed) {
            return 0;
        }
        m_impl->EnsureWorkerStarted();
        m_impl->inFlightCount.fetch_add(1, std::memory_order_relaxed);
        m_impl->pending.push_back(AsyncJob{id, request, std::move(callback)});
    }
    m_impl->cv.notify_one();
    return id;
#endif
}

uint64_t HttpClient::GetAsync(
    const std::string& url,
    std::function<void(HttpResponse)> callback,
    const std::vector<std::pair<std::string, std::string>>& headers,
    uint32_t timeoutMs) {
    HttpRequest req;
    req.method = "GET";
    req.url = url;
    req.headers = headers;
    req.timeoutMs = timeoutMs;
    return RequestAsync(req, std::move(callback));
}

uint64_t HttpClient::PostJsonAsync(
    const std::string& url,
    const std::string& jsonBody,
    std::function<void(HttpResponse)> callback,
    const std::vector<std::pair<std::string, std::string>>& headers,
    uint32_t timeoutMs) {
    HttpRequest req;
    req.method = "POST";
    req.url = url;
    req.headers = headers;
    if (!HasHeader(req.headers, "Content-Type")) {
        req.headers.emplace_back("Content-Type", "application/json");
    }
    req.body = jsonBody;
    req.timeoutMs = timeoutMs;
    return RequestAsync(req, std::move(callback));
}

void HttpClient::PollCallbacks() {
    std::deque<CompletedJob> local;
    {
        std::lock_guard<std::mutex> lock(m_impl->mutex);
        local.swap(m_impl->completed);
    }
    for (auto& item : local) {
        if (item.callback) {
            item.callback(std::move(item.response));
        }
    }
}

void HttpClient::Shutdown() {
#if defined(__EMSCRIPTEN__)
    std::lock_guard<std::mutex> lock(m_impl->mutex);
    m_impl->completed.clear();
    m_impl->inFlightCount.store(0, std::memory_order_relaxed);
#else
    std::thread toJoin;
    {
        std::lock_guard<std::mutex> lock(m_impl->mutex);
        if (m_impl->stopping) {
            m_impl->completed.clear();
            return;
        }
        m_impl->stopping = true;
        m_impl->pending.clear();
        m_impl->completed.clear();
        if (m_impl->workerStarted && m_impl->worker.joinable()) {
            toJoin = std::move(m_impl->worker);
        }
    }
    m_impl->cv.notify_all();
    if (toJoin.joinable()) {
        toJoin.join();
    }
    {
        std::lock_guard<std::mutex> lock(m_impl->mutex);
        m_impl->stopping = false;
        m_impl->workerStarted = false;
        m_impl->inFlightCount.store(0, std::memory_order_relaxed);
    }
#endif
}

size_t HttpClient::PendingCount() const {
    return m_impl->inFlightCount.load(std::memory_order_relaxed);
}

} // namespace engine::networking
