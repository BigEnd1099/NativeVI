// Copyright (c) 2026 BigEnd. All Rights Reserved.
// Proprietary and confidential. Unauthorized copying, modification, redistribution,
// or use for AI/ML training, scraping, or automated code copying is strictly prohibited.

#include "core/seh_boundary.hpp"
#include <windows.h>
#include <cstring>

namespace nvi::core {

namespace {
int filter_exception(EXCEPTION_POINTERS* ep, SehFaultInfo* out) noexcept {
    if (out && ep && ep->ExceptionRecord) {
        out->fault_code = ep->ExceptionRecord->ExceptionCode;
        out->fault_address = reinterpret_cast<uintptr_t>(ep->ExceptionRecord->ExceptionAddress);
        if (ep->ExceptionRecord->NumberParameters >= 2) {
            out->access_address = static_cast<uintptr_t>(ep->ExceptionRecord->ExceptionInformation[1]);
        }
    }
    return EXCEPTION_EXECUTE_HANDLER;
}
} // namespace

bool seh_try_read_memory(const void* src, void* dst, size_t bytes) noexcept {
    if (!src || !dst || bytes == 0) return false;
    __try {
        std::memcpy(dst, src, bytes);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool seh_invoke_raw(RawInvokeFn fn, void* user_ctx, SehFaultInfo* out_fault) noexcept {
    if (!fn) return false;
    if (out_fault) {
        out_fault->fault_code = 0;
        out_fault->fault_address = 0;
        out_fault->access_address = 0;
    }
    __try {
        fn(user_ctx);
        return true;
    } __except (filter_exception(GetExceptionInformation(), out_fault)) {
        return false;
    }
}

} // namespace nvi::core
