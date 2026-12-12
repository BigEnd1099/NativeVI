#pragma once
#include <string_view>

namespace nvi::data {

inline bool contains_ascii_ci(std::string_view haystack, std::string_view lower_needle) noexcept {
    if (lower_needle.empty()) return true;
    if (haystack.size() < lower_needle.size()) return false;
    const size_t limit = haystack.size() - lower_needle.size();
    for (size_t i = 0; i <= limit; ++i) {
        bool match = true;
        for (size_t j = 0; j < lower_needle.size(); ++j) {
            char c = haystack[i + j];
            if (c >= 'A' && c <= 'Z') c += ('a' - 'A');
            if (c != lower_needle[j]) {
                match = false;
                break;
            }
        }
        if (match) return true;
    }
    return false;
}

} // namespace nvi::data
