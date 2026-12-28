#pragma once

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace gf {

/** Unpacks the sounds: mono WAV files of IMA ADPCM, which keep 4 bits of each sample. Nothing for any other file. */
inline std::vector<int16_t> unpackSound(const std::string& file) {
    static constexpr int NEXT[8] = {-1, -1, -1, -1, 2, 4, 6, 8};
    static constexpr int STEPS[89] = {7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307,
        337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630,
        9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767};
    const auto* bytes = reinterpret_cast<const uint8_t*>(file.data());
    const auto number = [&](size_t at, int size) {
        uint32_t value = 0;
        for (int i = 0; i < size; ++i) value |= static_cast<uint32_t>(bytes[at + i]) << (8 * i);
        return value;
    };
    std::vector<int16_t> samples;
    if (file.size() < 12 || file.compare(0, 4, "RIFF") != 0) return samples;
    size_t block = 0, count = SIZE_MAX;
    for (size_t at = 12; at + 8 <= file.size();) {
        const size_t size = std::min<size_t>(number(at + 4, 4), file.size() - at - 8), from = at + 8;
        if (file.compare(at, 4, "fmt ") == 0 && size >= 16) {
            if (number(from, 2) != 0x11 || number(from + 2, 2) != 1) return samples;
            block = number(from + 12, 2);
        } else if (file.compare(at, 4, "fact") == 0 && size >= 4) count = number(from, 4);
        else if (file.compare(at, 4, "data") == 0) {
            if (block <= 4) return samples;
            samples.reserve(size * 2);
            for (size_t start = 0; start + 4 <= size; start += block) {
                int value = static_cast<int16_t>(number(from + start, 2)), index = std::min<int>(bytes[from + start + 2], 88);
                samples.push_back(static_cast<int16_t>(value));
                const size_t end = std::min(start + block, size);
                for (size_t i = (start + 4) * 2; i < end * 2; ++i) {
                    const int code = bytes[from + i / 2] >> (i % 2 * 4) & 15, step = STEPS[index];
                    const int change = (step >> 3) + (code & 4 ? step : 0) + (code & 2 ? step >> 1 : 0) + (code & 1 ? step >> 2 : 0);
                    value = std::clamp(code & 8 ? value - change : value + change, -32768, 32767);
                    index = std::clamp(index + NEXT[code & 7], 0, 88);
                    samples.push_back(static_cast<int16_t>(value));
                }
            }
            break;
        }
        at = from + size + size % 2;
    }
    if (samples.size() > count) samples.resize(count); // the last block is filled up
    return samples;
}

} // namespace gf
