// Copyright (c) 2026 BigEnd. All Rights Reserved.
// Proprietary and confidential. Unauthorized copying, modification, redistribution,
// or use for AI/ML training, scraping, or automated code copying is strictly prohibited.

#include "data/catalog_loader.hpp"
#include "common/hash.hpp"
#include "common/logger.hpp"
#include "common/paths.hpp"
#include <cstdio>
#include <cstdlib>
#include <unordered_map>

namespace nvi::data {

namespace {
bool read_entire_file(const std::filesystem::path& path, std::string& out) {
    FILE* f = nullptr;
    if (_wfopen_s(&f, path.c_str(), L"rb") != 0 || !f) return false;
    std::fseek(f, 0, SEEK_END);
    const long sz = std::ftell(f);
    std::fseek(f, 0, SEEK_SET);
    if (sz > 0) {
        out.resize(static_cast<size_t>(sz));
        const size_t n = std::fread(out.data(), 1, static_cast<size_t>(sz), f);
        out.resize(n);
    } else {
        out.clear();
    }
    std::fclose(f);
    return true;
}

std::string_view trim_sv(std::string_view sv) noexcept {
    while (!sv.empty() && (sv.front() == ' ' || sv.front() == '\t' || sv.front() == '\r')) sv.remove_prefix(1);
    while (!sv.empty() && (sv.back() == ' ' || sv.back() == '\t' || sv.back() == '\r')) sv.remove_suffix(1);
    return sv;
}

template <typename Fn>
void for_each_line(std::string_view content, Fn&& fn) {
    size_t pos = 0;
    while (pos < content.size()) {
        size_t nl = content.find('\n', pos);
        if (nl == std::string_view::npos) nl = content.size();
        std::string_view line = trim_sv(content.substr(pos, nl - pos));
        pos = nl + 1;
        if (line.empty() || line.front() == '#' || line.front() == ';') continue;
        fn(line);
    }
}

size_t split_pipes(std::string_view line, std::string_view* out_cols, size_t max_cols) noexcept {
    size_t count = 0;
    size_t pos = 0;
    while (count + 1 < max_cols) {
        size_t bar = line.find('|', pos);
        if (bar == std::string_view::npos) break;
        out_cols[count++] = trim_sv(line.substr(pos, bar - pos));
        pos = bar + 1;
    }
    if (count < max_cols) {
        out_cols[count++] = trim_sv(line.substr(pos));
    }
    return count;
}

uint64_t parse_hex_u64(std::string_view sv, bool* ok = nullptr) noexcept {
    if (ok) *ok = false;
    if (sv.size() >= 2 && sv[0] == '0' && (sv[1] == 'x' || sv[1] == 'X')) sv.remove_prefix(2);
    if (sv.empty()) return 0;
    uint64_t val = 0;
    for (char c : sv) {
        uint64_t d = 0;
        if (c >= '0' && c <= '9') d = static_cast<uint64_t>(c - '0');
        else if (c >= 'a' && c <= 'f') d = static_cast<uint64_t>(10 + (c - 'a'));
        else if (c >= 'A' && c <= 'F') d = static_cast<uint64_t>(10 + (c - 'A'));
        else return 0;
        val = (val << 4) | d;
    }
    if (ok) *ok = true;
    return val;
}

float parse_f32(std::string_view sv) noexcept {
    if (sv.empty()) return 0.0f;
    char buf[48]{};
    const size_t n = sv.size() < sizeof(buf) - 1 ? sv.size() : sizeof(buf) - 1;
    std::memcpy(buf, sv.data(), n);
    buf[n] = '\0';
    return std::strtof(buf, nullptr);
}

void parse_size_triplet(std::string_view sv, float& x, float& y, float& z) noexcept {
    size_t c1 = sv.find(',');
    if (c1 == std::string_view::npos) return;
    size_t c2 = sv.find(',', c1 + 1);
    if (c2 == std::string_view::npos) return;
    x = parse_f32(sv.substr(0, c1));
    y = parse_f32(sv.substr(c1 + 1, c2 - c1 - 1));
    z = parse_f32(sv.substr(c2 + 1));
}

void add_to_group(
    std::vector<CategoryGroup>& groups,
    std::unordered_map<std::string, size_t>& group_map,
    const std::string& cat,
    size_t entry_idx) {
    auto it = group_map.find(cat);
    if (it == group_map.end()) {
        const size_t gi = groups.size();
        group_map.emplace(cat, gi);
        CategoryGroup g;
        g.name = cat;
        g.indices.push_back(entry_idx);
        groups.push_back(std::move(g));
    } else {
        groups[it->second].indices.push_back(entry_idx);
    }
}
} // namespace

bool CatalogLoader::load_all() {
    return load_all(paths::assets_dir() / L"catalogs");
}

bool CatalogLoader::load_all(const std::filesystem::path& catalogs_dir) {
    vehicles_.clear();
    vehicle_cats_.clear();
    peds_.clear();
    ped_cats_.clear();
    props_.clear();
    prop_cats_.clear();
    weapons_.clear();
    locations_.clear();
    location_regions_.clear();
    scenarios_.clear();

    const bool ok_v = load_vehicles(catalogs_dir / L"vehicles.txt");
    const bool ok_p = load_peds(catalogs_dir / L"peds.txt");
    const bool ok_o = load_props(catalogs_dir / L"props.txt");
    const bool ok_w = load_weapons(catalogs_dir / L"weapons.txt");
    const bool ok_l = load_locations(catalogs_dir / L"locations.txt");
    load_scenarios(catalogs_dir / L"scenarios.txt");

    loaded_ = ok_v || ok_p || ok_o || ok_w || ok_l;
    NVI_LOG_INFO("CatalogLoader: loaded %zu vehicles (%zu cats), %zu peds (%zu cats), %zu props (%zu cats), %zu weapons, %zu locations (%zu regions)",
                 vehicles_.size(), vehicle_cats_.size(),
                 peds_.size(), ped_cats_.size(),
                 props_.size(), prop_cats_.size(),
                 weapons_.size(),
                 locations_.size(), location_regions_.size());
    return loaded_;
}

bool CatalogLoader::load_vehicles(const std::filesystem::path& file) {
    std::string raw;
    if (!read_entire_file(file, raw)) return false;
    vehicles_.reserve(380);
    std::unordered_map<std::string, size_t> gmap;

    for_each_line(raw, [&](std::string_view line) {
        std::string_view cols[4]{};
        const size_t n = split_pipes(line, cols, 4);
        if (n < 2 || cols[0].empty() || cols[1].empty()) return;

        VehicleCatalogEntry e;
        e.category.assign(cols[0]);
        e.model.assign(cols[1]);
        e.display_name = e.model;
        e.hash = hash::murmur3_model64(e.model);

        for (size_t i = 2; i < n; ++i) {
            if (cols[i].size() >= 3 && cols[i][0] == '0' && (cols[i][1] == 'x' || cols[i][1] == 'X')) {
                bool ok = false;
                const uint64_t parsed = parse_hex_u64(cols[i], &ok);
                if (ok && parsed != 0) e.hash = parsed;
            } else {
                const size_t np = cols[i].find("name=");
                if (np != std::string_view::npos) {
                    std::string_view after = cols[i].substr(np + 5);
                    const size_t semi = after.find(';');
                    if (semi != std::string_view::npos) after = after.substr(0, semi);
                    after = trim_sv(after);
                    if (!after.empty()) e.display_name.assign(after);
                }
            }
        }
        const size_t idx = vehicles_.size();
        add_to_group(vehicle_cats_, gmap, e.category, idx);
        vehicles_.push_back(std::move(e));
    });
    return !vehicles_.empty();
}

bool CatalogLoader::load_peds(const std::filesystem::path& file) {
    std::string raw;
    if (!read_entire_file(file, raw)) return false;
    peds_.reserve(2400);
    std::unordered_map<std::string, size_t> gmap;

    for_each_line(raw, [&](std::string_view line) {
        std::string_view cols[3]{};
        const size_t n = split_pipes(line, cols, 3);
        if (n < 2 || cols[0].empty() || cols[1].empty()) return;
        PedCatalogEntry e;
        e.category.assign(cols[0]);
        e.model.assign(cols[1]);
        e.hash = hash::murmur3_model64(e.model);
        if (n >= 3 && cols[2].size() >= 3 && cols[2][0] == '0' && (cols[2][1] == 'x' || cols[2][1] == 'X')) {
            bool ok = false;
            const uint64_t h = parse_hex_u64(cols[2], &ok);
            if (ok && h != 0) e.hash = h;
        }
        const size_t idx = peds_.size();
        add_to_group(ped_cats_, gmap, e.category, idx);
        peds_.push_back(std::move(e));
    });
    return !peds_.empty();
}

bool CatalogLoader::load_props(const std::filesystem::path& file) {
    std::string raw;
    if (!read_entire_file(file, raw)) return false;
    props_.reserve(15200);
    std::unordered_map<std::string, size_t> gmap;

    for_each_line(raw, [&](std::string_view line) {
        std::string_view cols[5]{};
        const size_t n = split_pipes(line, cols, 5);
        if (n < 2 || cols[0].empty() || cols[1].empty()) return;
        PropCatalogEntry e;
        e.category.assign(cols[0]);
        e.model.assign(cols[1]);
        e.hash = hash::murmur3_model64(e.model);
        if (n >= 3) {
            parse_size_triplet(cols[2], e.sx, e.sy, e.sz);
        }
        const size_t idx = props_.size();
        add_to_group(prop_cats_, gmap, e.category, idx);
        props_.push_back(std::move(e));
    });
    return !props_.empty();
}

bool CatalogLoader::load_weapons(const std::filesystem::path& file) {
    std::string raw;
    if (!read_entire_file(file, raw)) return false;
    weapons_.reserve(320);

    for_each_line(raw, [&](std::string_view line) {
        std::string_view cols[2]{};
        const size_t n = split_pipes(line, cols, 2);
        if (n < 2 || cols[0].empty() || cols[1].empty()) return;
        bool ok = false;
        const uint64_t h = parse_hex_u64(cols[0], &ok);
        if (!ok || h == 0) return;
        WeaponCatalogEntry e;
        e.hash = static_cast<uint32_t>(h & 0xFFFFFFFFULL);
        e.name.assign(cols[1]);
        weapons_.push_back(std::move(e));
    });
    return !weapons_.empty();
}

bool CatalogLoader::load_locations(const std::filesystem::path& file) {
    std::string raw;
    if (!read_entire_file(file, raw)) return false;
    locations_.reserve(1500);
    std::unordered_map<std::string, size_t> gmap;

    for_each_line(raw, [&](std::string_view line) {
        std::string_view cols[10]{};
        const size_t n = split_pipes(line, cols, 10);
        if (n < 9) return;
        LocationCatalogEntry e;
        e.id.assign(cols[0]);
        e.x = parse_f32(cols[1]);
        e.y = parse_f32(cols[2]);
        e.z = parse_f32(cols[3]);
        e.region.assign(cols[4].empty() ? std::string_view("Leonida") : cols[4]);
        e.district.assign(cols[5]);
        e.category.assign(cols[6]);
        e.name.assign(cols[8].empty() ? cols[0] : cols[8]);
        if (n >= 10) e.area.assign(cols[9]);
        const size_t idx = locations_.size();
        add_to_group(location_regions_, gmap, e.region, idx);
        locations_.push_back(std::move(e));
    });
    return !locations_.empty();
}

bool CatalogLoader::load_scenarios(const std::filesystem::path& file) {
    std::string raw;
    if (!read_entire_file(file, raw)) return false;
    for_each_line(raw, [&](std::string_view line) {
        std::string_view cols[2]{};
        const size_t n = split_pipes(line, cols, 2);
        if (n < 2 || cols[0].empty() || cols[1].empty()) return;
        bool ok = false;
        const uint64_t h = parse_hex_u64(cols[1], &ok);
        ScenarioCatalogEntry e;
        e.label.assign(cols[0]);
        e.hash = ok ? static_cast<uint32_t>(h & 0xFFFFFFFFULL) : hash::joaat32(cols[1]);
        if (e.hash != 0) scenarios_.push_back(std::move(e));
    });
    return true;
}

} // namespace nvi::data
