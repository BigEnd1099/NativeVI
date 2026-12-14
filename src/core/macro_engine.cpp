// Copyright (c) 2026 BigEnd. All Rights Reserved.
// Proprietary and confidential. Unauthorized copying, modification, redistribution,
// or use for AI/ML training, scraping, or automated code copying is strictly prohibited.

#include "core/macro_engine.hpp"
#include "common/logger.hpp"
#include "common/paths.hpp"
#include "common/simple_json.hpp"

namespace nvi::core {

void MacroEngine::reload_all() {
    {
        std::lock_guard lock(mu_);
        macros_.clear();
    }
    load_from_dir(paths::assets_dir() / L"macros");
    load_from_dir(paths::user_data_root() / L"macros");
}

bool MacroEngine::load_from_dir(const std::filesystem::path& dir) {
    std::error_code ec;
    if (!std::filesystem::exists(dir, ec) || !std::filesystem::is_directory(dir, ec)) {
        return false;
    }

    size_t loaded = 0;
    for (const auto& entry : std::filesystem::directory_iterator(dir, ec)) {
        if (!entry.is_regular_file(ec)) continue;
        if (entry.path().extension() != L".nvi") continue;

        auto doc = json::parse_file(entry.path());
        if (!doc || !doc->is_object()) {
            NVI_LOG_WARN("MacroEngine: invalid .nvi macro skipped");
            continue;
        }

        MacroDef m;
        m.id = paths::to_utf8(entry.path().stem());
        m.name = doc->get_string("name", m.id);
        m.description = doc->get_string("description", "Custom .nvi automation macro.");
        m.file = entry.path();

        if (const auto* steps = doc->find("steps"); steps && steps->is_array()) {
            for (const auto& s : steps->as_array()) {
                if (!s.is_object()) continue;
                const std::string op = s.get_string("op", "");
                MacroStep step;
                if (op == "set_feature") {
                    step.op = MacroStep::Op::SetFeature;
                    step.target = s.get_string("id", "");
                    const auto* v = s.find("value");
                    step.value = static_cast<float>(v ? v->as_number(0.0) : 0.0);
                } else if (op == "invoke_action") {
                    step.op = MacroStep::Op::InvokeAction;
                    step.target = s.get_string("id", "");
                    step.arg_u64 = s.get_u64("arg", 0);
                } else if (op == "wait_ms") {
                    step.op = MacroStep::Op::WaitMs;
                    const auto* ms = s.find("ms");
                    step.wait_ms = ms ? static_cast<uint32_t>(ms->as_i64(0)) : 0;
                } else if (op == "toast") {
                    step.op = MacroStep::Op::Toast;
                    step.title = s.get_string("title", m.name);
                    step.target = s.get_string("body", "");
                } else {
                    continue;
                }
                m.steps.push_back(std::move(step));
            }
        }

        if (!m.steps.empty()) {
            std::lock_guard lock(mu_);
            macros_.push_back(std::move(m));
            ++loaded;
        }
    }
    NVI_LOG_INFO("MacroEngine: loaded %zu macros from directory", loaded);
    return loaded > 0;
}

std::vector<MacroDef> MacroEngine::macros() const {
    std::lock_guard lock(mu_);
    return macros_;
}

bool MacroEngine::execute_macro(
    size_t idx,
    FeatureRegistry* reg,
    FiberScheduler* fibers,
    const ToastFn& toast) const {
    MacroDef copy;
    {
        std::lock_guard lock(mu_);
        if (idx >= macros_.size()) return false;
        copy = macros_[idx];
    }
    if (!reg || !fibers) return false;

    fibers->spawn_job("macro_" + copy.id, [copy = std::move(copy), reg, fibers, toast]() {
        for (const auto& step : copy.steps) {
            switch (step.op) {
                case MacroStep::Op::SetFeature:
                    reg->set_value(step.target, step.value);
                    break;
                case MacroStep::Op::InvokeAction:
                    reg->invoke_action(step.target, step.arg_u64);
                    break;
                case MacroStep::Op::WaitMs:
                    if (step.wait_ms > 0) fibers->yield_ms(step.wait_ms);
                    break;
                case MacroStep::Op::Toast:
                    if (toast) toast(step.title, step.target, 0);
                    break;
            }
        }
        if (toast) toast("Macro", copy.name, 1);
    });
    return true;
}

} // namespace nvi::core
