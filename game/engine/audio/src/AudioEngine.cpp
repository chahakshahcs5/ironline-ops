#define MINIAUDIO_IMPLEMENTATION
#include <miniaudio.h>

#include "engine/audio/AudioEngine.hpp"
#include "engine/audio/VoiceCodec.hpp"
#include "engine/core/Log.hpp"
#include "engine/core/Vfs.hpp"

#include <algorithm>
#include <atomic>
#include <cstring>
#include <deque>
#include <memory>
#include <unordered_map>
#include <vector>

namespace engine::audio {

struct ActiveSound {
    ma_sound sound{};
    bool initialized = false;
    ma_uint64 startTimeMs = 0;
    ~ActiveSound() {
        if (initialized) {
            ma_sound_uninit(&sound);
        }
    }
};

struct VoicePlaybackStream {
    ma_data_source_base ds{};
    ma_pcm_rb rb{};
    ma_sound sound{};
    bool dsInit = false;
    bool rbInit = false;
    bool soundInit = false;
    std::atomic<bool> primed{false};
    float idleSec = 0.0f;
    float baseGain = 1.0f;
    bool spatial3D = false;
    glm::vec3 worldPos{0.0f};

    ~VoicePlaybackStream() {
        if (soundInit) {
            ma_sound_uninit(&sound);
        }
        if (dsInit) {
            ma_data_source_uninit(&ds);
        }
        if (rbInit) {
            ma_pcm_rb_uninit(&rb);
        }
    }
};

namespace {
ma_result OnVoiceStreamRead(
    ma_data_source* pDataSource,
    void* pFramesOut,
    ma_uint64 frameCount,
    ma_uint64* pFramesRead) {
    auto* stream = reinterpret_cast<VoicePlaybackStream*>(pDataSource);
    auto* dst = static_cast<int16_t*>(pFramesOut);
    if (dst && frameCount > 0) {
        std::memset(dst, 0, static_cast<size_t>(frameCount) * sizeof(int16_t));
    }
    if (!stream || !stream->rbInit || frameCount == 0) {
        if (pFramesRead) *pFramesRead = frameCount;
        return MA_SUCCESS;
    }

    if (!stream->primed.load(std::memory_order_acquire)) {
        if (ma_pcm_rb_available_read(&stream->rb) < static_cast<ma_uint32>(kVoiceFrameSamples * 2u)) {
            if (pFramesRead) *pFramesRead = frameCount;
            return MA_SUCCESS;
        }
        stream->primed.store(true, std::memory_order_release);
    }

    ma_uint64 copied = 0;
    while (copied < frameCount) {
        ma_uint32 chunk = static_cast<ma_uint32>(frameCount - copied);
        void* pSrc = nullptr;
        if (ma_pcm_rb_acquire_read(&stream->rb, &chunk, &pSrc) != MA_SUCCESS || chunk == 0) {
            break;
        }
        std::memcpy(dst + copied, pSrc, static_cast<size_t>(chunk) * sizeof(int16_t));
        ma_pcm_rb_commit_read(&stream->rb, chunk);
        copied += chunk;
    }

    if (copied == 0) {
        stream->primed.store(false, std::memory_order_release);
    }
    if (pFramesRead) {
        *pFramesRead = frameCount;
    }
    return MA_SUCCESS;
}

ma_result OnVoiceStreamSeek(ma_data_source* /*pDataSource*/, ma_uint64 /*frameIndex*/) {
    return MA_NOT_IMPLEMENTED;
}

ma_result OnVoiceStreamGetDataFormat(
    ma_data_source* /*pDataSource*/,
    ma_format* pFormat,
    ma_uint32* pChannels,
    ma_uint32* pSampleRate,
    ma_channel* pChannelMap,
    size_t channelMapCap) {
    if (pFormat) *pFormat = ma_format_s16;
    if (pChannels) *pChannels = 1;
    if (pSampleRate) *pSampleRate = kVoiceSampleRate;
    if (pChannelMap && channelMapCap > 0) {
        ma_channel_map_init_standard(ma_standard_channel_map_default, pChannelMap, channelMapCap, 1);
    }
    return MA_SUCCESS;
}

ma_result OnVoiceStreamGetCursor(ma_data_source* /*pDataSource*/, ma_uint64* pCursor) {
    if (pCursor) *pCursor = 0;
    return MA_SUCCESS;
}

ma_result OnVoiceStreamGetLength(ma_data_source* /*pDataSource*/, ma_uint64* pLength) {
    if (pLength) *pLength = 0;
    return MA_SUCCESS;
}

const ma_data_source_vtable kVoiceDataSourceVtable = {
    OnVoiceStreamRead,
    OnVoiceStreamSeek,
    OnVoiceStreamGetDataFormat,
    OnVoiceStreamGetCursor,
    OnVoiceStreamGetLength,
    nullptr,
    0
};
} // namespace

struct AudioEngine::Impl {
    struct LpfBus {
        ma_lpf_node node{};
        bool initialized = false;
    };

    ma_engine engine{};
    std::deque<std::unique_ptr<ActiveSound>> pool;
    std::unordered_map<std::string, std::unique_ptr<ActiveSound>> prototypes;
    std::unordered_map<std::string, std::vector<uint8_t>> encodedBuffers;
    std::unique_ptr<ActiveSound> ambientLoop;
    std::string ambientPath;
    float ambientBaseGain = 0.25f;

    LpfBus lpfOccluded;
    LpfBus lpfFarAir;
    LpfBus lpfMidAir;

    ma_device captureDevice{};
    ma_pcm_rb captureRb{};
    bool captureRbInit = false;
    bool captureDeviceInit = false;
    std::unordered_map<uint32_t, std::unique_ptr<VoicePlaybackStream>> voiceStreams;

    bool InitLpfBus(LpfBus& bus, double cutoffHz, ma_uint32 order) {
        if (bus.initialized) {
            return true;
        }
        ma_node_graph* graph = ma_engine_get_node_graph(&engine);
        ma_node* endpoint = ma_engine_get_endpoint(&engine);
        if (!graph || !endpoint) {
            return false;
        }
        const ma_uint32 ch = std::max(1u, ma_engine_get_channels(&engine));
        const ma_uint32 sr = std::max(8000u, ma_engine_get_sample_rate(&engine));
        const ma_lpf_node_config cfg = ma_lpf_node_config_init(ch, sr, cutoffHz, order);
        if (ma_lpf_node_init(graph, &cfg, nullptr, &bus.node) != MA_SUCCESS) {
            return false;
        }
        if (ma_node_attach_output_bus(&bus.node, 0, endpoint, 0) != MA_SUCCESS) {
            ma_lpf_node_uninit(&bus.node, nullptr);
            return false;
        }
        bus.initialized = true;
        return true;
    }

    void UninitLpfBuses() {
        for (LpfBus* bus : {&lpfOccluded, &lpfFarAir, &lpfMidAir}) {
            if (bus->initialized) {
                ma_lpf_node_uninit(&bus->node, nullptr);
                bus->initialized = false;
            }
        }
    }

    ma_node* SelectLpfNode(float lowPassHz) {
        if (lowPassHz <= 0.0f || lowPassHz >= 12000.0f) {
            return nullptr;
        }
        if (lowPassHz <= 1250.0f && lpfOccluded.initialized) {
            return &lpfOccluded.node;
        }
        if (lowPassHz <= 2600.0f && lpfFarAir.initialized) {
            return &lpfFarAir.node;
        }
        if (lpfMidAir.initialized) {
            return &lpfMidAir.node;
        }
        return nullptr;
    }

    void PrunePool() {
        const ma_uint64 nowMs = ma_engine_get_time_in_milliseconds(&engine);
        for (auto it = pool.begin(); it != pool.end();) {
            const ActiveSound& s = **it;
            const bool pastGrace = (nowMs >= s.startTimeMs + 60ULL);
            const bool finished = (ma_sound_at_end(&s.sound) == MA_TRUE) ||
                (pastGrace && ma_sound_is_playing(&s.sound) == MA_FALSE);
            if (finished) {
                it = pool.erase(it);
            } else {
                ++it;
            }
        }
        while (pool.size() >= 96u) {
            pool.pop_front();
        }
    }

    void FinalizeAndPlay(
        std::unique_ptr<ActiveSound> snd,
        float effectiveGain,
        float pitch,
        uint32_t delayMs) {
        ma_sound_set_volume(&snd->sound, effectiveGain);
        ma_sound_set_pitch(&snd->sound, std::clamp(pitch, 0.45f, 2.0f));
        const ma_uint64 nowMs = ma_engine_get_time_in_milliseconds(&engine);
        snd->startTimeMs = nowMs + static_cast<ma_uint64>(delayMs);
        if (delayMs > 0u) {
            ma_sound_set_start_time_in_milliseconds(&snd->sound, snd->startTimeMs);
        }
        ma_sound_start(&snd->sound);
        pool.push_back(std::move(snd));
    }

    bool InitSoundFromAssetPath(const std::string& fullPath, ma_sound* dst) {
        if (ma_sound_init_from_file(&engine, fullPath.c_str(), MA_SOUND_FLAG_DECODE, nullptr, nullptr, dst) == MA_SUCCESS) {
            return true;
        }
        // Fallback via Vfs::ReadBinary (required for Android APK assets inside compressed/packed APK)
        if (encodedBuffers.find(fullPath) == encodedBuffers.end()) {
            std::vector<uint8_t> bytes;
            if (!engine::core::Vfs::ReadBinary(fullPath, bytes) || bytes.empty()) {
                return false;
            }
            ma_resource_manager* rm = ma_engine_get_resource_manager(&engine);
            if (!rm) {
                return false;
            }
            auto [it, inserted] = encodedBuffers.emplace(fullPath, std::move(bytes));
            (void)inserted;
            if (ma_resource_manager_register_encoded_data(rm, fullPath.c_str(), it->second.data(), it->second.size()) != MA_SUCCESS) {
                encodedBuffers.erase(it);
                return false;
            }
        }
        return ma_sound_init_from_file(&engine, fullPath.c_str(), MA_SOUND_FLAG_DECODE, nullptr, nullptr, dst) == MA_SUCCESS;
    }

    ma_sound* GetOrLoadPrototype(const std::string& fullPath) {
        if (const auto it = prototypes.find(fullPath); it != prototypes.end()) {
            return it->second->initialized ? &it->second->sound : nullptr;
        }
        auto proto = std::make_unique<ActiveSound>();
        if (InitSoundFromAssetPath(fullPath, &proto->sound)) {
            proto->initialized = true;
            ma_sound* ptr = &proto->sound;
            prototypes.emplace(fullPath, std::move(proto));
            return ptr;
        }
        return nullptr;
    }

    bool SpawnFromPath(const std::string& fullPath, std::unique_ptr<ActiveSound>& out) {
        out = std::make_unique<ActiveSound>();
        if (ma_sound* proto = GetOrLoadPrototype(fullPath)) {
            if (ma_sound_init_copy(&engine, proto, 0, nullptr, &out->sound) == MA_SUCCESS) {
                out->initialized = true;
                return true;
            }
        }
        if (InitSoundFromAssetPath(fullPath, &out->sound)) {
            out->initialized = true;
            return true;
        }
        return false;
    }
};

AudioEngine::AudioEngine() : m_impl(std::make_unique<Impl>()) {}

AudioEngine::~AudioEngine() {
    Shutdown();
}

bool AudioEngine::Init() {
    if (m_initialized) {
        return true;
    }

    ma_engine_config cfg = ma_engine_config_init();
    cfg.listenerCount = 1;
    const ma_result res = ma_engine_init(&cfg, &m_impl->engine);
    m_initialized = true;

    if (res != MA_SUCCESS) {
        ENGINE_WARN("AudioEngine: ma_engine_init returned {} (running in silent mode)", static_cast<int>(res));
        m_deviceActive = false;
        return false;
    }

    m_deviceActive = true;
    ma_engine_set_volume(&m_impl->engine, m_volumes.master);
    (void)m_impl->InitLpfBus(m_impl->lpfOccluded, 820.0, 2u);
    (void)m_impl->InitLpfBus(m_impl->lpfFarAir, 1750.0, 2u);
    (void)m_impl->InitLpfBus(m_impl->lpfMidAir, 3600.0, 1u);
    ENGINE_INFO("miniaudio 3D AudioEngine initialized");
    return true;
}

void AudioEngine::Shutdown() {
    ShutdownVoiceCapture();
    if (!m_initialized) {
        return;
    }
    m_impl->voiceStreams.clear();
    m_impl->pool.clear();
    m_impl->ambientLoop.reset();
    m_impl->ambientPath.clear();
    m_impl->prototypes.clear();
    m_impl->UninitLpfBuses();
    if (m_deviceActive) {
        ma_engine_uninit(&m_impl->engine);
        m_deviceActive = false;
    }
    m_impl->encodedBuffers.clear();
    m_initialized = false;
}

void AudioEngine::SetVolumes(const AudioVolumeSettings& volumes) {
    m_volumes = volumes;
    m_volumes.master = std::clamp(m_volumes.master, 0.0f, 1.0f);
    m_volumes.effects = std::clamp(m_volumes.effects, 0.0f, 1.0f);
    m_volumes.music = std::clamp(m_volumes.music, 0.0f, 1.0f);
    m_volumes.voice = std::clamp(m_volumes.voice, 0.0f, 1.0f);
    m_volumes.ui = std::clamp(m_volumes.ui, 0.0f, 1.0f);

    if (m_deviceActive) {
        ma_engine_set_volume(&m_impl->engine, m_volumes.master);
        if (m_impl->ambientLoop && m_impl->ambientLoop->initialized) {
            ma_sound_set_volume(&m_impl->ambientLoop->sound, EffectiveGain(AudioBus::Music, m_impl->ambientBaseGain));
        }
        for (auto& [id, stream] : m_impl->voiceStreams) {
            (void)id;
            if (stream && stream->soundInit) {
                ma_sound_set_volume(&stream->sound, EffectiveGain(AudioBus::Voice, stream->baseGain));
            }
        }
    }
}

float AudioEngine::EffectiveGain(AudioBus bus, float gain) const {
    float busVol = 1.0f;
    switch (bus) {
    case AudioBus::Effects: busVol = m_volumes.effects; break;
    case AudioBus::Music:   busVol = m_volumes.music; break;
    case AudioBus::Voice:   busVol = m_volumes.voice; break;
    case AudioBus::UI:      busVol = m_volumes.ui; break;
    }
    return std::clamp(busVol * gain, 0.0f, 2.0f);
}

void AudioEngine::Prewarm(const std::string& relativeAssetPath) {
    if (!m_deviceActive || !m_impl) {
        return;
    }
    const std::string fullPath = engine::core::Vfs::Resolve(relativeAssetPath);
    (void)m_impl->GetOrLoadPrototype(fullPath);
}

void AudioEngine::SetListener(const glm::vec3& position, const glm::vec3& forward, const glm::vec3& up) {
    if (!m_deviceActive) {
        return;
    }
    ma_engine_listener_set_position(&m_impl->engine, 0, position.x, position.y, position.z);
    ma_engine_listener_set_direction(&m_impl->engine, 0, forward.x, forward.y, forward.z);
    ma_engine_listener_set_world_up(&m_impl->engine, 0, up.x, up.y, up.z);
}

void AudioEngine::Play2D(
    const std::string& relativeAssetPath,
    AudioBus bus,
    float gain,
    float pitch,
    uint32_t delayMs) {
    if (!m_deviceActive) {
        return;
    }
    const std::string fullPath = engine::core::Vfs::Resolve(relativeAssetPath);
    m_impl->PrunePool();

    std::unique_ptr<ActiveSound> snd;
    if (m_impl->SpawnFromPath(fullPath, snd)) {
        ma_sound_set_spatialization_enabled(&snd->sound, MA_FALSE);
        m_impl->FinalizeAndPlay(std::move(snd), EffectiveGain(bus, gain), pitch, delayMs);
    }
}

void AudioEngine::Play3D(
    const std::string& relativeAssetPath,
    const glm::vec3& worldPos,
    AudioBus bus,
    float gain,
    float pitch,
    float lowPassHz,
    uint32_t delayMs,
    float maxDistance,
    float rolloff,
    float minDistance) {
    if (!m_deviceActive) {
        return;
    }
    const std::string fullPath = engine::core::Vfs::Resolve(relativeAssetPath);
    m_impl->PrunePool();

    std::unique_ptr<ActiveSound> snd;
    if (m_impl->SpawnFromPath(fullPath, snd)) {
        if (ma_node* lpf = m_impl->SelectLpfNode(lowPassHz)) {
            (void)ma_node_attach_output_bus(&snd->sound, 0, lpf, 0);
        }
        ma_sound_set_spatialization_enabled(&snd->sound, MA_TRUE);
        ma_sound_set_attenuation_model(&snd->sound, ma_attenuation_model_inverse);
        ma_sound_set_rolloff(&snd->sound, std::clamp(rolloff, 0.2f, 4.0f));
        ma_sound_set_position(&snd->sound, worldPos.x, worldPos.y, worldPos.z);
        ma_sound_set_min_distance(&snd->sound, std::clamp(minDistance, 1.0f, 30.0f));
        ma_sound_set_max_distance(&snd->sound, std::clamp(maxDistance, 8.0f, 300.0f));
        m_impl->FinalizeAndPlay(std::move(snd), EffectiveGain(bus, gain), pitch, delayMs);
    }
}

void AudioEngine::SetAmbientLoop(const std::string& relativeAssetPath, float gain) {
    if (!m_deviceActive) {
        return;
    }
    const std::string fullPath = engine::core::Vfs::Resolve(relativeAssetPath);
    m_impl->ambientBaseGain = std::clamp(gain, 0.0f, 1.0f);
    if (m_impl->ambientLoop && m_impl->ambientLoop->initialized && m_impl->ambientPath == fullPath) {
        ma_sound_set_volume(&m_impl->ambientLoop->sound, EffectiveGain(AudioBus::Music, m_impl->ambientBaseGain));
        return;
    }
    std::unique_ptr<ActiveSound> snd;
    if (m_impl->SpawnFromPath(fullPath, snd)) {
        ma_sound_set_spatialization_enabled(&snd->sound, MA_FALSE);
        ma_sound_set_looping(&snd->sound, MA_TRUE);
        ma_sound_set_volume(&snd->sound, EffectiveGain(AudioBus::Music, m_impl->ambientBaseGain));
        ma_sound_start(&snd->sound);
        m_impl->ambientLoop = std::move(snd);
        m_impl->ambientPath = fullPath;
    }
}

void AudioEngine::StopAmbientLoop() {
    if (m_impl) {
        m_impl->ambientLoop.reset();
        m_impl->ambientPath.clear();
    }
}

namespace {
void OnVoiceCaptureCallback(ma_device* pDevice, void* /*pOutput*/, const void* pInput, ma_uint32 frameCount) {
    if (!pDevice || !pInput || frameCount == 0) {
        return;
    }
    auto* rb = static_cast<ma_pcm_rb*>(pDevice->pUserData);
    if (!rb) {
        return;
    }
    const auto* src = static_cast<const int16_t*>(pInput);
    ma_uint32 remaining = frameCount;
    ma_uint32 offset = 0;
    while (remaining > 0) {
        ma_uint32 toWrite = remaining;
        void* pDst = nullptr;
        if (ma_pcm_rb_acquire_write(rb, &toWrite, &pDst) != MA_SUCCESS || toWrite == 0) {
            break;
        }
        std::memcpy(pDst, src + offset, static_cast<size_t>(toWrite) * sizeof(int16_t));
        ma_pcm_rb_commit_write(rb, toWrite);
        offset += toWrite;
        remaining -= toWrite;
    }
}
} // namespace

bool AudioEngine::InitVoiceCapture() {
    if (!m_impl) {
        return false;
    }
    if (m_impl->captureDeviceInit) {
        return true;
    }
    if (ma_pcm_rb_init(ma_format_s16, 1, kVoiceSampleRate, nullptr, nullptr, &m_impl->captureRb) != MA_SUCCESS) {
        return false;
    }
    m_impl->captureRbInit = true;

    ma_device_config cfg = ma_device_config_init(ma_device_type_capture);
    cfg.capture.format = ma_format_s16;
    cfg.capture.channels = 1;
    cfg.sampleRate = kVoiceSampleRate;
    cfg.periodSizeInMilliseconds = 20;
    cfg.dataCallback = OnVoiceCaptureCallback;
    cfg.pUserData = &m_impl->captureRb;

    if (ma_device_init(nullptr, &cfg, &m_impl->captureDevice) != MA_SUCCESS) {
        ma_pcm_rb_uninit(&m_impl->captureRb);
        m_impl->captureRbInit = false;
        ENGINE_INFO("AudioEngine: no voice capture device available (mic inactive)");
        return false;
    }
    if (ma_device_start(&m_impl->captureDevice) != MA_SUCCESS) {
        ma_device_uninit(&m_impl->captureDevice);
        ma_pcm_rb_uninit(&m_impl->captureRb);
        m_impl->captureRbInit = false;
        return false;
    }
    m_impl->captureDeviceInit = true;
    ENGINE_INFO("AudioEngine: 16 kHz mono VOIP microphone capture initialized");
    return true;
}

void AudioEngine::ShutdownVoiceCapture() {
    if (!m_impl) {
        return;
    }
    if (m_impl->captureDeviceInit) {
        ma_device_uninit(&m_impl->captureDevice);
        m_impl->captureDeviceInit = false;
    }
    if (m_impl->captureRbInit) {
        ma_pcm_rb_uninit(&m_impl->captureRb);
        m_impl->captureRbInit = false;
    }
}

bool AudioEngine::IsVoiceCaptureActive() const {
    return m_impl && m_impl->captureDeviceInit;
}

size_t AudioEngine::DrainCapturedVoiceSamples(std::vector<int16_t>& outSamples, size_t maxSamples) {
    outSamples.clear();
    if (!m_impl || !m_impl->captureDeviceInit || !m_impl->captureRbInit || maxSamples == 0) {
        return 0;
    }
    while (outSamples.size() < maxSamples) {
        ma_uint32 avail = static_cast<ma_uint32>(maxSamples - outSamples.size());
        void* pSrc = nullptr;
        if (ma_pcm_rb_acquire_read(&m_impl->captureRb, &avail, &pSrc) != MA_SUCCESS || avail == 0) {
            break;
        }
        const auto* ptr = static_cast<const int16_t*>(pSrc);
        outSamples.insert(outSamples.end(), ptr, ptr + avail);
        ma_pcm_rb_commit_read(&m_impl->captureRb, avail);
    }
    return outSamples.size();
}

void AudioEngine::PushVoiceFrame(
    uint32_t speakerId,
    const int16_t* samples,
    size_t sampleCount,
    bool spatial3D,
    const glm::vec3& worldPos,
    float gain) {
    if (!m_deviceActive || !m_impl || !samples || sampleCount == 0) {
        return;
    }

    auto& slot = m_impl->voiceStreams[speakerId];
    if (!slot) {
        auto stream = std::make_unique<VoicePlaybackStream>();
        if (ma_pcm_rb_init(ma_format_s16, 1, kVoiceSampleRate, nullptr, nullptr, &stream->rb) != MA_SUCCESS) {
            return;
        }
        stream->rbInit = true;

        ma_data_source_config dsCfg = ma_data_source_config_init();
        dsCfg.vtable = &kVoiceDataSourceVtable;
        if (ma_data_source_init(&dsCfg, &stream->ds) != MA_SUCCESS) {
            return;
        }
        stream->dsInit = true;

        if (ma_sound_init_from_data_source(&m_impl->engine, &stream->ds, 0, nullptr, &stream->sound) != MA_SUCCESS) {
            return;
        }
        stream->soundInit = true;
        ma_sound_set_attenuation_model(&stream->sound, ma_attenuation_model_inverse);
        ma_sound_set_rolloff(&stream->sound, 1.15f);
        ma_sound_set_min_distance(&stream->sound, 4.0f);
        ma_sound_set_max_distance(&stream->sound, 34.0f);
        ma_sound_start(&stream->sound);
        slot = std::move(stream);
    }

    slot->idleSec = 0.0f;
    slot->baseGain = std::clamp(gain, 0.0f, 2.0f);
    slot->spatial3D = spatial3D;
    slot->worldPos = worldPos;
    ma_sound_set_spatialization_enabled(&slot->sound, spatial3D ? MA_TRUE : MA_FALSE);
    if (spatial3D) {
        ma_sound_set_position(&slot->sound, worldPos.x, worldPos.y, worldPos.z);
    }
    ma_sound_set_volume(&slot->sound, EffectiveGain(AudioBus::Voice, slot->baseGain));

    ma_uint32 remaining = static_cast<ma_uint32>(sampleCount);
    size_t offset = 0;
    while (remaining > 0) {
        ma_uint32 toWrite = remaining;
        void* pDst = nullptr;
        if (ma_pcm_rb_acquire_write(&slot->rb, &toWrite, &pDst) != MA_SUCCESS || toWrite == 0) {
            break;
        }
        std::memcpy(pDst, samples + offset, static_cast<size_t>(toWrite) * sizeof(int16_t));
        ma_pcm_rb_commit_write(&slot->rb, toWrite);
        offset += toWrite;
        remaining -= toWrite;
    }
}

void AudioEngine::UpdateVoicePlayback(float dtSec) {
    if (!m_impl) {
        return;
    }
    for (auto it = m_impl->voiceStreams.begin(); it != m_impl->voiceStreams.end();) {
        it->second->idleSec += dtSec;
        if (it->second->idleSec > 3.5f) {
            it = m_impl->voiceStreams.erase(it);
        } else {
            ++it;
        }
    }
}

} // namespace engine::audio
