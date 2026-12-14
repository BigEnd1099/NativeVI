// Copyright (c) 2026 BigEnd. All Rights Reserved.
// Proprietary and confidential. Unauthorized copying, modification, redistribution,
// or use for AI/ML training, scraping, or automated code copying is strictly prohibited.

#include "core/pattern_scanner.hpp"
#include "core/seh_boundary.hpp"
#include <intrin.h>
#include <cstring>

namespace nvi::core {

namespace {
int hex_nibble(char c) noexcept {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

bool match_at(const uint8_t* p, const CompiledPattern& pat) noexcept {
    const size_t n = pat.bytes.size();
    for (size_t i = 0; i < n; ++i) {
        if ((p[i] & pat.mask[i]) != pat.bytes[i]) return false;
    }
    return true;
}

bool cpu_supports_avx2() noexcept {
    int info[4]{};
    __cpuid(info, 0);
    if (info[0] < 7) return false;
    __cpuidex(info, 7, 0);
    return (info[1] & (1 << 5)) != 0;
}
} // namespace

std::optional<CompiledPattern> PatternScanner::compile(std::string_view ida_pattern) {
    CompiledPattern out;
    size_t i = 0;
    while (i < ida_pattern.size()) {
        while (i < ida_pattern.size() && (ida_pattern[i] == ' ' || ida_pattern[i] == '\t')) ++i;
        if (i >= ida_pattern.size()) break;
        if (ida_pattern[i] == '?') {
            out.bytes.push_back(0x00);
            out.mask.push_back(0x00);
            ++i;
            if (i < ida_pattern.size() && ida_pattern[i] == '?') ++i;
        } else {
            if (i + 1 >= ida_pattern.size()) return std::nullopt;
            int hi = hex_nibble(ida_pattern[i]);
            int lo = hex_nibble(ida_pattern[i + 1]);
            if (hi < 0 || lo < 0) return std::nullopt;
            out.bytes.push_back(static_cast<uint8_t>((hi << 4) | lo));
            out.mask.push_back(0xFF);
            i += 2;
        }
    }
    if (out.bytes.empty()) return std::nullopt;
    // Must contain at least one non-wildcard anchor byte
    bool has_anchor = false;
    for (uint8_t m : out.mask) {
        if (m == 0xFF) { has_anchor = true; break; }
    }
    if (!has_anchor) return std::nullopt;
    return out;
}

std::optional<uintptr_t> PatternScanner::scan_buffer(
    const uint8_t* data, size_t size, const CompiledPattern& pattern, uintptr_t base_va) noexcept {
    const size_t pat_len = pattern.bytes.size();
    if (!data || pat_len == 0 || size < pat_len) return std::nullopt;

    // Pick first concrete anchor byte
    size_t anchor_idx = 0;
    while (anchor_idx < pat_len && pattern.mask[anchor_idx] == 0) ++anchor_idx;
    const uint8_t anchor = pattern.bytes[anchor_idx];
    const size_t limit = size - pat_len;

    if (cpu_supports_avx2() && limit >= 32 + anchor_idx) {
        const __m256i needle = _mm256_set1_epi8(static_cast<char>(anchor));
        size_t pos = 0;
        while (pos + anchor_idx + 32 <= size && pos <= limit) {
            const __m256i chunk = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(data + pos + anchor_idx));
            uint32_t bits = static_cast<uint32_t>(_mm256_movemask_epi8(_mm256_cmpeq_epi8(chunk, needle)));
            while (bits != 0) {
                unsigned long bit_pos = 0;
                _BitScanForward(&bit_pos, bits);
                const size_t candidate = pos + bit_pos;
                if (candidate <= limit && match_at(data + candidate, pattern)) {
                    return (base_va ? base_va : reinterpret_cast<uintptr_t>(data)) + candidate;
                }
                bits &= (bits - 1);
            }
            pos += 32;
        }
        for (; pos <= limit; ++pos) {
            if (data[pos + anchor_idx] == anchor && match_at(data + pos, pattern)) {
                return (base_va ? base_va : reinterpret_cast<uintptr_t>(data)) + pos;
            }
        }
        return std::nullopt;
    }

    for (size_t pos = 0; pos <= limit; ++pos) {
        if (data[pos + anchor_idx] == anchor && match_at(data + pos, pattern)) {
            return (base_va ? base_va : reinterpret_cast<uintptr_t>(data)) + pos;
        }
    }
    return std::nullopt;
}

std::optional<uintptr_t> PatternScanner::scan_module(
    uintptr_t module_base, size_t image_size, std::string_view ida_pattern) {
    auto compiled = compile(ida_pattern);
    if (!compiled || !module_base || image_size < compiled->bytes.size()) return std::nullopt;

    // Verify readability via SEH copy in 64 KiB chunks so unreadable PE gaps never fault
    constexpr size_t kChunk = 65536;
    const size_t overlap = compiled->bytes.size() - 1;
    std::vector<uint8_t> buf(kChunk + overlap);

    size_t offset = 0;
    while (offset < image_size) {
        const size_t remain = image_size - offset;
        const size_t to_read = remain < (kChunk + overlap) ? remain : (kChunk + overlap);
        if (seh_try_read_memory(reinterpret_cast<const void*>(module_base + offset), buf.data(), to_read)) {
            if (auto hit = scan_buffer(buf.data(), to_read, *compiled, module_base + offset)) {
                return hit;
            }
        }
        offset += kChunk;
    }
    return std::nullopt;
}

std::optional<uintptr_t> PatternScanner::resolve_rel32(
    uintptr_t instr_addr, size_t disp_offset, const std::vector<uint8_t>* expected_prefix) noexcept {
    if (!instr_addr) return std::nullopt;
    int32_t disp = 0;
    if (!seh_try_read_memory(reinterpret_cast<const void*>(instr_addr + disp_offset), &disp, sizeof(disp))) {
        return std::nullopt;
    }
    const uintptr_t target = instr_addr + disp_offset + 4 + static_cast<intptr_t>(disp);
    if (expected_prefix && !expected_prefix->empty()) {
        std::vector<uint8_t> actual(expected_prefix->size());
        if (!seh_try_read_memory(reinterpret_cast<const void*>(target), actual.data(), actual.size())) {
            return std::nullopt;
        }
        if (std::memcmp(actual.data(), expected_prefix->data(), actual.size()) != 0) {
            return std::nullopt;
        }
    }
    return target;
}

} // namespace nvi::core
