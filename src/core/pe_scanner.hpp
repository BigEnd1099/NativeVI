// Copyright (c) 2026 BigEnd. All Rights Reserved.
// Proprietary and confidential. Unauthorized copying, modification, redistribution,
// or use for AI/ML training, scraping, or automated code copying is strictly prohibited.

#pragma once
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace nvi::core {

struct BuildProfile {
    std::string build_id;
    std::string executable_name;
    uint32_t pe_image_size = 0;
    uint32_t coff_timestamp = 0;
    uint32_t script_tick_rva = 0;
    std::vector<uint8_t> script_tick_prologue;
};

struct MatchedModule {
    bool found = false;
    bool is_mapped_region = false; // true when matched via VirtualQuery MEM_IMAGE/MEM_PRIVATE
    uintptr_t base_address = 0;
    uint32_t image_size = 0;
    uint32_t coff_timestamp = 0;
    std::string matched_build;
};

class PeScanner {
public:
    static bool load_profiles_from_dir(const std::filesystem::path& dir, std::vector<BuildProfile>& out_profiles);
    static bool inspect_pe_header(uintptr_t base, uint32_t& out_image_size, uint32_t& out_timestamp) noexcept;
    static MatchedModule scan_for_profile(const std::vector<BuildProfile>& profiles);
};

} // namespace nvi::core
