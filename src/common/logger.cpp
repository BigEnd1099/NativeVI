// Copyright (c) 2026 BigEnd. All Rights Reserved.
// Proprietary and confidential. Unauthorized copying, modification, redistribution,
// or use for AI/ML training, scraping, or automated code copying is strictly prohibited.

#include "common/logger.hpp"
#include "common/paths.hpp"
#include <windows.h>
#include <cstdarg>
#include <cstdio>
#include <mutex>

namespace nvi::log {

namespace {
std::mutex g_log_mu;
FILE* g_file = nullptr;
Level g_min_level = Level::Info;
std::deque<Entry> g_ring;
constexpr size_t kMaxRingEntries = 200;

const char* level_tag(Level lvl) noexcept {
    switch (lvl) {
        case Level::Debug: return "DEBUG";
        case Level::Info:  return "INFO ";
        case Level::Warn:  return "WARN ";
        case Level::Error: return "ERROR";
    }
    return "INFO ";
}

void open_locked(bool truncate_old) {
    if (g_file) {
        std::fclose(g_file);
        g_file = nullptr;
    }
    const auto path = paths::log_file_path();
    g_file = _wfopen(path.c_str(), truncate_old ? L"wb" : L"ab");
}
} // namespace

void init(bool truncate_old) {
    std::lock_guard lock(g_log_mu);
    open_locked(truncate_old);
}

void shutdown() {
    std::lock_guard lock(g_log_mu);
    if (g_file) {
        std::fflush(g_file);
        std::fclose(g_file);
        g_file = nullptr;
    }
}

void set_min_level(Level min_level) {
    std::lock_guard lock(g_log_mu);
    g_min_level = min_level;
}

void write(Level level, const char* fmt, ...) {
    if (!fmt) return;
    char raw[2048]{};
    va_list ap;
    va_start(ap, fmt);
    std::vsnprintf(raw, sizeof(raw), fmt, ap);
    va_end(ap);

    SYSTEMTIME st{};
    GetLocalTime(&st);
    char ts[32]{};
    std::snprintf(ts, sizeof(ts), "%02u:%02u:%02u.%03u", st.wHour, st.wMinute, st.wSecond, st.wMilliseconds);

    std::string redacted = paths::redact_username(raw);

    std::lock_guard lock(g_log_mu);
    if (static_cast<int>(level) < static_cast<int>(g_min_level)) {
        return;
    }
    if (!g_file) {
        open_locked(false);
    }
    if (g_file) {
        std::fprintf(g_file, "[%s] [%s] %s\n", ts, level_tag(level), redacted.c_str());
        std::fflush(g_file);
    }
    if (g_ring.size() >= kMaxRingEntries) {
        g_ring.pop_front();
    }
    g_ring.push_back(Entry{level, ts, std::move(redacted)});
}

std::vector<Entry> recent_entries(size_t max_count) {
    std::lock_guard lock(g_log_mu);
    std::vector<Entry> out;
    const size_t n = (max_count < g_ring.size()) ? max_count : g_ring.size();
    out.reserve(n);
    auto it = g_ring.end() - static_cast<std::ptrdiff_t>(n);
    for (; it != g_ring.end(); ++it) {
        out.push_back(*it);
    }
    return out;
}

} // namespace nvi::log
