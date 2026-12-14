// Copyright (c) 2026 BigEnd. All Rights Reserved.
// Proprietary and confidential. Unauthorized copying, modification, redistribution,
// or use for AI/ML training, scraping, or automated code copying is strictly prohibited.

#pragma once
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

namespace nvi::core {

struct CompiledPattern {
    std::vector<uint8_t> bytes;
    std::vector<uint8_t> mask; // 0xFF = exact byte, 0x00 = wildcard (??)
};

class PatternScanner {
public:
    // Parses IDA-style signature like "48 8B 05 ?? ?? ?? ?? 48 85 C0"
    [[nodiscard]] static std::optional<CompiledPattern> compile(std::string_view ida_pattern);

    // AVX2-accelerated buffer scan (falls back cleanly to scalar for short patterns/tails)
    [[nodiscard]] static std::optional<uintptr_t> scan_buffer(
        const uint8_t* data, size_t size, const CompiledPattern& pattern, uintptr_t base_va = 0) noexcept;

    [[nodiscard]] static std::optional<uintptr_t> scan_module(
        uintptr_t module_base, size_t image_size, std::string_view ida_pattern);

    // Resolves RIP-relative 32-bit displacement: target = instr_addr + disp_offset + 4 + *(int32_t*)(instr_addr + disp_offset)
    [[nodiscard]] static std::optional<uintptr_t> resolve_rel32(
        uintptr_t instr_addr, size_t disp_offset, const std::vector<uint8_t>* expected_prefix = nullptr) noexcept;
};

} // namespace nvi::core
