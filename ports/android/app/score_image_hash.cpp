// SPDX-License-Identifier: GPL-3.0-only
#include "score_image_hash.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cstdint>

namespace muse::android {
namespace {
void updateMd4(std::array<uint32_t, 4>& state, const uint8_t* block)
{
    std::array<uint32_t, 16> words;
    for (size_t i = 0; i < words.size(); ++i) {
        const auto* word = block + 4 * i;
        words[i] = uint32_t(word[0]) | uint32_t(word[1]) << 8 | uint32_t(word[2]) << 16 | uint32_t(word[3]) << 24;
    }

    auto [a, b, c, d] = state;
    const auto round = [&](const auto& mix, const std::array<int, 16>& schedule, const std::array<int, 4>& rotations,
                           uint32_t constant) {
        for (size_t i = 0; i < schedule.size(); ++i) {
            const uint32_t next = std::rotl(a + mix(b, c, d) + words[schedule[i]] + constant, rotations[i % 4]);
            a = d;
            d = c;
            c = b;
            b = next;
        }
    };
    round([](uint32_t x, uint32_t y, uint32_t z) { return (x & y) | (~x & z); },
          { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15 }, { 3, 7, 11, 19 }, 0u);
    round([](uint32_t x, uint32_t y, uint32_t z) { return (x & y) | (x & z) | (y & z); },
          { 0, 4, 8, 12, 1, 5, 9, 13, 2, 6, 10, 14, 3, 7, 11, 15 }, { 3, 5, 9, 13 }, 0x5a827999u);
    round([](uint32_t x, uint32_t y, uint32_t z) { return x ^ y ^ z; },
          { 0, 8, 4, 12, 2, 10, 6, 14, 1, 9, 5, 13, 3, 11, 7, 15 }, { 3, 9, 11, 15 }, 0x6ed9eba1u);
    state[0] += a;
    state[1] += b;
    state[2] += c;
    state[3] += d;
}
}

ByteArray ScoreImageHash::hash(const ByteArray& data, Algorithm algorithm) const
{
    if (algorithm != Algorithm::Md4) {
        return {};
    }
    // MSCZ image filenames contain the RFC 1320 MD4 digest used by desktop MuseScore.
    constexpr size_t blockSize = 64;
    std::array<uint32_t, 4> state { 0x67452301u, 0xefcdab89u, 0x98badcfeu, 0x10325476u };
    size_t offset = 0;
    for (; data.size() - offset >= blockSize; offset += blockSize) {
        updateMd4(state, data.constData() + offset);
    }
    const size_t tailSize = data.size() - offset;
    const size_t paddedSize = tailSize < 56 ? blockSize : 2 * blockSize;
    std::array<uint8_t, 2 * blockSize> tail {};
    if (tailSize) {
        std::copy_n(data.constData() + offset, tailSize, tail.data());
    }
    tail[tailSize] = 0x80;
    const uint64_t bitCount = static_cast<uint64_t>(data.size()) * 8;
    for (size_t i = 0; i < 8; ++i) {
        tail[paddedSize - 8 + i] = static_cast<uint8_t>(bitCount >> (i * 8));
    }
    updateMd4(state, tail.data());
    if (paddedSize > blockSize) {
        updateMd4(state, tail.data() + blockSize);
    }
    ByteArray digest(16);
    for (size_t i = 0; i < digest.size(); ++i) {
        digest[i] = static_cast<uint8_t>(state[i / 4] >> (8 * (i % 4)));
    }
    return digest;
}
}
