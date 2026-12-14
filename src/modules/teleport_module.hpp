// Copyright (c) 2026 BigEnd. All Rights Reserved.
// Proprietary and confidential. Unauthorized copying, modification, redistribution,
// or use for AI/ML training, scraping, or automated code copying is strictly prohibited.

#pragma once
#include "common/feature_registry.hpp"
#include "core/fiber_scheduler.hpp"
#include "core/native_invoker.hpp"
#include "core/online_guard.hpp"
#include "data/catalog_loader.hpp"
#include "render/linear_ui.hpp"
#include <string>
#include <vector>

namespace nvi::modules {

struct TeleportBookmark {
    std::string name;
    float x = 0.0f, y = 0.0f, z = 0.0f;
};

class TeleportModule {
public:
    void init(
        FeatureRegistry* reg,
        rage::NativeInvoker* inv,
        core::FiberScheduler* fibers,
        core::OnlineGuard* online,
        render::LinearUI* ui,
        const data::CatalogLoader* catalogs);

    void teleport_to_waypoint();
    void snap_to_nearest_road();
    void quick_nudge(float forward_m, float up_m);
    void teleport_to_coords(float x, float y, float z, const std::string& label);

private:
    void load_bookmarks();
    void save_bookmarks() const;
    void save_current_bookmark();

    FeatureRegistry* reg_ = nullptr;
    rage::NativeInvoker* inv_ = nullptr;
    core::FiberScheduler* fibers_ = nullptr;
    core::OnlineGuard* online_ = nullptr;
    render::LinearUI* ui_ = nullptr;
    const data::CatalogLoader* catalogs_ = nullptr;

    std::vector<TeleportBookmark> bookmarks_;
};

} // namespace nvi::modules
