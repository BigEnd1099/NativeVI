// Copyright (c) 2026 BigEnd. All Rights Reserved.
// Proprietary and confidential. Unauthorized copying, modification, redistribution,
// or use for AI/ML training, scraping, or automated code copying is strictly prohibited.

#include "common/hash.hpp"
#include <array>

namespace nvi::hash {

namespace {

[[nodiscard]] constexpr uint64_t rotl64(uint64_t x, int r) noexcept {
    return (x << r) | (x >> (64 - r));
}

[[nodiscard]] constexpr uint64_t fmix64(uint64_t k) noexcept {
    k ^= k >> 33;
    k *= 0xff51afd7ed558ccdULL;
    k ^= k >> 33;
    k *= 0xc4ceb9fe1a85ec53ULL;
    k ^= k >> 33;
    return k;
}

[[nodiscard]] inline uint64_t load_le64_lower(const char* p) noexcept {
    uint64_t v = 0;
    for (int i = 0; i < 8; ++i) {
        v |= static_cast<uint64_t>(static_cast<uint8_t>(ascii_lower(p[i]))) << (i * 8);
    }
    return v;
}

} // namespace

uint64_t murmur3_model64(std::string_view name, uint32_t seed) noexcept {
    constexpr uint64_t c1 = 0x87c37b91114253d5ULL;
    constexpr uint64_t c2 = 0x4cf5ad432745937fULL;

    const size_t len = name.size();
    const size_t nblocks = len / 16;

    uint64_t h1 = seed;
    uint64_t h2 = seed;

    const char* data = name.data();
    for (size_t i = 0; i < nblocks; ++i) {
        uint64_t k1 = load_le64_lower(data + i * 16);
        uint64_t k2 = load_le64_lower(data + i * 16 + 8);

        k1 *= c1;
        k1 = rotl64(k1, 31);
        k1 *= c2;
        h1 ^= k1;
        h1 = rotl64(h1, 27);
        h1 += h2;
        h1 = h1 * 5 + 0x52dce729ULL;

        k2 *= c2;
        k2 = rotl64(k2, 33);
        k2 *= c1;
        h2 ^= k2;
        h2 = rotl64(h2, 31);
        h2 += h1;
        h2 = h2 * 5 + 0x38495ab5ULL;
    }

    const char* tail = data + nblocks * 16;
    uint64_t k1 = 0;
    uint64_t k2 = 0;

    switch (len & 15) {
        case 15: k2 ^= static_cast<uint64_t>(static_cast<uint8_t>(ascii_lower(tail[14]))) << 48; [[fallthrough]];
        case 14: k2 ^= static_cast<uint64_t>(static_cast<uint8_t>(ascii_lower(tail[13]))) << 40; [[fallthrough]];
        case 13: k2 ^= static_cast<uint64_t>(static_cast<uint8_t>(ascii_lower(tail[12]))) << 32; [[fallthrough]];
        case 12: k2 ^= static_cast<uint64_t>(static_cast<uint8_t>(ascii_lower(tail[11]))) << 24; [[fallthrough]];
        case 11: k2 ^= static_cast<uint64_t>(static_cast<uint8_t>(ascii_lower(tail[10]))) << 16; [[fallthrough]];
        case 10: k2 ^= static_cast<uint64_t>(static_cast<uint8_t>(ascii_lower(tail[9]))) << 8;   [[fallthrough]];
        case 9:  k2 ^= static_cast<uint64_t>(static_cast<uint8_t>(ascii_lower(tail[8]))) << 0;
                 k2 *= c2; k2 = rotl64(k2, 33); k2 *= c1; h2 ^= k2; [[fallthrough]];
        case 8:  k1 ^= static_cast<uint64_t>(static_cast<uint8_t>(ascii_lower(tail[7]))) << 56; [[fallthrough]];
        case 7:  k1 ^= static_cast<uint64_t>(static_cast<uint8_t>(ascii_lower(tail[6]))) << 48; [[fallthrough]];
        case 6:  k1 ^= static_cast<uint64_t>(static_cast<uint8_t>(ascii_lower(tail[5]))) << 40; [[fallthrough]];
        case 5:  k1 ^= static_cast<uint64_t>(static_cast<uint8_t>(ascii_lower(tail[4]))) << 32; [[fallthrough]];
        case 4:  k1 ^= static_cast<uint64_t>(static_cast<uint8_t>(ascii_lower(tail[3]))) << 24; [[fallthrough]];
        case 3:  k1 ^= static_cast<uint64_t>(static_cast<uint8_t>(ascii_lower(tail[2]))) << 16; [[fallthrough]];
        case 2:  k1 ^= static_cast<uint64_t>(static_cast<uint8_t>(ascii_lower(tail[1]))) << 8;  [[fallthrough]];
        case 1:  k1 ^= static_cast<uint64_t>(static_cast<uint8_t>(ascii_lower(tail[0]))) << 0;
                 k1 *= c1; k1 = rotl64(k1, 31); k1 *= c2; h1 ^= k1; [[fallthrough]];
        default: break;
    }

    h1 ^= static_cast<uint64_t>(len);
    h2 ^= static_cast<uint64_t>(len);

    h1 += h2;
    h2 += h1;

    h1 = fmix64(h1);
    h2 = fmix64(h2);

    h1 += h2;
    return h1;
}

} // namespace nvi::hash
