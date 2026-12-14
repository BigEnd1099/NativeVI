// Copyright (c) 2026 BigEnd. All Rights Reserved.
// Proprietary and confidential. Unauthorized copying, modification, redistribution,
// or use for AI/ML training, scraping, or automated code copying is strictly prohibited.

#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace nvi::render {

enum class HdrOutputMode : int {
    Auto = 0,
    Sdr = 1,
    Hdr10Pq = 2,
    ScRgb = 3
};

[[nodiscard]] inline float srgb_to_linear(float c) noexcept {
    c = std::clamp(c, 0.0f, 1.0f);
    if (c <= 0.04045f) return c / 12.92f;
    return std::pow((c + 0.055f) / 1.055f, 2.4f);
}

[[nodiscard]] inline std::array<float, 3> rec709_to_rec2020(float r, float g, float b) noexcept {
    return {
        0.6274040f * r + 0.3292820f * g + 0.0433136f * b,
        0.0690970f * r + 0.9195400f * g + 0.0113612f * b,
        0.0163916f * r + 0.0880132f * g + 0.8955950f * b
    };
}

// SMPTE ST.2084 PQ OETF for normalized luminance L in [0, 1] where 1.0 = 10,000 nits
[[nodiscard]] inline float linear_to_st2084_pq(float l) noexcept {
    if (l <= 0.0f) return 0.0f;
    constexpr float m1 = 0.1593017578125f;
    constexpr float m2 = 78.84375f;
    constexpr float c1 = 0.8359375f;
    constexpr float c2 = 18.8515625f;
    constexpr float c3 = 18.6875f;
    const float ym = std::pow(l, m1);
    return std::pow((c1 + c2 * ym) / (1.0f + c3 * ym), m2);
}

[[nodiscard]] inline std::array<float, 3> srgb_to_hdr10_pq(
    float r_srgb, float g_srgb, float b_srgb, float paper_white_nits) noexcept {
    const float lr = srgb_to_linear(r_srgb);
    const float lg = srgb_to_linear(g_srgb);
    const float lb = srgb_to_linear(b_srgb);
    const auto rec2020 = rec709_to_rec2020(lr, lg, lb);
    const float scale = std::clamp(paper_white_nits, 80.0f, 1000.0f) / 10000.0f;
    return {
        linear_to_st2084_pq(rec2020[0] * scale),
        linear_to_st2084_pq(rec2020[1] * scale),
        linear_to_st2084_pq(rec2020[2] * scale)
    };
}

[[nodiscard]] inline std::array<float, 3> srgb_to_scrgb(
    float r_srgb, float g_srgb, float b_srgb, float paper_white_nits) noexcept {
    const float scale = std::clamp(paper_white_nits, 80.0f, 1000.0f) / 80.0f;
    return {
        srgb_to_linear(r_srgb) * scale,
        srgb_to_linear(g_srgb) * scale,
        srgb_to_linear(b_srgb) * scale
    };
}

} // namespace nvi::render
