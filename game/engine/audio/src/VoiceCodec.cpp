#include "engine/audio/VoiceCodec.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace engine::audio {

namespace {
constexpr std::array<int, 16> kIndexTable = {
    -1, -1, -1, -1, 2, 4, 6, 8,
    -1, -1, -1, -1, 2, 4, 6, 8
};

constexpr std::array<int, 89> kStepSizeTable = {
    7, 8, 9, 10, 11, 12, 13, 14, 16, 17,
    19, 21, 23, 25, 28, 31, 34, 37, 41, 45,
    50, 55, 60, 66, 73, 80, 88, 97, 107, 118,
    130, 143, 157, 173, 190, 209, 230, 253, 279, 307,
    337, 371, 408, 449, 494, 544, 598, 658, 724, 796,
    876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066,
    2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358,
    5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899,
    15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767
};

uint8_t EncodeNibble(int sample, int& predictor, int& stepIndex) {
    int diff = sample - predictor;
    uint8_t nibble = 0;
    if (diff < 0) {
        nibble = 8u;
        diff = -diff;
    }

    const int step = kStepSizeTable[static_cast<size_t>(stepIndex)];
    int delta = step >> 3;
    if (diff >= step) {
        nibble |= 4u;
        diff -= step;
        delta += step;
    }
    if (diff >= (step >> 1)) {
        nibble |= 2u;
        diff -= (step >> 1);
        delta += (step >> 1);
    }
    if (diff >= (step >> 2)) {
        nibble |= 1u;
        delta += (step >> 2);
    }

    if (nibble & 8u) {
        predictor -= delta;
    } else {
        predictor += delta;
    }
    predictor = std::clamp(predictor, -32768, 32767);
    stepIndex = std::clamp(stepIndex + kIndexTable[nibble], 0, 88);
    return nibble & 0x0Fu;
}

int16_t DecodeNibble(uint8_t nibble, int& predictor, int& stepIndex) {
    const int step = kStepSizeTable[static_cast<size_t>(stepIndex)];
    int delta = step >> 3;
    if (nibble & 4u) delta += step;
    if (nibble & 2u) delta += (step >> 1);
    if (nibble & 1u) delta += (step >> 2);

    if (nibble & 8u) {
        predictor -= delta;
    } else {
        predictor += delta;
    }
    predictor = std::clamp(predictor, -32768, 32767);
    stepIndex = std::clamp(stepIndex + kIndexTable[nibble & 0x0Fu], 0, 88);
    return static_cast<int16_t>(predictor);
}
} // namespace

bool VoiceCodec::EncodeAdpcmFrame(
    const int16_t* samples,
    size_t sampleCount,
    std::vector<uint8_t>& outEncoded) {
    outEncoded.clear();
    if (!samples || sampleCount == 0 || sampleCount > 960u) {
        return false;
    }

    const size_t adpcmSamples = sampleCount - 1u;
    const size_t payloadBytes = (adpcmSamples + 1u) / 2u;
    if (5u + payloadBytes > kVoiceMaxEncodedBytes && sampleCount > kVoiceFrameSamples) {
        return false;
    }

    int predictor = static_cast<int>(samples[0]);
    int stepIndex = 0;

    outEncoded.reserve(5u + payloadBytes);
    const uint16_t predU16 = static_cast<uint16_t>(samples[0]);
    const uint16_t countU16 = static_cast<uint16_t>(sampleCount);
    outEncoded.push_back(static_cast<uint8_t>(predU16 & 0xFFu));
    outEncoded.push_back(static_cast<uint8_t>((predU16 >> 8u) & 0xFFu));
    outEncoded.push_back(static_cast<uint8_t>(stepIndex));
    outEncoded.push_back(static_cast<uint8_t>(countU16 & 0xFFu));
    outEncoded.push_back(static_cast<uint8_t>((countU16 >> 8u) & 0xFFu));

    for (size_t i = 1; i < sampleCount; i += 2) {
        const uint8_t low = EncodeNibble(samples[i], predictor, stepIndex);
        const uint8_t high = (i + 1u < sampleCount)
            ? EncodeNibble(samples[i + 1u], predictor, stepIndex)
            : 0u;
        outEncoded.push_back(static_cast<uint8_t>((low & 0x0Fu) | ((high & 0x0Fu) << 4u)));
    }
    return true;
}

bool VoiceCodec::DecodeAdpcmFrame(
    const uint8_t* encoded,
    size_t encodedSize,
    std::vector<int16_t>& outSamples) {
    outSamples.clear();
    if (!encoded || encodedSize < 5u) {
        return false;
    }

    const int16_t initPred = static_cast<int16_t>(
        static_cast<uint16_t>(encoded[0]) | (static_cast<uint16_t>(encoded[1]) << 8u));
    int stepIndex = std::clamp(static_cast<int>(encoded[2]), 0, 88);
    const uint16_t sampleCount = static_cast<uint16_t>(
        static_cast<uint16_t>(encoded[3]) | (static_cast<uint16_t>(encoded[4]) << 8u));

    if (sampleCount == 0u || sampleCount > 960u) {
        return false;
    }
    const size_t adpcmSamples = static_cast<size_t>(sampleCount) - 1u;
    const size_t neededPayload = (adpcmSamples + 1u) / 2u;
    if (encodedSize < 5u + neededPayload) {
        return false;
    }

    int predictor = static_cast<int>(initPred);
    outSamples.reserve(sampleCount);
    outSamples.push_back(initPred);

    size_t decoded = 1u;
    for (size_t b = 5u; b < 5u + neededPayload && decoded < sampleCount; ++b) {
        const uint8_t packed = encoded[b];
        outSamples.push_back(DecodeNibble(packed & 0x0Fu, predictor, stepIndex));
        ++decoded;
        if (decoded < sampleCount) {
            outSamples.push_back(DecodeNibble((packed >> 4u) & 0x0Fu, predictor, stepIndex));
            ++decoded;
        }
    }
    return true;
}

float VoiceCodec::ComputeRmsLevel(const int16_t* samples, size_t sampleCount) {
    if (!samples || sampleCount == 0u) {
        return 0.0f;
    }
    double sumSq = 0.0;
    for (size_t i = 0; i < sampleCount; ++i) {
        const double norm = static_cast<double>(samples[i]) / 32768.0;
        sumSq += norm * norm;
    }
    const float rms = static_cast<float>(std::sqrt(sumSq / static_cast<double>(sampleCount)));
    return std::clamp(rms, 0.0f, 1.0f);
}

} // namespace engine::audio
