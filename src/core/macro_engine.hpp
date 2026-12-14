// Copyright (c) 2026 BigEnd. All Rights Reserved.
// Proprietary and confidential. Unauthorized copying, modification, redistribution,
// or use for AI/ML training, scraping, or automated code copying is strictly prohibited.

#pragma once
#include "common/feature_registry.hpp"
#include "core/fiber_scheduler.hpp"
#include <cstdint>
#include <filesystem>
#include <functional>
#include <mutex>
#include <string>
#include <vector>

namespace nvi::core {

struct MacroStep {
    enum class Op : uint8_t {
        SetFeature = 0,
        InvokeAction = 1,
        WaitMs = 2,
        Toast = 3
    };
    Op op = Op::SetFeature;
    std::string target;
    std::string title;
    float value = 0.0f;
    uint64_t arg_u64 = 0;
    uint32_t wait_ms = 0;
};

struct MacroDef {
    std::string id;
    std::string name;
    std::string description;
    std::filesystem::path file;
    std::vector<MacroStep> steps;
};

class MacroEngine {
public:
    using ToastFn = std::function<void(const std::string& title, const std::string& body, int severity)>;

    void reload_all();
    bool load_from_dir(const std::filesystem::path& dir);

    [[nodiscard]] std::vector<MacroDef> macros() const;
    bool execute_macro(
        size_t idx,
        FeatureRegistry* reg,
        FiberScheduler* fibers,
        const ToastFn& toast = {}) const;

private:
    mutable std::mutex mu_;
    std::vector<MacroDef> macros_;
};

} // namespace nvi::core
