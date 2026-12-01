#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace engine::audio {

inline constexpr uint32_t kVoiceSampleRate = 16000u;
inline constexpr size_t kVoiceFrameSamples = 320u; // 20 ms at 16 kHz mono
inline constexpr size_t kVoiceMaxEncodedBytes = 256u;

/// Lightweight stateless-per-frame IMA-ADPCM voice codec (16 kHz mono PCM16 <-> 4-bit ADPCM).
/// Embeds predictor state in each packet so UDP packet loss never causes decoder drift.
class VoiceCodec {
public:
    static bool EncodeAdpcmFrame(
        const int16_t* samples,
        size_t sampleCount,
        std::vector<uint8_t>& outEncoded);

    static bool DecodeAdpcmFrame(
        const uint8_t* encoded,
        size_t encodedSize,
        std::vector<int16_t>& outSamples);

    [[nodiscard]] static float ComputeRmsLevel(const int16_t* samples, size_t sampleCount);
};

} // namespace engine::audio
