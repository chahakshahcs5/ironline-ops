#include "http/HttpInternal.hpp"

#if defined(_WIN32)

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <winhttp.h>

namespace engine::networking::detail {

namespace {

std::wstring Utf8ToWide(const std::string& s) {
    if (s.empty()) return {};
    const int needed = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    if (needed <= 0) return {};
    std::wstring out(static_cast<size_t>(needed), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), out.data(), needed);
    return out;
}

std::string WideToUtf8(const std::wstring& w) {
    if (w.empty()) return {};
    const int needed = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    if (needed <= 0) return {};
    std::string out(static_cast<size_t>(needed), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), out.data(), needed, nullptr, nullptr);
    return out;
}

std::string FormatWinHttpError(const char* stage, DWORD err) {
    return std::string(stage) + " failed (WinHTTP error " + std::to_string(err) + ")";
}


} // namespace

HttpResponse ExecuteWinHttp(const HttpRequest& request, const ParsedUrl& parsed) {
    HttpResponse res;
    const bool isLoopback =
        EqualsIgnoreCase(parsed.host, "localhost") ||
        parsed.host == "127.0.0.1" ||
        parsed.host == "::1";
    const DWORD accessType = isLoopback ? WINHTTP_ACCESS_TYPE_NO_PROXY : WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY;

    HINTERNET hSession = WinHttpOpen(
        L"IronlineOps-HttpClient/1.0",
        accessType,
        WINHTTP_NO_PROXY_NAME,
        WINHTTP_NO_PROXY_BYPASS,
        0);
    if (!hSession && accessType != WINHTTP_ACCESS_TYPE_NO_PROXY) {
        hSession = WinHttpOpen(
            L"IronlineOps-HttpClient/1.0",
            WINHTTP_ACCESS_TYPE_NO_PROXY,
            WINHTTP_NO_PROXY_NAME,
            WINHTTP_NO_PROXY_BYPASS,
            0);
    }
    if (!hSession) {
        res.error = FormatWinHttpError("WinHttpOpen", GetLastError());
        return res;
    }

    const int timeout = static_cast<int>(std::max<uint32_t>(request.timeoutMs, 100u));
    WinHttpSetTimeouts(hSession, timeout, timeout, timeout, timeout);

    const std::wstring wHost = Utf8ToWide(parsed.host);
    HINTERNET hConnect = WinHttpConnect(hSession, wHost.c_str(), static_cast<INTERNET_PORT>(parsed.port), 0);
    if (!hConnect) {
        res.error = FormatWinHttpError("WinHttpConnect", GetLastError());
        WinHttpCloseHandle(hSession);
        return res;
    }

    const std::wstring wMethod = Utf8ToWide(request.method.empty() ? "GET" : request.method);
    const std::wstring wPath = Utf8ToWide(parsed.path.empty() ? "/" : parsed.path);
    const DWORD flags = parsed.isHttps ? WINHTTP_FLAG_SECURE : 0;
    HINTERNET hRequest = WinHttpOpenRequest(
        hConnect,
        wMethod.c_str(),
        wPath.c_str(),
        nullptr,
        WINHTTP_NO_REFERER,
        WINHTTP_DEFAULT_ACCEPT_TYPES,
        flags);
    if (!hRequest) {
        res.error = FormatWinHttpError("WinHttpOpenRequest", GetLastError());
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        return res;
    }

    std::string headerStr;
    for (const auto& [k, v] : request.headers) {
        if (k.empty()) continue;
        headerStr += k + ": " + v + "\r\n";
    }
    if (!headerStr.empty()) {
        const std::wstring wHeaders = Utf8ToWide(headerStr);
        WinHttpAddRequestHeaders(
            hRequest,
            wHeaders.c_str(),
            static_cast<DWORD>(wHeaders.size()),
            WINHTTP_ADDREQ_FLAG_ADD | WINHTTP_ADDREQ_FLAG_REPLACE);
    }

    const LPVOID bodyPtr = request.body.empty()
        ? WINHTTP_NO_REQUEST_DATA
        : const_cast<char*>(request.body.data());
    const DWORD bodyLen = static_cast<DWORD>(request.body.size());

    if (!WinHttpSendRequest(hRequest, WINHTTP_NO_ADDITIONAL_HEADERS, 0, bodyPtr, bodyLen, bodyLen, 0)) {
        res.error = FormatWinHttpError("WinHttpSendRequest", GetLastError());
        WinHttpCloseHandle(hRequest);
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        return res;
    }

    if (!WinHttpReceiveResponse(hRequest, nullptr)) {
        res.error = FormatWinHttpError("WinHttpReceiveResponse", GetLastError());
        WinHttpCloseHandle(hRequest);
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        return res;
    }

    DWORD statusCode = 0;
    DWORD statusSize = sizeof(statusCode);
    if (WinHttpQueryHeaders(
            hRequest,
            WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
            WINHTTP_HEADER_NAME_BY_INDEX,
            &statusCode,
            &statusSize,
            WINHTTP_NO_HEADER_INDEX)) {
        res.statusCode = static_cast<int>(statusCode);
    }

    DWORD rawHdrBytes = 0;
    WinHttpQueryHeaders(
        hRequest,
        WINHTTP_QUERY_RAW_HEADERS_CRLF,
        WINHTTP_HEADER_NAME_BY_INDEX,
        WINHTTP_NO_OUTPUT_BUFFER,
        &rawHdrBytes,
        WINHTTP_NO_HEADER_INDEX);
    if (GetLastError() == ERROR_INSUFFICIENT_BUFFER && rawHdrBytes >= sizeof(wchar_t)) {
        std::wstring rawW(rawHdrBytes / sizeof(wchar_t), L'\0');
        if (WinHttpQueryHeaders(
                hRequest,
                WINHTTP_QUERY_RAW_HEADERS_CRLF,
                WINHTTP_HEADER_NAME_BY_INDEX,
                rawW.data(),
                &rawHdrBytes,
                WINHTTP_NO_HEADER_INDEX)) {
            while (!rawW.empty() && rawW.back() == L'\0') rawW.pop_back();
            ParseRawHeaderBlock(WideToUtf8(rawW), res.headers);
        }
    }

    for (;;) {
        DWORD avail = 0;
        if (!WinHttpQueryDataAvailable(hRequest, &avail)) {
            res.error = FormatWinHttpError("WinHttpQueryDataAvailable", GetLastError());
            break;
        }
        if (avail == 0) {
            break;
        }
        std::string chunk(avail, '\0');
        DWORD readBytes = 0;
        if (!WinHttpReadData(hRequest, chunk.data(), avail, &readBytes)) {
            res.error = FormatWinHttpError("WinHttpReadData", GetLastError());
            break;
        }
        if (readBytes == 0) {
            break;
        }
        res.body.append(chunk.data(), readBytes);
    }

    WinHttpCloseHandle(hRequest);
    WinHttpCloseHandle(hConnect);
    WinHttpCloseHandle(hSession);
    return res;
}

} // namespace engine::networking::detail

#endif // defined(_WIN32)
