// Copyright (c) 2026 BigEnd. All Rights Reserved.
// Proprietary and confidential. Unauthorized copying, modification, redistribution,
// or use for AI/ML training, scraping, or automated code copying is strictly prohibited.

#include "common/feature_registry.hpp"
#include "common/hash.hpp"
#include "common/i18n.hpp"
#include "common/ini_config.hpp"
#include "common/logger.hpp"
#include "common/paths.hpp"
#include "common/simple_json.hpp"
#include "core/fiber_scheduler.hpp"
#include "core/macro_engine.hpp"
#include "core/native_invoker.hpp"
#include "core/online_guard.hpp"
#include "core/pattern_scanner.hpp"
#include "core/pe_scanner.hpp"
#include "core/plugin_manager.hpp"
#include "data/catalog_loader.hpp"
#include "input/input_manager.hpp"
#include "input/nav_decoder.hpp"
#include "modules/creator_module.hpp"
#include "modules/inspector_module.hpp"
#include "modules/mission_module.hpp"
#include "modules/player_module.hpp"
#include "modules/root_menu.hpp"
#include "modules/vehicle_options_module.hpp"
#include "modules/vehicle_spawn_module.hpp"
#include "modules/visuals_module.hpp"
#include "render/hdr_math.hpp"
#include "render/theme.hpp"

#include <windows.h>
#include <cassert>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

namespace {

int g_failures = 0;

#define NVI_CHECK(cond, msg)                                                                   \
    do {                                                                                       \
        if (!(cond)) {                                                                         \
            std::fprintf(stderr, "[FAIL] %s:%d: %s (%s)\n", __FILE__, __LINE__, #cond, (msg)); \
            ++g_failures;                                                                      \
        } else {                                                                               \
            std::printf("[PASS] %s\n", (msg));                                                 \
        }                                                                                      \
    } while (0)

void test_hashes() {
    using namespace nvi::hash;
    NVI_CHECK(joaat32("player_lucia") == 0xD058819Fu, "joaat32 player_lucia");
    NVI_CHECK(joaat32("PLAYER_LUCIA") == 0xD058819Fu, "joaat32 case-insensitive");
    NVI_CHECK(murmur3_model64("banshee") == 0x4892BE1F9E76DE37ULL, "murmur3_model64 banshee");
    NVI_CHECK(murmur3_model64("BANSHEE") == 0x4892BE1F9E76DE37ULL, "murmur3_model64 case-insensitive");
    NVI_CHECK(murmur3_model64("cheetah2") == 0xA7F6AF9F0637077CULL, "murmur3_model64 cheetah2");
    NVI_CHECK(murmur3_model64("a_c_alligator_01") == 0xE16499EB1B7A6734ULL, "murmur3_model64 alligator");
    NVI_CHECK(murmur3_model64("coquette4") == 0x96F79E5E3405B7E9ULL, "murmur3_model64 coquette4");
}

void test_pe_scanner() {
    using namespace nvi::core;
    // Allocate a synthetic MEM_PRIVATE PE32+ header in memory matching profile 1.0.2.1
    void* mem = VirtualAlloc(nullptr, 8192, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    NVI_CHECK(mem != nullptr, "VirtualAlloc synthetic PE region");
    if (!mem) return;

    // Put a PAGE_NOACCESS guard page right after the first page to verify SEH safety
    DWORD old_prot = 0;
    VirtualProtect(static_cast<uint8_t*>(mem) + 4096, 4096, PAGE_NOACCESS, &old_prot);

    auto* dos = static_cast<IMAGE_DOS_HEADER*>(mem);
    dos->e_magic = IMAGE_DOS_SIGNATURE;
    dos->e_lfanew = 0x80;

    auto* nt = reinterpret_cast<IMAGE_NT_HEADERS64*>(static_cast<uint8_t*>(mem) + 0x80);
    nt->Signature = IMAGE_NT_SIGNATURE;
    nt->FileHeader.TimeDateStamp = 0x6AF783D4u;
    nt->OptionalHeader.Magic = IMAGE_NT_OPTIONAL_HDR64_MAGIC;
    nt->OptionalHeader.SizeOfImage = 184995840u;

    std::vector<BuildProfile> profiles;
    BuildProfile prof;
    prof.build_id = "1.0.2.1-test";
    prof.pe_image_size = 184995840u;
    prof.coff_timestamp = 0x6AF783D4u;
    profiles.push_back(prof);

    const auto match = PeScanner::scan_for_profile(profiles);
    NVI_CHECK(match.found && match.base_address == reinterpret_cast<uintptr_t>(mem), "PeScanner finds MEM_PRIVATE PE safely");

    VirtualFree(mem, 0, MEM_RELEASE);
}

void test_pattern_scanner() {
    using namespace nvi::core;
    std::vector<uint8_t> buf(256, 0x90);
    // Put an instruction sequence at offset 97 (crosses 32-byte AVX2 lanes):
    // 48 8B 05 <rel32 = +16> 48 85 C0, target at 97 + 7 + 16 = 120 -> 41 57 41 56
    buf[97] = 0x48; buf[98] = 0x8B; buf[99] = 0x05;
    const int32_t disp = 16;
    std::memcpy(&buf[100], &disp, 4);
    buf[104] = 0x48; buf[105] = 0x85; buf[106] = 0xC0;
    buf[120] = 0x41; buf[121] = 0x57; buf[122] = 0x41; buf[123] = 0x56;

    auto pat = PatternScanner::compile("48 8B 05 ?? ?? ?? ?? 48 85 C0");
    NVI_CHECK(pat.has_value(), "PatternScanner compile wildcard");
    auto hit = PatternScanner::scan_buffer(buf.data(), buf.size(), *pat);
    NVI_CHECK(hit.has_value() && *hit == reinterpret_cast<uintptr_t>(buf.data() + 97), "PatternScanner AVX2 exact hit");

    std::vector<uint8_t> expect_ok{0x41, 0x57, 0x41, 0x56};
    std::vector<uint8_t> expect_bad{0xCC, 0xCC};
    auto target_ok = PatternScanner::resolve_rel32(*hit, 3, &expect_ok);
    auto target_bad = PatternScanner::resolve_rel32(*hit, 3, &expect_bad);
    NVI_CHECK(target_ok.has_value() && *target_ok == reinterpret_cast<uintptr_t>(buf.data() + 120), "rel32 target resolved");
    NVI_CHECK(!target_bad.has_value(), "rel32 rejects mismatched prologue");
}

void faulting_dummy_handler(void*) {
    volatile int* bad = nullptr;
    *bad = 42; // Deliberate ACCESS_VIOLATION to test /EHa SEH quarantine
}

void valid_echo_handler(void* raw_ctx) {
    struct Scr {
        uint64_t* ret;
        uint32_t argc;
        uint32_t pad0;
        uint64_t* args;
    };
    auto* s = static_cast<Scr*>(raw_ctx);
    s->ret[0] = s->args[0];
    s->ret[1] = s->args[1];
}

void test_invoker_and_seh() {
    using namespace nvi::rage;
    NativeCallContext ctx{};
    for (int i = 0; i < 16; ++i) {
        NVI_CHECK(ctx.push_handle(EntityHandle{1, 2}), "push_handle within capacity");
    }
    NVI_CHECK(!ctx.overflowed, "32 cells not overflowed");
    NVI_CHECK(!ctx.push_u64(99) && ctx.overflowed, "NativeCallContext rejects >32 arg cells");

    NativeInvoker inv;
    inv.configure(InvokeBackend::StandaloneRva, 0, nullptr);
    constexpr uint64_t kFaultHash = 0x1111222233334444ULL;
    constexpr uint64_t kEchoHash = 0x5555666677778888ULL;
    inv.register_direct_handler(kFaultHash, &faulting_dummy_handler);
    inv.register_direct_handler(kEchoHash, &valid_echo_handler);

    ctx.reset();
    ctx.push_handle(EntityHandle{0xAABBCCDDULL, 0x11223344ULL});
    NVI_CHECK(inv.invoke_guarded(kEchoHash, ctx), "16-byte EntityHandle echo call succeeded");
    NVI_CHECK(ctx.result_handle() == (EntityHandle{0xAABBCCDDULL, 0x11223344ULL}), "16-byte EntityHandle roundtrip intact");

    // Deliberately invoke faulting native and confirm SEH catches & quarantines it
    ctx.reset();
    NVI_CHECK(!inv.invoke_guarded(kFaultHash, ctx), "SEH caught faulting native without crash");
    NVI_CHECK(inv.is_quarantined(kFaultHash), "Faulting native quarantined");

    // Denylist check
    ctx.reset();
    NVI_CHECK(!inv.invoke_guarded(0xE9E059751754C3C4ULL, ctx), "Denylisted native blocked");
}

void test_fiber_scheduler() {
    nvi::core::FiberScheduler fs;
    fs.init_on_script_thread();
    int stage = 0;
    fs.spawn_job("fiber_test", [&]() {
        stage = 1;
        fs.yield_ms(20);
        stage = 2;
    });
    for (int i = 0; i < 15 && stage < 2; ++i) {
        fs.tick(0.016);
        Sleep(10);
    }
    NVI_CHECK(stage == 2, "FiberScheduler ran multi-tick job with yield_ms");
    fs.shutdown();
}

void test_hdr_math() {
    using namespace nvi::render;
    const auto pq_black = srgb_to_hdr10_pq(0.0f, 0.0f, 0.0f, 203.0f);
    const auto pq_white = srgb_to_hdr10_pq(1.0f, 1.0f, 1.0f, 203.0f);
    NVI_CHECK(pq_black[0] == 0.0f && pq_black[1] == 0.0f && pq_black[2] == 0.0f, "HDR10 PQ black == 0");
    // 203 nits on ST.2084 10000-nit scale ~= 0.580688
    NVI_CHECK(std::fabs(pq_white[0] - 0.580688f) < 0.002f, "HDR10 PQ 203-nit white ~= 0.5807");

    const auto sc_80 = srgb_to_scrgb(1.0f, 1.0f, 1.0f, 80.0f);
    const auto sc_203 = srgb_to_scrgb(1.0f, 1.0f, 1.0f, 203.0f);
    NVI_CHECK(std::fabs(sc_80[0] - 1.0f) < 0.0001f, "scRGB 80-nit white == 1.0");
    NVI_CHECK(std::fabs(sc_203[0] - 2.5375f) < 0.001f, "scRGB 203-nit white == 2.5375");
}

void test_i18n_and_paths() {
    std::string test_root = "d:\\NativeVI\\NativeVI";
    if (const char* env_root = std::getenv("NATIVEVI_TEST_ROOT")) {
        test_root = env_root;
    }
    std::wstring temp_user = (std::filesystem::temp_directory_path() / L"NativeVI_TestUser").wstring();
    std::error_code ec;
    std::filesystem::remove_all(temp_user, ec);
    SetEnvironmentVariableW(L"NATIVEVI_USER_DIR", temp_user.c_str());

    nvi::paths::init(std::filesystem::path(test_root));
    nvi::i18n::refresh_locales();

    NVI_CHECK(nvi::i18n::active_locale_code() == "en-US", "Default locale is en-US");
    NVI_CHECK(std::string(nvi::i18n::tr("menu.player")) == "Player", "en-US translation resolves");
    NVI_CHECK(nvi::i18n::set_active_locale("pl-PL"), "Switch locale to pl-PL");
    NVI_CHECK(std::string(nvi::i18n::tr("menu.world")) == "\xC5\x9Awiat", "pl-PL UTF-8 Polish characters resolve");

    // Dynamic community locale JSON with missing key fallback to en-US
    const auto custom_path = nvi::paths::user_data_root() / L"locales" / L"de-DE.json";
    nvi::json::write_file(custom_path, nvi::json::parse(R"JSON({
        "code": "de-DE",
        "display_name": "Deutsch (Test)",
        "strings": { "menu.player": "Spieler" }
    })JSON").value());
    nvi::i18n::refresh_locales();
    NVI_CHECK(nvi::i18n::set_active_locale("de-DE"), "Custom community locale discovered dynamically");
    NVI_CHECK(std::string(nvi::i18n::tr("menu.player")) == "Spieler", "Custom locale key resolves");
    NVI_CHECK(std::string(nvi::i18n::tr("menu.world")) == "World", "Missing key falls back to en-US");

    std::filesystem::remove_all(temp_user, ec);
}

std::vector<std::string> read_pe_exports(const std::filesystem::path& path) {
    std::vector<std::string> out;
    FILE* f = _wfopen(path.c_str(), L"rb");
    if (!f) return out;
    std::fseek(f, 0, SEEK_END);
    const long sz = std::ftell(f);
    std::fseek(f, 0, SEEK_SET);
    std::vector<uint8_t> b(static_cast<size_t>(sz));
    std::fread(b.data(), 1, b.size(), f);
    std::fclose(f);

    if (b.size() < 0x100) return out;
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(b.data());
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return out;
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(b.data() + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) return out;

    const DWORD exp_rva = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT].VirtualAddress;
    if (!exp_rva) return out;

    const auto* sec = IMAGE_FIRST_SECTION(nt);
    auto rva_to_off = [&](DWORD rva) -> DWORD {
        for (WORD i = 0; i < nt->FileHeader.NumberOfSections; ++i) {
            const DWORD va = sec[i].VirtualAddress;
            const DWORD span = std::max(sec[i].Misc.VirtualSize, sec[i].SizeOfRawData);
            if (rva >= va && rva < va + span) {
                return rva - va + sec[i].PointerToRawData;
            }
        }
        return 0;
    };

    const DWORD eo = rva_to_off(exp_rva);
    const auto* dir = reinterpret_cast<const IMAGE_EXPORT_DIRECTORY*>(b.data() + eo);
    const DWORD names_off = rva_to_off(dir->AddressOfNames);
    const auto* names = reinterpret_cast<const DWORD*>(b.data() + names_off);
    for (DWORD i = 0; i < dir->NumberOfNames; ++i) {
        const DWORD no = rva_to_off(names[i]);
        out.emplace_back(reinterpret_cast<const char*>(b.data() + no));
    }
    return out;
}

void test_built_pe_exports() {
    const char* bin_dir_env = std::getenv("NATIVEVI_BIN_DIR");
    if (!bin_dir_env) return;
    std::filesystem::path dir(bin_dir_env);

    const auto ver_exp = read_pe_exports(dir / L"version.dll");
    NVI_CHECK(ver_exp.size() == 17, "version.dll exports all 17 Version API symbols");

    const auto xi_exp = read_pe_exports(dir / L"xinput1_4.dll");
    NVI_CHECK(xi_exp.size() == 7, "xinput1_4.dll exports all 7 XInput symbols");

    const auto asi_exp = read_pe_exports(dir / L"NativeVI.asi");
    auto has = [](const std::vector<std::string>& v, const char* s) {
        return std::find(v.begin(), v.end(), s) != v.end();
    };
    NVI_CHECK(has(asi_exp, "InitializeASI") && has(asi_exp, "vise_plugin_init") && has(asi_exp, "vise_plugin_shutdown"),
              "NativeVI.asi exports InitializeASI + VISE ABI entrypoints");

    const auto core_exp = read_pe_exports(dir / L"NativeVI_Core.dll");
    NVI_CHECK(has(core_exp, "nvi_core_init") && has(core_exp, "nvi_core_shutdown"),
              "NativeVI_Core.dll exports nvi_core_init/shutdown");
}

void test_numpad_nav_decoder() {
    using namespace nvi::input;
    // NumLock ON (VK_NUMPAD* VKs with extended=false and hardware scan codes)
    NVI_CHECK(decode_menu_nav_key(VK_NUMPAD8, 0x48, false, false) == NavEvent::Up, "Numpad 8 NumLock ON -> Up");
    NVI_CHECK(decode_menu_nav_key(VK_NUMPAD2, 0x50, false, false) == NavEvent::Down, "Numpad 2 NumLock ON -> Down");
    NVI_CHECK(decode_menu_nav_key(VK_NUMPAD4, 0x4B, false, false) == NavEvent::Left, "Numpad 4 NumLock ON -> Left");
    NVI_CHECK(decode_menu_nav_key(VK_NUMPAD6, 0x4D, false, false) == NavEvent::Right, "Numpad 6 NumLock ON -> Right");
    NVI_CHECK(decode_menu_nav_key(VK_NUMPAD5, 0x4C, false, false) == NavEvent::Select, "Numpad 5 NumLock ON -> Select");
    NVI_CHECK(decode_menu_nav_key(VK_NUMPAD0, 0x52, false, false) == NavEvent::Back, "Numpad 0 NumLock ON -> Back");
    NVI_CHECK(decode_menu_nav_key(VK_SUBTRACT, 0x4A, false, false) == NavEvent::Back, "Numpad - -> Back");

    // NumLock OFF (Windows turns Numpad 5 into VK_CLEAR, 0 into VK_INSERT, arrows stay extended=false)
    NVI_CHECK(decode_menu_nav_key(VK_UP,     0x48, false, false) == NavEvent::Up, "Numpad 8 NumLock OFF -> Up");
    NVI_CHECK(decode_menu_nav_key(VK_DOWN,   0x50, false, false) == NavEvent::Down, "Numpad 2 NumLock OFF -> Down");
    NVI_CHECK(decode_menu_nav_key(VK_LEFT,   0x4B, false, false) == NavEvent::Left, "Numpad 4 NumLock OFF -> Left");
    NVI_CHECK(decode_menu_nav_key(VK_RIGHT,  0x4D, false, false) == NavEvent::Right, "Numpad 6 NumLock OFF -> Right");
    NVI_CHECK(decode_menu_nav_key(VK_CLEAR,  0x4C, false, false) == NavEvent::Select, "Numpad 5 (VK_CLEAR) NumLock OFF -> Select");
    NVI_CHECK(decode_menu_nav_key(VK_INSERT, 0x52, false, false) == NavEvent::Back, "Numpad 0 (VK_INSERT) NumLock OFF -> Back");

    // Repeat suppression on discrete actions vs continuous scroll on Up/Down
    NVI_CHECK(decode_menu_nav_key(VK_NUMPAD5, 0x4C, false, true) == NavEvent::None, "Numpad 5 repeat suppressed");
    NVI_CHECK(decode_menu_nav_key(VK_RETURN,  0x1C, false, true) == NavEvent::None, "Enter repeat suppressed");
    NVI_CHECK(decode_menu_nav_key(VK_BACK,    0x0E, false, true) == NavEvent::None, "Backspace repeat suppressed");
    NVI_CHECK(decode_menu_nav_key(VK_UP,      0x48, true,  true) == NavEvent::Up,   "Arrow Up repeat allowed");
}

void test_catalogs_and_root_menu() {
    const char* root_env = std::getenv("NATIVEVI_TEST_ROOT");
    if (root_env) {
        std::filesystem::path cat_dir = std::filesystem::path(root_env) / L"assets" / L"catalogs";
        nvi::data::CatalogLoader loader;
        const auto t0 = std::chrono::steady_clock::now();
        const bool ok = loader.load_all(cat_dir);
        const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                            std::chrono::steady_clock::now() - t0)
                            .count();

        NVI_CHECK(ok, "CatalogLoader loaded permissive catalogs");
        NVI_CHECK(loader.vehicles().size() >= 320, "CatalogLoader vehicles >= 320");
        NVI_CHECK(loader.peds().size() >= 2300, "CatalogLoader peds >= 2300");
        NVI_CHECK(loader.props().size() >= 15000, "CatalogLoader props >= 15000");
        NVI_CHECK(loader.weapons().size() >= 280, "CatalogLoader weapons >= 280");
        NVI_CHECK(loader.locations().size() >= 1400, "CatalogLoader locations >= 1400");
        NVI_CHECK(ms < 250, "CatalogLoader load time < 250ms");
    }

    // Verify exact 11 Main Menu items in exact user-specified order (and no Search/Favourites on root)
    nvi::FeatureRegistry reg;
    nvi::modules::register_root_menu(reg);

    bool dyn_called = false;
    reg.register_dynamic_page("dyn_test", [&]() {
        dyn_called = true;
        return std::vector<nvi::FeatureItem>{
            nvi::FeatureItem{"dyn.item1", "dyn_test", "Dyn1", "Desc", nvi::FeatureKind::Action}
        };
    });
    NVI_CHECK(reg.items_for_page("dyn_test").size() == 1 && dyn_called, "FeatureRegistry dynamic virtual page");

    bool tog_a = true;
    reg.register_page({"player", "root", "menu.player"});
    reg.register_item({"player.t", "player", "T", "D", nvi::FeatureKind::Toggle, nvi::FeatureFlag::None,
        0.f, 1.f, 1.f, "", [&]() { return tog_a ? 1.f : 0.f; }, [&](float v) { tog_a = v > 0.5f; }});
    NVI_CHECK(reg.page_has_active_toggle("player"), "page_has_active_toggle detects active toggle");
    reg.turn_everything_off();
    NVI_CHECK(!tog_a && !reg.page_has_active_toggle("player"), "turn_everything_off disables toggles");

    const auto root_items = reg.items_for_page("root");
    const std::vector<std::string> expected_pages = {
        "player", "teleport", "weapons", "veh_spawn", "veh_options",
        "wardrobe", "animations", "peds", "inspector", "world",
        "visuals", "mission", "creator", "settings"
    };
    bool order_ok = (root_items.size() == expected_pages.size());
    for (size_t i = 0; order_ok && i < expected_pages.size(); ++i) {
        if (root_items[i].target_page_id != expected_pages[i]) order_ok = false;
    }
    NVI_CHECK(order_ok, "Root Main Menu matches exact 14-category order");

    // MockPreview spawner bridge
    nvi::rage::NativeInvoker inv;
    inv.configure(nvi::rage::InvokeBackend::MockPreview, 0, nullptr);
    nvi::rage::EntityHandle vh{}, ph{}, oh{};
    NVI_CHECK(inv.spawn_vehicle(0x4892BE1F9E76DE37ULL, {}, 0.f, vh) && vh.valid(), "NativeInvoker::spawn_vehicle mock");
    NVI_CHECK(inv.spawn_ped(0xE16499EB1B7A6734ULL, {}, 0.f, ph) && ph.valid(), "NativeInvoker::spawn_ped mock");
    NVI_CHECK(inv.spawn_object(0x12345678ULL, {}, oh) && oh.valid(), "NativeInvoker::spawn_object mock");
}

void test_search_persistence_macros_and_plugins() {
    nvi::FeatureRegistry reg;
    reg.register_page({"player", "root", "menu.player"});
    bool persist_tog = false;
    float persist_slider = 1.0f;
    reg.register_item({"player.god_mode", "player", "God Mode", "Desc", nvi::FeatureKind::Toggle,
        nvi::FeatureFlag::Persistable, 0.f, 1.f, 1.f, "",
        [&]() { return persist_tog ? 1.f : 0.f; },
        [&](float v) { persist_tog = v > 0.5f; }});
    reg.register_item({"player.noclip_speed", "player", "Speed", "Desc", nvi::FeatureKind::FloatSlider,
        nvi::FeatureFlag::Persistable, 5.f, 150.f, 5.f, "",
        [&]() { return persist_slider; },
        [&](float v) { persist_slider = v; }});

    // Search provider test
    reg.register_search_provider("sample_cat", [](std::string_view q, std::vector<nvi::FeatureItem>& out, size_t max_add) {
        if (max_add > 0 && q == "banshee") {
            out.push_back(nvi::FeatureItem{"vspawn.m_banshee", "veh_spawn", "Banshee", "banshee", nvi::FeatureKind::Action});
        }
    });
    const auto hits = reg.search("banshee");
    NVI_CHECK(hits.size() == 1 && hits[0].id == "vspawn.m_banshee", "FeatureRegistry search provider finds catalog hit");

    // Persistence roundtrip test
    persist_tog = true;
    persist_slider = 45.0f;
    const auto tmp_json = std::filesystem::temp_directory_path() / L"nativevi_test_persist.json";
    reg.save_persisted_state(tmp_json);
    persist_tog = false;
    persist_slider = 10.0f;
    reg.load_persisted_state(tmp_json);
    std::error_code ec;
    std::filesystem::remove(tmp_json, ec);
    NVI_CHECK(persist_tog && std::fabs(persist_slider - 45.0f) < 0.01f, "FeatureRegistry persisted options roundtrip");

    // MacroEngine test
    if (const char* root_env = std::getenv("NATIVEVI_TEST_ROOT")) {
        nvi::core::MacroEngine macros;
        const bool ok_m = macros.load_from_dir(std::filesystem::path(root_env) / L"assets" / L"macros");
        NVI_CHECK(ok_m && macros.macros().size() >= 3, "MacroEngine loaded >= 3 starter .nvi macros");
        persist_tog = false;
        nvi::core::FiberScheduler fibers;
        fibers.init_on_script_thread();
        // Run god_cruise macro (sets player.god_mode = 1.0)
        size_t god_idx = 0;
        const auto mlist = macros.macros();
        for (size_t i = 0; i < mlist.size(); ++i) {
            if (mlist[i].id == "god_cruise") { god_idx = i; break; }
        }
        macros.execute_macro(god_idx, &reg, &fibers);
        fibers.tick(0.016);
        fibers.shutdown();
        NVI_CHECK(persist_tog, "MacroEngine executed .nvi macro and updated FeatureRegistry");
    }

    // PluginManager C-ABI load + tick + shutdown test with compiled nativevi_chaos.dll
    if (const char* bin_dir = std::getenv("NATIVEVI_BIN_DIR")) {
        nvi::rage::NativeInvoker inv;
        inv.configure(nvi::rage::InvokeBackend::MockPreview, 0, nullptr);
        nvi::core::OnlineGuard online;
        nvi::core::PluginManager pm;
        pm.init(&reg, &inv, &online);
        const size_t n_plug = pm.load_from_dir(std::filesystem::path(bin_dir) / L"plugins");
        NVI_CHECK(n_plug >= 1 && !pm.loaded_plugins().empty(), "PluginManager loaded nativevi_chaos.dll cleanly");
        pm.tick(0.016);
        pm.shutdown();
        NVI_CHECK(pm.loaded_plugins().empty(), "PluginManager shut down cleanly");
    }
}

void test_host_layer_and_input_gate() {
    using namespace nvi::input;
    NVI_CHECK(InputManager::detect_host_layer_from_path(L"C:\\Games\\Nerr-Windows-x64\\runtime\\bin\\larp.exe") == HostLayer::Nerr,
              "detect_host_layer_from_path detects Nerr");
    NVI_CHECK(InputManager::detect_host_layer_from_path(L"D:\\Vodka\\vodka.exe") == HostLayer::Vodka,
              "detect_host_layer_from_path detects Vodka");
    NVI_CHECK(InputManager::detect_host_layer_from_path(L"D:\\MiniXS\\MiniXS.exe") == HostLayer::MiniXS,
              "detect_host_layer_from_path detects MiniXS");
    NVI_CHECK(InputManager::detect_host_layer_from_path(L"D:\\GTA6\\game_scarlett_master.exe") == HostLayer::NativePC,
              "detect_host_layer_from_path detects NativePC");
    NVI_CHECK(InputManager::detect_host_layer_from_path(L"D:\\larp\\bin\\larp.exe") == HostLayer::Larp,
              "detect_host_layer_from_path detects larp");

    InputManager im;
    im.apply_layer_defaults(HostLayer::Nerr);
    NVI_CHECK(im.get_vk(BindAction::ToggleMenu) == VK_F5 && im.get_vk(BindAction::FreeCam) == VK_HOME && im.get_vk(BindAction::CleanRecord) == VK_F8,
              "Nerr defaults avoid F1-F4/F7 conflicts");
    im.apply_layer_defaults(HostLayer::Larp);
    NVI_CHECK(im.get_vk(BindAction::ToggleMenu) == VK_F4 && im.get_vk(BindAction::Noclip) == VK_END,
              "Larp defaults avoid F5/F8 conflicts");
    im.apply_layer_defaults(HostLayer::MiniXS);
    NVI_CHECK(im.get_vk(BindAction::CleanRecord) == VK_F2,
              "MiniXS defaults avoid F1/F3/F10/F12 conflicts");

    // WASD pass-through when menu_keys_only == true
    im.set_menu_keys_only(true);
    const LPARAM w_lp = (0x11LL << 16); // scancode 0x11 ('W')
    const LPARAM down_lp = (0x48LL << 16); // scancode 0x48 (Up)
    NVI_CHECK(!im.handle_wndproc(nullptr, WM_KEYDOWN, 'W', w_lp, true, false, false),
              "WASD passes through to game when menu_keys_only=true");
    NVI_CHECK(im.handle_wndproc(nullptr, WM_KEYDOWN, VK_UP, down_lp, true, false, false),
              "Nav arrows still gated when menu_keys_only=true");
    im.set_menu_keys_only(false);
    NVI_CHECK(im.handle_wndproc(nullptr, WM_KEYDOWN, 'W', w_lp, true, false, false),
              "Full keyboard blocked when menu_keys_only=false");

    // Mouse wheel emits Up / Down nav events
    (void)im.drain_nav_events();
    NVI_CHECK(im.handle_wndproc(nullptr, WM_MOUSEWHEEL, MAKEWPARAM(0, WHEEL_DELTA), 0, true, false, false),
              "WM_MOUSEWHEEL up consumed when menu open");
    NVI_CHECK(im.handle_wndproc(nullptr, WM_MOUSEWHEEL, MAKEWPARAM(0, -WHEEL_DELTA), 0, true, false, false),
              "WM_MOUSEWHEEL down consumed when menu open");
    const auto evs = im.drain_nav_events();
    NVI_CHECK(evs.size() == 2 && evs[0] == NavEvent::Up && evs[1] == NavEvent::Down,
              "WM_MOUSEWHEEL maps to NavEvent Up/Down");
}

void test_vehicle_customs_module() {
    nvi::FeatureRegistry reg;
    nvi::rage::NativeInvoker inv;
    inv.configure(nvi::rage::InvokeBackend::MockPreview, 0, nullptr);
    nvi::core::FiberScheduler fibers;
    fibers.init_on_script_thread();
    nvi::core::OnlineGuard online;
    nvi::input::InputManager input;
    nvi::modules::VehicleOptionsModule vopt;

    nvi::rage::EntityHandle veh{};
    inv.spawn_vehicle(0x4892BE1F9E76DE37ULL, {}, 0.f, veh);
    vopt.init(&reg, &inv, &fibers, &online, &input, nullptr);

    const auto* customs_item = reg.find_item("vopt.customs_sub");
    NVI_CHECK(customs_item != nullptr && nvi::has_flag(customs_item->flags, nvi::FeatureFlag::NewBadge),
              "Vehicle Customs submenu registered with NewBadge");
    NVI_CHECK(reg.find_page("vopt_customs_perf") && reg.find_page("vopt_customs_body") &&
              reg.find_page("vopt_customs_paint") && reg.find_page("vopt_customs_wheels") &&
              reg.find_page("vopt_customs_slots"),
              "All 5 Vehicle Customs submenus exist");

    reg.set_value("vopt.customs.engine", 4.f);
    reg.set_value("vopt.customs.brakes", 3.f);
    reg.set_value("vopt.customs.spoiler", 5.f);
    reg.set_value("vopt.customs.primary_color", 3.f);
    reg.set_value("vopt.customs.nitro_install", 1.f);
    reg.set_value("vopt.customs.extra_1", 1.f);
    vopt.scan_current_vehicle_slots();
    fibers.tick(0.016);

    NVI_CHECK(vopt.engine_stage() == 4 && vopt.brakes_stage() == 3 &&
              vopt.body_part(0) == 5 && vopt.primary_color_idx() == 3 &&
              vopt.nitro_installed() && vopt.extra_enabled(0) &&
              vopt.discovered_slot_count() >= 8,
              "Vehicle Customs upgrades, slot scanner, and RAGE9 +0x28 scrArray decoder work cleanly");

    vopt.apply_paint();
    fibers.tick(0.016);
    vopt.cycle_vehicle_preset(1);
    fibers.tick(0.016);
    vopt.restore_original_paint();
    fibers.tick(0.016);
    NVI_CHECK(vopt.primary_color_idx() == 0 && !inv.is_quarantined(0xCC9674C536710C5CULL),
              "Vehicle Customs paint apply/restore and preset cycle run with zero SEH faults");

    vopt.max_out_performance();
    fibers.tick(0.016);
    NVI_CHECK(vopt.turbo_enabled() && vopt.armor_stage() == 5, "Max Out Performance applies Stage 4/Armor/Turbo");

    vopt.reset_all_mods_to_stock();
    fibers.tick(0.016);
    NVI_CHECK(vopt.engine_stage() == 0 && vopt.body_part(0) == 0 && !vopt.nitro_installed() && !vopt.extra_enabled(0),
              "Reset All Mods to Stock clears all upgrades");

    vopt.shutdown();
    fibers.shutdown();
}

void test_vehicle_spawn_strips_tracker_and_claims() {
    nvi::FeatureRegistry reg;
    nvi::rage::NativeInvoker inv;
    inv.configure(nvi::rage::InvokeBackend::MockPreview, 0, nullptr);
    nvi::core::FiberScheduler fibers;
    fibers.init_on_script_thread();
    nvi::core::OnlineGuard online;
    nvi::modules::VehicleSpawnModule vspawn;
    vspawn.init(&reg, &inv, &fibers, &online, nullptr, nullptr);

    vspawn.spawn_vehicle(nvi::hash::joaat32("thrax"), "Thrax");
    fibers.tick(0.016);
    NVI_CHECK(inv.mock_state().veh_owned_by_player &&
              !inv.mock_state().veh_stolen &&
              !inv.mock_state().veh_has_tracker,
              "Spawned Thrax automatically clears stolen flag, claims ownership, and strips tracker");

    reg.set_value("vspawn.auto_remove_tracker", 0.f);
    vspawn.spawn_vehicle(nvi::hash::joaat32("thrax"), "ThraxTracked");
    fibers.tick(0.016);
    NVI_CHECK(inv.mock_state().veh_owned_by_player &&
              !inv.mock_state().veh_stolen &&
              inv.mock_state().veh_has_tracker,
              "Disabling Auto Remove Tracker leaves factory tracker intact on spawn");
    reg.set_value("vspawn.auto_remove_tracker", 1.f);

    // Verify Remove Tracker and Claim Ownership are separated independent actions in Vehicle Options
    nvi::modules::VehicleOptionsModule vopt;
    nvi::core::OnlineGuard online2;
    nvi::input::InputManager input2;
    vopt.init(&reg, &inv, &fibers, &online2, &input2, nullptr);

    nvi::rage::EntityHandle stolen_veh{};
    inv.spawn_vehicle(nvi::hash::joaat32("thrax"), {}, 0.f, stolen_veh);
    NVI_CHECK(inv.mock_state().veh_has_tracker && inv.mock_state().veh_stolen && !inv.mock_state().veh_owned_by_player,
              "Freshly spawned mock vehicle starts tracked, stolen, and unowned");

    reg.invoke_action("vopt.remove_tracker");
    fibers.tick(0.016);
    NVI_CHECK(!inv.mock_state().veh_has_tracker && inv.mock_state().veh_stolen && !inv.mock_state().veh_owned_by_player,
              "Remove Tracker removes tracker without claiming ownership");

    reg.invoke_action("vopt.claim_ownership");
    fibers.tick(0.016);
    NVI_CHECK(inv.mock_state().veh_owned_by_player && !inv.mock_state().veh_stolen,
              "Claim Ownership sets player ownership and clears stolen state");

    vopt.shutdown();
    fibers.shutdown();
}

void test_inspector_visuals_mission_and_themes() {
    nvi::FeatureRegistry reg;
    nvi::rage::NativeInvoker inv;
    inv.configure(nvi::rage::InvokeBackend::MockPreview, 0, nullptr);
    nvi::core::FiberScheduler fibers;
    fibers.init_on_script_thread();
    nvi::core::OnlineGuard online;
    nvi::input::InputManager input;
    nvi::data::CatalogLoader cats;

    nvi::modules::CreatorModule creator;
    creator.init(&reg, &inv, &fibers, &online, &input, nullptr, &cats);

    nvi::modules::InspectorModule insp;
    insp.init(&reg, &inv, &fibers, &online, nullptr, &cats, &creator);
    reg.set_value("inspector.live_hud", 1.f);
    insp.on_script_tick(0.016);
    const auto tgt = insp.current_target();
    NVI_CHECK(tgt.valid && tgt.model_name == "a_m_y_beach_01", "Inspector raycast acquires MockPreview NPC target");

    const auto tmp_npcs = std::filesystem::temp_directory_path() / L"nativevi_test_saved_npcs.json";
    std::error_code ec;
    std::filesystem::remove(tmp_npcs, ec);
    NVI_CHECK(insp.save_current_target(), "Inspector saves target NPC");
    insp.save_saved_npcs(tmp_npcs);
    insp.clear_saved_npcs();
    insp.load_saved_npcs(tmp_npcs);
    std::filesystem::remove(tmp_npcs, ec);
    NVI_CHECK(insp.saved_npcs().size() == 1 && insp.saved_npcs()[0].name == "a_m_y_beach_01",
              "Saved NPCs JSON roundtrip intact");

    insp.send_target_to_spooner();
    NVI_CHECK(creator.cursor_inspector_active() && creator.placed_count() >= 1,
              "Send Target to 6-DOF Spooner activates Creator cursor inspector");

    // Visuals module
    nvi::modules::VisualsModule vis;
    vis.init(&reg, &inv, &fibers, &online, nullptr);
    reg.set_value("visuals.timecycle", 2.f);
    reg.set_value("visuals.timecycle_strength", 1.35f);
    reg.set_value("visuals.night_vision", 1.f);
    reg.set_value("visuals.fov_override", 1.f);
    reg.set_value("visuals.fov_deg", 85.f);
    fibers.tick(0.016);
    vis.on_script_tick(0.016);
    NVI_CHECK(vis.timecycle_idx() == 2 && std::fabs(vis.timecycle_strength() - 1.35f) < 0.01f &&
              vis.night_vision() && vis.fov_override(),
              "Visuals module applies timecycle, night vision, and FOV");

    // Mission module & diagnostic dump
    nvi::modules::MissionModule miss;
    miss.init(&reg, &inv, &fibers, &online, &input, nullptr, "Preview", "SIM-1.0.2.1");
    reg.set_value("mission.inf_focus", 1.f);
    reg.set_value("mission.relationship", 85.f);
    miss.reveal_full_map();
    fibers.tick(0.016);
    miss.on_script_tick(0.016);
    const auto tmp_diag = std::filesystem::temp_directory_path() / L"nativevi_test_diag.txt";
    std::filesystem::remove(tmp_diag, ec);
    NVI_CHECK(miss.dump_live_diagnostics(tmp_diag) && std::filesystem::exists(tmp_diag, ec),
              "MissionModule writes nativevi_diag.txt cleanly");
    std::filesystem::remove(tmp_diag, ec);

    // JSON ThemeManager
    if (const char* root_env = std::getenv("NATIVEVI_TEST_ROOT")) {
        nvi::paths::init(std::filesystem::path(root_env));
        nvi::render::ThemeManager::refresh_themes();
        const auto themes = nvi::render::ThemeManager::themes();
        NVI_CHECK(themes.size() >= 4, "ThemeManager loaded >= 4 JSON themes");
        NVI_CHECK(nvi::render::ThemeManager::set_active_theme("linear_nord") &&
                  nvi::render::ThemeManager::active_theme_id() == "linear_nord",
                  "ThemeManager switches active JSON theme to linear_nord");
    }

    miss.shutdown();
    vis.shutdown();
    insp.shutdown();
    creator.shutdown();
    fibers.shutdown();
}

void test_input_single_step_and_wallet() {
    using namespace nvi::input;

    // 1. WndProc + poll_gamepad fallback must emit only 1 NavEvent per key press
    InputManager im;
    im.init();
    im.set_gate_state(true, false, false);
    const LPARAM down_lp = (0x50ULL << 16) | (1ULL << 24); // Extended VK_DOWN
    NVI_CHECK(im.handle_wndproc(nullptr, WM_KEYDOWN, VK_DOWN, down_lp, true, false, false),
              "WndProc consumes VK_DOWN when menu open");
    im.poll_gamepad();
    auto navs = im.drain_nav_events();
    NVI_CHECK(navs.size() == 1 && navs[0] == NavEvent::Down,
              "WndProc + poll_gamepad emits exact single Down event (no menu skip)");
    im.handle_wndproc(nullptr, WM_KEYUP, VK_DOWN, down_lp | (1ULL << 30) | (1ULL << 31), true, false, false);
    im.shutdown();

    // 2. PlayerModule wallet & pocket cash actions in MockPreview
    nvi::FeatureRegistry reg;
    nvi::rage::NativeInvoker inv;
    inv.configure(nvi::rage::InvokeBackend::MockPreview, 0, nullptr);
    nvi::core::FiberScheduler fibers;
    fibers.init_on_script_thread();
    nvi::core::OnlineGuard online;
    InputManager player_in;
    player_in.init();

    nvi::modules::PlayerModule player;
    player.init(&reg, &inv, &fibers, &online, &player_in, nullptr);
    player.on_script_tick(0.016);
    NVI_CHECK(inv.mock_state().cash_wallet == 4250, "Mock wallet initialized at $4250");

    // Default preset idx 2 = $100,000
    reg.invoke_action("player.add_wallet_cash", 0);
    fibers.tick(0.016);
    Sleep(75);
    fibers.tick(0.08);
    player.on_script_tick(0.016);
    NVI_CHECK(inv.mock_state().cash_wallet == 104250,
              "Add Wallet Cash increments inventory wallet by $100,000");

    reg.invoke_action("player.add_pocket_cash", 0);
    fibers.tick(0.016);
    player.on_script_tick(0.016);
    NVI_CHECK(inv.mock_state().ped_money == 65000,
              "Add Ped Pocket Cash clamps carried ped cash safely at $65,000");

    player.shutdown();
    player_in.shutdown();
    fibers.shutdown();
}

} // namespace

int main() {
    test_hashes();
    test_pe_scanner();
    test_pattern_scanner();
    test_invoker_and_seh();
    test_fiber_scheduler();
    test_hdr_math();
    test_i18n_and_paths();
    test_built_pe_exports();
    test_numpad_nav_decoder();
    test_catalogs_and_root_menu();
    test_search_persistence_macros_and_plugins();
    test_host_layer_and_input_gate();
    test_vehicle_customs_module();
    test_vehicle_spawn_strips_tracker_and_claims();
    test_inspector_visuals_mission_and_themes();
    test_input_single_step_and_wallet();

    std::printf("\nTotal failures: %d\n", g_failures);
    return g_failures == 0 ? 0 : 1;
}
