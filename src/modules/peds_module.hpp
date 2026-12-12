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

class PedsModule {
public:
    void init(
        FeatureRegistry* reg,
        rage::NativeInvoker* inv,
        core::FiberScheduler* fibers,
        core::OnlineGuard* online,
        render::LinearUI* ui,
        const data::CatalogLoader* catalogs);

    void spawn_ped_model(uint64_t model_hash, const std::string& label);
    void dismiss_spawned_peds();

private:
    FeatureRegistry* reg_ = nullptr;
    rage::NativeInvoker* inv_ = nullptr;
    core::FiberScheduler* fibers_ = nullptr;
    core::OnlineGuard* online_ = nullptr;
    render::LinearUI* ui_ = nullptr;
    const data::CatalogLoader* catalogs_ = nullptr;

    bool spawn_as_bodyguard_ = true;
    bool bodyguard_invincible_ = false;
    std::vector<rage::EntityHandle> spawned_peds_;
};

} // namespace nvi::modules
