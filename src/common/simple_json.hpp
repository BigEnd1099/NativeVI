// Copyright (c) 2026 BigEnd. All Rights Reserved.
// Proprietary and confidential. Unauthorized copying, modification, redistribution,
// or use for AI/ML training, scraping, or automated code copying is strictly prohibited.

#pragma once
#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace nvi::json {

struct Value;
using Array = std::vector<Value>;
using Object = std::map<std::string, Value, std::less<>>;

struct Value {
    using Storage = std::variant<std::nullptr_t, bool, double, std::string, Array, Object>;
    Storage data{nullptr};

    Value() = default;
    Value(std::nullptr_t) : data(nullptr) {}
    Value(bool b) : data(b) {}
    Value(int i) : data(static_cast<double>(i)) {}
    Value(uint64_t u) : data(static_cast<double>(u)) {}
    Value(double d) : data(d) {}
    Value(const char* s) : data(std::string(s ? s : "")) {}
    Value(std::string s) : data(std::move(s)) {}
    Value(Array a) : data(std::move(a)) {}
    Value(Object o) : data(std::move(o)) {}

    [[nodiscard]] bool is_null() const noexcept   { return std::holds_alternative<std::nullptr_t>(data); }
    [[nodiscard]] bool is_bool() const noexcept   { return std::holds_alternative<bool>(data); }
    [[nodiscard]] bool is_number() const noexcept { return std::holds_alternative<double>(data); }
    [[nodiscard]] bool is_string() const noexcept { return std::holds_alternative<std::string>(data); }
    [[nodiscard]] bool is_array() const noexcept  { return std::holds_alternative<Array>(data); }
    [[nodiscard]] bool is_object() const noexcept { return std::holds_alternative<Object>(data); }

    [[nodiscard]] bool as_bool(bool def = false) const noexcept {
        return is_bool() ? std::get<bool>(data) : def;
    }
    [[nodiscard]] double as_number(double def = 0.0) const noexcept {
        return is_number() ? std::get<double>(data) : def;
    }
    [[nodiscard]] int64_t as_i64(int64_t def = 0) const noexcept {
        return is_number() ? static_cast<int64_t>(std::get<double>(data)) : def;
    }
    [[nodiscard]] uint64_t as_u64(uint64_t def = 0) const noexcept;
    [[nodiscard]] const std::string& as_string() const noexcept;
    [[nodiscard]] const Array& as_array() const noexcept;
    [[nodiscard]] const Object& as_object() const noexcept;

    [[nodiscard]] const Value* find(std::string_view key) const noexcept;
    [[nodiscard]] std::string get_string(std::string_view key, std::string_view def = "") const;
    [[nodiscard]] uint64_t get_u64(std::string_view key, uint64_t def = 0) const;
    [[nodiscard]] bool get_bool(std::string_view key, bool def = false) const;
};

[[nodiscard]] std::optional<Value> parse(std::string_view text);
[[nodiscard]] std::optional<Value> parse_file(const std::filesystem::path& path);
[[nodiscard]] std::string dump(const Value& v, int indent = 2);
bool write_file(const std::filesystem::path& path, const Value& v, int indent = 2);

} // namespace nvi::json
