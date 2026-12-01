#pragma once

#include <cstddef>
#include <cstdint>
#include <glm/glm.hpp>
#include <memory>
#include <string>
#include <vector>

namespace engine::audio {

enum class AudioBus : uint8_t {
    Effects = 0,
    Music = 1,
    Voice = 2,
    UI = 3
};

struct AudioVolumeSettings {
    float master = 0.85f;
    float effects = 0.90f;
    float music = 0.55f;
    float voice = 0.85f;
    float ui = 0.75f;
};

/// Cross-platform 3D positional audio engine backed by miniaudio.
/// Gracefully enters silent no-op mode if no audio output device is available.
class AudioEngine {
public:
    AudioEngine();
    ~AudioEngine();

    AudioEngine(const AudioEngine&) = delete;
    AudioEngine& operator=(const AudioEngine&) = delete;

    bool Init();
    void Shutdown();

    void SetVolumes(const AudioVolumeSettings& volumes);
    [[nodiscard]] const AudioVolumeSettings& Volumes() const { return m_volumes; }

    void SetListener(const glm::vec3& position, const glm::vec3& forward, const glm::vec3& up);
    void Prewarm(const std::string& relativeAssetPath);
    void Play2D(
        const std::string& relativeAssetPath,
        AudioBus bus = AudioBus::UI,
        float gain = 1.0f,
        float pitch = 1.0f,
        uint32_t delayMs = 0u);
    void Play3D(
        const std::string& relativeAssetPath,
        const glm::vec3& worldPos,
        AudioBus bus = AudioBus::Effects,
        float gain = 1.0f,
        float pitch = 1.0f,
        float lowPassHz = 0.0f,
        uint32_t delayMs = 0u,
        float maxDistance = 75.0f,
        float rolloff = 1.15f,
        float minDistance = 2.8f);
    void SetAmbientLoop(const std::string& relativeAssetPath, float gain = 0.25f);
    void StopAmbientLoop();

    // Real-time VOIP capture & spatialized/2D stream playback (16 kHz mono PCM16)
    bool InitVoiceCapture();
    void ShutdownVoiceCapture();
    [[nodiscard]] bool IsVoiceCaptureActive() const;
    size_t DrainCapturedVoiceSamples(std::vector<int16_t>& outSamples, size_t maxSamples = 4096);

    void PushVoiceFrame(
        uint32_t speakerId,
        const int16_t* samples,
        size_t sampleCount,
        bool spatial3D,
        const glm::vec3& worldPos,
        float gain = 1.0f);
    void UpdateVoicePlayback(float dtSec);

    [[nodiscard]] bool IsDeviceActive() const { return m_deviceActive; }

private:
    float EffectiveGain(AudioBus bus, float gain) const;

    struct Impl;
    std::unique_ptr<Impl> m_impl;
    AudioVolumeSettings m_volumes{};
    bool m_initialized = false;
    bool m_deviceActive = false;
};

} // namespace engine::audio
