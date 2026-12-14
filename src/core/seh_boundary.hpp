// Copyright (c) 2026 BigEnd. All Rights Reserved.
// Proprietary and confidential. Unauthorized copying, modification, redistribution,
// or use for AI/ML training, scraping, or automated code copying is strictly prohibited.

#pragma once
#include <cstddef>
#include <cstdint>

namespace nvi::core {

struct SehFaultInfo {
    uint32_t fault_code = 0;
    uintptr_t fault_address = 0;
    uintptr_t access_address = 0;
};

using RawInvokeFn = void (*)(void* user_ctx);

// Isolated /EHa boundary functions (pure POD, zero C++ destructors inside __try/__except).
bool seh_try_read_memory(const void* src, void* dst, size_t bytes) noexcept;
bool seh_invoke_raw(RawInvokeFn fn, void* user_ctx, SehFaultInfo* out_fault) noexcept;

} // namespace nvi::core
