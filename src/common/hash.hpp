// Copyright (c) 2026 BigEnd. All Rights Reserved.
// Proprietary and confidential. Unauthorized copying, modification, redistribution,
// or use for AI/ML training, scraping, or automated code copying is strictly prohibited.

#pragma once
#include <cstdint>
#include <string_view>

namespace nvi::hash {

[[nodiscard]] constexpr char ascii_lower(char c) noexcept {
    return (c >= 'A' && c <= 'Z') ? static_cast<char>(c + ('a' - 'A')) : c;
}

// 32-bit Jenkins One-At-A-Time (case-insensitive ASCII) — stats, weather, camera & character hashes.
[[nodiscard]] constexpr uint32_t joaat32(std::string_view text) noexcept {
    uint32_t h = 0;
    for (char raw : text) {
        h += static_cast<uint8_t>(ascii_lower(raw));
        h += (h << 10);
        h ^= (h >> 6);
    }
    h += (h << 3);
    h ^= (h >> 11);
    h += (h << 15);
    return h;
}

// 64-bit RAGE9 Model/Archetype Key — low 64 bits of MurmurHash3_x64_128 (seed = 0, lowercase ASCII).
[[nodiscard]] uint64_t murmur3_model64(std::string_view name, uint32_t seed = 0) noexcept;

// Compile-time sanity check against verified GTA VI 1.0.2.1 hash
static_assert(joaat32("player_lucia") == 0xD058819Fu, "joaat32 verification failed");

} // namespace nvi::hash
