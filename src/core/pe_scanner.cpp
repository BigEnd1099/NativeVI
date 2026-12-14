// Copyright (c) 2026 BigEnd. All Rights Reserved.
// Proprietary and confidential. Unauthorized copying, modification, redistribution,
// or use for AI/ML training, scraping, or automated code copying is strictly prohibited.

#include "core/pe_scanner.hpp"
#include "core/seh_boundary.hpp"
#include "common/logger.hpp"
#include "common/simple_json.hpp"
#include <windows.h>
#include <array>
#include <cctype>

namespace nvi::core {

namespace {
std::vector<uint8_t> parse_hex_bytes(std::string_view text) {
    std::vector<uint8_t> out;
    size_t i = 0;
    while (i < text.size()) {
        while (i < text.size() && text[i] == ' ') ++i;
        if (i + 1 >= text.size()) break;
        auto hex_val = [](char c) -> int {
            if (c >= '0' && c <= '9') return c - '0';
            if (c >= 'a' && c <= 'f') return c - 'a' + 10;
            if (c >= 'A' && c <= 'F') return c - 'A' + 10;
            return -1;
        };
        int hi = hex_val(text[i]);
        int lo = hex_val(text[i + 1]);
        if (hi >= 0 && lo >= 0) {
            out.push_back(static_cast<uint8_t>((hi << 4) | lo));
        }
        i += 2;
    }
    return out;
}

bool is_readable_protect(DWORD protect) noexcept {
    if (protect & (PAGE_GUARD | PAGE_NOACCESS)) return false;
    const DWORD basic = protect & 0xFF;
    return basic == PAGE_READONLY ||
           basic == PAGE_READWRITE ||
           basic == PAGE_WRITECOPY ||
           basic == PAGE_EXECUTE_READ ||
           basic == PAGE_EXECUTE_READWRITE ||
           basic == PAGE_EXECUTE_WRITECOPY;
}
} // namespace

bool PeScanner::load_profiles_from_dir(const std::filesystem::path& dir, std::vector<BuildProfile>& out_profiles) {
    out_profiles.clear();
    std::error_code ec;
    if (!std::filesystem::exists(dir, ec) || !std::filesystem::is_directory(dir, ec)) {
        return false;
    }
    for (const auto& entry : std::filesystem::directory_iterator(dir, ec)) {
        if (!entry.is_regular_file(ec) || entry.path().extension() != L".json") continue;
        const auto name = entry.path().filename().wstring();
        if (name.rfind(L"natives", 0) == 0 || name == L"denylist.json") continue;

        auto doc = json::parse_file(entry.path());
        if (!doc || !doc->is_object()) continue;
        if (doc->get_string("schema", "") != "vise.profile.v1" &&
            doc->get_string("schema", "") != "nativevi.profile.v1") {
            continue;
        }
        BuildProfile prof;
        prof.build_id = doc->get_string("build", "");
        prof.executable_name = doc->get_string("executable", "");
        prof.pe_image_size = static_cast<uint32_t>(doc->get_u64("pe_image_size", 0));
        prof.coff_timestamp = static_cast<uint32_t>(doc->get_u64("coff_timestamp", 0));
        if (const auto* hooks = doc->find("hooks"); hooks && hooks->is_object()) {
            if (const auto* st = hooks->find("script_tick"); st && st->is_object()) {
                prof.script_tick_rva = static_cast<uint32_t>(st->get_u64("rva", 0));
                prof.script_tick_prologue = parse_hex_bytes(st->get_string("prologue", ""));
            }
        }
        if (prof.pe_image_size != 0 && !prof.build_id.empty()) {
            out_profiles.push_back(std::move(prof));
        }
    }
    return !out_profiles.empty();
}

bool PeScanner::inspect_pe_header(uintptr_t base, uint32_t& out_image_size, uint32_t& out_timestamp) noexcept {
    std::array<uint8_t, 4096> hdr{};
    if (!seh_try_read_memory(reinterpret_cast<const void*>(base), hdr.data(), hdr.size())) {
        return false;
    }
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(hdr.data());
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return false;
    if (dos->e_lfanew <= 0 || static_cast<size_t>(dos->e_lfanew) + sizeof(IMAGE_NT_HEADERS64) > hdr.size()) {
        return false;
    }
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(hdr.data() + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) return false;
    if (nt->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC) return false;
    out_image_size = nt->OptionalHeader.SizeOfImage;
    out_timestamp = nt->FileHeader.TimeDateStamp;
    return true;
}

MatchedModule PeScanner::scan_for_profile(const std::vector<BuildProfile>& profiles) {
    MatchedModule result;
    if (profiles.empty()) return result;

    // 1. Check main executable (native PC port scenario)
    const uintptr_t main_base = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    uint32_t main_size = 0, main_ts = 0;
    if (main_base && inspect_pe_header(main_base, main_size, main_ts)) {
        for (const auto& p : profiles) {
            if (p.pe_image_size == main_size && (p.coff_timestamp == 0 || p.coff_timestamp == main_ts)) {
                result.found = true;
                result.is_mapped_region = false;
                result.base_address = main_base;
                result.image_size = main_size;
                result.coff_timestamp = main_ts;
                result.matched_build = p.build_id;
                return result;
            }
        }
    }

    // 2. Walk VirtualQuery across MEM_IMAGE | MEM_PRIVATE regions (runner-mapped title)
    SYSTEM_INFO si{};
    GetSystemInfo(&si);
    uintptr_t addr = reinterpret_cast<uintptr_t>(si.lpMinimumApplicationAddress);
    const uintptr_t max_addr = reinterpret_cast<uintptr_t>(si.lpMaximumApplicationAddress);

    MEMORY_BASIC_INFORMATION mbi{};
    while (addr < max_addr && VirtualQuery(reinterpret_cast<LPCVOID>(addr), &mbi, sizeof(mbi)) == sizeof(mbi)) {
        const uintptr_t region_base = reinterpret_cast<uintptr_t>(mbi.BaseAddress);
        const uintptr_t region_end = region_base + mbi.RegionSize;
        if (mbi.State == MEM_COMMIT &&
            (mbi.Type == MEM_IMAGE || mbi.Type == MEM_PRIVATE) &&
            is_readable_protect(mbi.Protect) &&
            mbi.RegionSize >= 4096 &&
            mbi.AllocationBase == mbi.BaseAddress) {
            uint32_t img_sz = 0, ts = 0;
            if (inspect_pe_header(region_base, img_sz, ts)) {
                for (const auto& p : profiles) {
                    if (p.pe_image_size == img_sz && (p.coff_timestamp == 0 || p.coff_timestamp == ts)) {
                        result.found = true;
                        result.is_mapped_region = true;
                        result.base_address = region_base;
                        result.image_size = img_sz;
                        result.coff_timestamp = ts;
                        result.matched_build = p.build_id;
                        return result;
                    }
                }
            }
        }
        if (region_end <= addr) break;
        addr = region_end;
    }

    return result;
}

} // namespace nvi::core
