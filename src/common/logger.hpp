// Copyright (c) 2026 BigEnd. All Rights Reserved.
// Proprietary and confidential. Unauthorized copying, modification, redistribution,
// or use for AI/ML training, scraping, or automated code copying is strictly prohibited.

#pragma once
#include <cstdint>
#include <deque>
#include <string>
#include <vector>

namespace nvi::log {

enum class Level : int {
    Debug = 0,
    Info = 1,
    Warn = 2,
    Error = 3
};

struct Entry {
    Level level = Level::Info;
    std::string timestamp;
    std::string text;
};

void init(bool truncate_old = false);
void shutdown();
void set_min_level(Level min_level);

void write(Level level, const char* fmt, ...);
[[nodiscard]] std::vector<Entry> recent_entries(size_t max_count = 64);

} // namespace nvi::log

#define NVI_LOG_DEBUG(...) ::nvi::log::write(::nvi::log::Level::Debug, __VA_ARGS__)
#define NVI_LOG_INFO(...)  ::nvi::log::write(::nvi::log::Level::Info,  __VA_ARGS__)
#define NVI_LOG_WARN(...)  ::nvi::log::write(::nvi::log::Level::Warn,  __VA_ARGS__)
#define NVI_LOG_ERROR(...) ::nvi::log::write(::nvi::log::Level::Error, __VA_ARGS__)
