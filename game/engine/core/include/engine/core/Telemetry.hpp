#pragma once

#include <array>
#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

namespace engine::core {

struct FrameTelemetrySnapshot {
    float cpuFrameMs = 0.0f;
    float simStepMs = 0.0f;
    float renderSubmitMs = 0.0f;
    uint32_t activeEntities = 0;
    uint32_t netRttMs = 0;
    float smoothedFps = 0.0f;
};

enum class AuditSeverity : uint8_t {
    Info = 0,
    Warning = 1,
    Critical = 2
};

struct TelemetryEvent {
    uint64_t timestampMs = 0;
    uint32_t serverTick = 0;
    uint32_t peerId = 0;
    uint32_t actorId = 0;
    AuditSeverity severity = AuditSeverity::Info;
    std::string category;
    std::string detail;
};

/// Lightweight per-frame performance telemetry collector (no per-frame heap allocations).
class TelemetryTracker {
public:
    void RecordFrame(
        float cpuFrameMs,
        float simStepMs,
        float renderSubmitMs,
        uint32_t activeEntities,
        uint32_t netRttMs,
        float smoothedFps);

    [[nodiscard]] const FrameTelemetrySnapshot& Latest() const { return m_latest; }
    [[nodiscard]] float PeakCpuFrameMs() const { return m_peakCpuFrameMs; }
    [[nodiscard]] float ComputeP95CpuFrameMs() const;
    [[nodiscard]] float MinObservedFps() const { return m_minFps; }
    [[nodiscard]] uint32_t PeakNetRttMs() const { return m_peakNetRttMs; }
    [[nodiscard]] uint32_t PeakEntities() const { return m_peakEntities; }
    [[nodiscard]] uint64_t TotalFrames() const { return m_totalFrames; }

private:
    FrameTelemetrySnapshot m_latest{};
    std::array<float, 64> m_frameRing{};
    size_t m_ringCount = 0;
    size_t m_ringCursor = 0;
    float m_peakCpuFrameMs = 0.0f;
    float m_minFps = 0.0f;
    uint32_t m_peakNetRttMs = 0;
    uint32_t m_peakEntities = 0;
    uint64_t m_totalFrames = 0;
};

/// Production session telemetry, anti-cheat audit collector, and crash report serializer.
class TelemetryReporter {
public:
    static constexpr size_t kMaxEvents = 512;

    void SetSessionMetadata(
        const std::string& appName,
        const std::string& versionTag,
        const std::string& mapId = "",
        const std::string& modeId = "");

    void UpdateFrameMetrics(
        const FrameTelemetrySnapshot& latest,
        float peakCpuFrameMs,
        float p95CpuFrameMs,
        float minFps,
        uint32_t peakRttMs,
        uint64_t totalFrames);

    void RecordEvent(
        AuditSeverity severity,
        const std::string& category,
        const std::string& detail,
        uint32_t serverTick = 0,
        uint32_t peerId = 0,
        uint32_t actorId = 0);

    [[nodiscard]] size_t EventCount() const;
    [[nodiscard]] std::vector<TelemetryEvent> EventsSnapshot() const;
    [[nodiscard]] std::string BuildReportJson(const std::string& reason = "session_summary") const;
    bool FlushReportToFile(const std::string& filePath, const std::string& reason = "session_summary") const;

    static void InstallCrashHandler(const std::string& reportDirectory, TelemetryReporter* activeReporter = nullptr);
    static void UninstallCrashHandler();
    [[nodiscard]] static const char* SeverityName(AuditSeverity sev);

private:
    mutable std::mutex m_mutex;
    std::string m_appName = "IronlineOps";
    std::string m_versionTag = "0.1.0";
    std::string m_mapId;
    std::string m_modeId;
    FrameTelemetrySnapshot m_latest{};
    float m_peakCpuFrameMs = 0.0f;
    float m_p95CpuFrameMs = 0.0f;
    float m_minFps = 0.0f;
    uint32_t m_peakRttMs = 0;
    uint64_t m_totalFrames = 0;
    std::vector<TelemetryEvent> m_events;
};

} // namespace engine::core
