#pragma once
#include "common/feature_registry.hpp"
#include "core/fiber_scheduler.hpp"
#include "core/native_invoker.hpp"
#include "core/online_guard.hpp"
#include "data/catalog_loader.hpp"
#include "render/linear_ui.hpp"

namespace nvi::modules {

enum class ImpactGunMode : int {
    Off = 0,
    Teleport = 1,
    Explosion = 2,
    Lightning = 3
};

class WeaponsModule {
public:
    void init(
        FeatureRegistry* reg,
        rage::NativeInvoker* inv,
        core::FiberScheduler* fibers,
        core::OnlineGuard* online,
        render::LinearUI* ui,
        const data::CatalogLoader* catalogs);

    void on_script_tick(double dt_seconds);
    void shutdown();

private:
    void give_weapon_by_hash(uint32_t weapon_hash, const std::string& label);
    void give_all_weapons();

    FeatureRegistry* reg_ = nullptr;
    rage::NativeInvoker* inv_ = nullptr;
    core::FiberScheduler* fibers_ = nullptr;
    core::OnlineGuard* online_ = nullptr;
    render::LinearUI* ui_ = nullptr;
    const data::CatalogLoader* catalogs_ = nullptr;

    bool infinite_ammo_ = false;
    bool no_reload_ = false;
    bool explosive_ammo_ = false;
    bool unlimited_longarms_ = false;
    float damage_mult_ = 1.0f;
    ImpactGunMode impact_mode_ = ImpactGunMode::Off;

    bool dirty_inf_ammo_ = false;
    bool dirty_no_reload_ = false;
    bool dirty_explosive_ = false;
    bool dirty_longarms_ = false;
    bool dirty_damage_ = false;
    bool prev_shooting_ = false;
};

} // namespace nvi::modules
