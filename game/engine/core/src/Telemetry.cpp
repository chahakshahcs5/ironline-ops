#include "engine/core/Telemetry.hpp"

#include <algorithm>
#include <chrono>
#include <csignal>
#include <exception>
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>

namespace engine::core {

namespace {
TelemetryReporter* g_crashReporter = nullptr;
std::string g_crashReportDir;
bool g_crashHandlersInstalled = false;

uint64_t NowEpochMs() {
    return static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count());
}

void WriteCrashSignalReport(const char* signalLabel) {
    if (g_crashReportDir.empty()) return;
    std::error_code ec;
    std::filesystem::create_directories(g_crashReportDir, ec);
    const std::string outPath = (std::filesystem::path(g_crashReportDir) / "crash_report_latest.json").string();
    if (g_crashReporter) {
        g_crashReporter->FlushReportToFile(outPath, signalLabel);
    } else {
        nlohmann::json j;
        j["reason"] = signalLabel;
        j["timestampMs"] = NowEpochMs();
        std::ofstream ofs(outPath);
        if (ofs.is_open()) {
            ofs << j.dump(2) << '\n';
        }
    }
}

void OnFatalSignal(int sig) {
    const char* name = "SIGNAL";
    switch (sig) {
    case SIGABRT: name = "SIGABRT"; break;
    case SIGFPE:  name = "SIGFPE"; break;
    case SIGILL:  name = "SIGILL"; break;
    case SIGSEGV: name = "SIGSEGV"; break;
    default: break;
    }
    WriteCrashSignalReport(name);
    std::signal(sig, SIG_DFL);
    std::raise(sig);
}

void OnTerminate() {
    WriteCrashSignalReport("std::terminate");
    std::abort();
}
} // namespace

void TelemetryTracker::RecordFrame(
    float cpuFrameMs,
    float simStepMs,
    float renderSubmitMs,
    uint32_t activeEntities,
    uint32_t netRttMs,
    float smoothedFps) {
    m_latest.cpuFrameMs = m_latest.cpuFrameMs * 0.9f + cpuFrameMs * 0.1f;
    m_latest.simStepMs = m_latest.simStepMs * 0.9f + simStepMs * 0.1f;
    m_latest.renderSubmitMs = m_latest.renderSubmitMs * 0.9f + renderSubmitMs * 0.1f;
    m_latest.activeEntities = activeEntities;
    m_latest.netRttMs = netRttMs;
    m_latest.smoothedFps = smoothedFps;

    m_frameRing[m_ringCursor] = cpuFrameMs;
    m_ringCursor = (m_ringCursor + 1u) % m_frameRing.size();
    m_ringCount = std::min(m_frameRing.size(), m_ringCount + 1u);

    m_peakCpuFrameMs = std::max(m_peakCpuFrameMs, cpuFrameMs);
    if (smoothedFps > 0.0f) {
        m_minFps = (m_minFps <= 0.0f) ? smoothedFps : std::min(m_minFps, smoothedFps);
    }
    m_peakNetRttMs = std::max(m_peakNetRttMs, netRttMs);
    m_peakEntities = std::max(m_peakEntities, activeEntities);
    ++m_totalFrames;
}

float TelemetryTracker::ComputeP95CpuFrameMs() const {
    if (m_ringCount == 0u) return 0.0f;
    std::array<float, 64> sorted{};
    std::copy_n(m_frameRing.begin(), m_ringCount, sorted.begin());
    std::sort(sorted.begin(), sorted.begin() + static_cast<std::ptrdiff_t>(m_ringCount));
    const size_t idx = std::min(m_ringCount - 1u, (m_ringCount * 95u) / 100u);
    return sorted[idx];
}

void TelemetryReporter::SetSessionMetadata(
    const std::string& appName,
    const std::string& versionTag,
    const std::string& mapId,
    const std::string& modeId) {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_appName = appName;
    m_versionTag = versionTag;
    m_mapId = mapId;
    m_modeId = modeId;
}

void TelemetryReporter::UpdateFrameMetrics(
    const FrameTelemetrySnapshot& latest,
    float peakCpuFrameMs,
    float p95CpuFrameMs,
    float minFps,
    uint32_t peakRttMs,
    uint64_t totalFrames) {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_latest = latest;
    m_peakCpuFrameMs = peakCpuFrameMs;
    m_p95CpuFrameMs = p95CpuFrameMs;
    m_minFps = minFps;
    m_peakRttMs = peakRttMs;
    m_totalFrames = totalFrames;
}

void TelemetryReporter::RecordEvent(
    AuditSeverity severity,
    const std::string& category,
    const std::string& detail,
    uint32_t serverTick,
    uint32_t peerId,
    uint32_t actorId) {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (m_events.size() >= kMaxEvents) {
        m_events.erase(m_events.begin());
    }
    m_events.push_back(TelemetryEvent{
        NowEpochMs(),
        serverTick,
        peerId,
        actorId,
        severity,
        category,
        detail
    });
}

size_t TelemetryReporter::EventCount() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_events.size();
}

std::vector<TelemetryEvent> TelemetryReporter::EventsSnapshot() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_events;
}

const char* TelemetryReporter::SeverityName(AuditSeverity sev) {
    switch (sev) {
    case AuditSeverity::Info:     return "info";
    case AuditSeverity::Warning:  return "warning";
    case AuditSeverity::Critical: return "critical";
    default:                      return "info";
    }
}

std::string TelemetryReporter::BuildReportJson(const std::string& reason) const {
    std::lock_guard<std::mutex> lock(m_mutex);
    nlohmann::json root;
    root["app"] = m_appName;
    root["version"] = m_versionTag;
    root["reason"] = reason;
    root["timestampMs"] = NowEpochMs();
    root["mapId"] = m_mapId;
    root["modeId"] = m_modeId;
    root["frameTelemetry"] = {
        {"avgCpuFrameMs", m_latest.cpuFrameMs},
        {"avgSimStepMs", m_latest.simStepMs},
        {"avgRenderSubmitMs", m_latest.renderSubmitMs},
        {"p95CpuFrameMs", m_p95CpuFrameMs},
        {"peakCpuFrameMs", m_peakCpuFrameMs},
        {"smoothedFps", m_latest.smoothedFps},
        {"minObservedFps", m_minFps},
        {"peakNetRttMs", m_peakRttMs},
        {"activeEntities", m_latest.activeEntities},
        {"totalFrames", m_totalFrames}
    };
    nlohmann::json evArr = nlohmann::json::array();
    for (const auto& ev : m_events) {
        evArr.push_back({
            {"timestampMs", ev.timestampMs},
            {"serverTick", ev.serverTick},
            {"peerId", ev.peerId},
            {"actorId", ev.actorId},
            {"severity", SeverityName(ev.severity)},
            {"category", ev.category},
            {"detail", ev.detail}
        });
    }
    root["events"] = std::move(evArr);
    return root.dump(2);
}

bool TelemetryReporter::FlushReportToFile(const std::string& filePath, const std::string& reason) const {
    try {
        const std::filesystem::path p(filePath);
        if (p.has_parent_path()) {
            std::filesystem::create_directories(p.parent_path());
        }
        std::ofstream ofs(p);
        if (!ofs.is_open()) {
            return false;
        }
        ofs << BuildReportJson(reason) << '\n';
        return ofs.good();
    } catch (...) {
        return false;
    }
}

void TelemetryReporter::InstallCrashHandler(const std::string& reportDirectory, TelemetryReporter* activeReporter) {
    g_crashReportDir = reportDirectory;
    g_crashReporter = activeReporter;
    if (!g_crashHandlersInstalled) {
        std::signal(SIGABRT, OnFatalSignal);
        std::signal(SIGFPE, OnFatalSignal);
        std::signal(SIGILL, OnFatalSignal);
        std::signal(SIGSEGV, OnFatalSignal);
        std::set_terminate(OnTerminate);
        g_crashHandlersInstalled = true;
    }
}

void TelemetryReporter::UninstallCrashHandler() {
    g_crashReporter = nullptr;
    if (g_crashHandlersInstalled) {
        std::signal(SIGABRT, SIG_DFL);
        std::signal(SIGFPE, SIG_DFL);
        std::signal(SIGILL, SIG_DFL);
        std::signal(SIGSEGV, SIG_DFL);
        std::set_terminate(nullptr);
        g_crashHandlersInstalled = false;
    }
}

} // namespace engine::core
