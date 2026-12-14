// Copyright (c) 2026 BigEnd. All Rights Reserved.
// Proprietary and confidential. Unauthorized copying, modification, redistribution,
// or use for AI/ML training, scraping, or automated code copying is strictly prohibited.

#pragma once
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace nvi::data {

struct VehicleCatalogEntry {
    std::string category;
    std::string model;
    std::string display_name;
    uint64_t hash = 0;
};

struct PedCatalogEntry {
    std::string category;
    std::string model;
    uint64_t hash = 0;
};

struct PropCatalogEntry {
    std::string category;
    std::string model;
    uint64_t hash = 0;
    float sx = 1.0f, sy = 1.0f, sz = 1.0f;
};

struct WeaponCatalogEntry {
    uint32_t hash = 0;
    std::string name;
};

struct LocationCatalogEntry {
    std::string id;
    std::string region;
    std::string district;
    std::string category;
    std::string name;
    std::string area;
    float x = 0.0f, y = 0.0f, z = 0.0f;
};

struct ScenarioCatalogEntry {
    std::string label;
    uint32_t hash = 0;
};

struct CategoryGroup {
    std::string name;
    std::vector<size_t> indices;
};

class CatalogLoader {
public:
    bool load_all();
    bool load_all(const std::filesystem::path& catalogs_dir);

    [[nodiscard]] bool is_loaded() const noexcept { return loaded_; }
    [[nodiscard]] const std::vector<VehicleCatalogEntry>& vehicles() const noexcept { return vehicles_; }
    [[nodiscard]] const std::vector<CategoryGroup>& vehicle_categories() const noexcept { return vehicle_cats_; }

    [[nodiscard]] const std::vector<PedCatalogEntry>& peds() const noexcept { return peds_; }
    [[nodiscard]] const std::vector<CategoryGroup>& ped_categories() const noexcept { return ped_cats_; }

    [[nodiscard]] const std::vector<PropCatalogEntry>& props() const noexcept { return props_; }
    [[nodiscard]] const std::vector<CategoryGroup>& prop_categories() const noexcept { return prop_cats_; }

    [[nodiscard]] const std::vector<WeaponCatalogEntry>& weapons() const noexcept { return weapons_; }

    [[nodiscard]] const std::vector<LocationCatalogEntry>& locations() const noexcept { return locations_; }
    [[nodiscard]] const std::vector<CategoryGroup>& location_regions() const noexcept { return location_regions_; }

    [[nodiscard]] const std::vector<ScenarioCatalogEntry>& scenarios() const noexcept { return scenarios_; }

private:
    bool load_vehicles(const std::filesystem::path& file);
    bool load_peds(const std::filesystem::path& file);
    bool load_props(const std::filesystem::path& file);
    bool load_weapons(const std::filesystem::path& file);
    bool load_locations(const std::filesystem::path& file);
    bool load_scenarios(const std::filesystem::path& file);

    bool loaded_ = false;
    std::vector<VehicleCatalogEntry> vehicles_;
    std::vector<CategoryGroup> vehicle_cats_;
    std::vector<PedCatalogEntry> peds_;
    std::vector<CategoryGroup> ped_cats_;
    std::vector<PropCatalogEntry> props_;
    std::vector<CategoryGroup> prop_cats_;
    std::vector<WeaponCatalogEntry> weapons_;
    std::vector<LocationCatalogEntry> locations_;
    std::vector<CategoryGroup> location_regions_;
    std::vector<ScenarioCatalogEntry> scenarios_;
};

} // namespace nvi::data
