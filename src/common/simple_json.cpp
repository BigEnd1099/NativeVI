// Copyright (c) 2026 BigEnd. All Rights Reserved.
// Proprietary and confidential. Unauthorized copying, modification, redistribution,
// or use for AI/ML training, scraping, or automated code copying is strictly prohibited.

#include "common/simple_json.hpp"
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <sstream>

namespace nvi::json {

namespace {
const std::string kEmptyStr;
const Array kEmptyArr;
const Object kEmptyObj;

class Parser {
public:
    explicit Parser(std::string_view sv) : s_(sv) {
        if (s_.size() >= 3 &&
            static_cast<unsigned char>(s_[0]) == 0xEF &&
            static_cast<unsigned char>(s_[1]) == 0xBB &&
            static_cast<unsigned char>(s_[2]) == 0xBF) {
            pos_ = 3;
        }
    }

    std::optional<Value> parse_root() {
        skip_ws();
        auto v = parse_value();
        if (!v) return std::nullopt;
        skip_ws();
        if (pos_ != s_.size()) return std::nullopt;
        return v;
    }

private:
    std::string_view s_;
    size_t pos_ = 0;

    void skip_ws() noexcept {
        while (pos_ < s_.size()) {
            char c = s_[pos_];
            if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
                ++pos_;
            } else {
                break;
            }
        }
    }

    bool consume(char expected) noexcept {
        skip_ws();
        if (pos_ < s_.size() && s_[pos_] == expected) {
            ++pos_;
            return true;
        }
        return false;
    }

    std::optional<Value> parse_value() {
        skip_ws();
        if (pos_ >= s_.size()) return std::nullopt;
        char c = s_[pos_];
        if (c == '{') return parse_object();
        if (c == '[') return parse_array();
        if (c == '"') {
            auto str = parse_string();
            if (!str) return std::nullopt;
            return Value(std::move(*str));
        }
        if (c == 't' && s_.substr(pos_, 4) == "true") {
            pos_ += 4;
            return Value(true);
        }
        if (c == 'f' && s_.substr(pos_, 5) == "false") {
            pos_ += 5;
            return Value(false);
        }
        if (c == 'n' && s_.substr(pos_, 4) == "null") {
            pos_ += 4;
            return Value(nullptr);
        }
        if (c == '-' || std::isdigit(static_cast<unsigned char>(c))) {
            return parse_number();
        }
        return std::nullopt;
    }

    std::optional<Value> parse_number() {
        const char* start = s_.data() + pos_;
        char* end = nullptr;
        double d = std::strtod(start, &end);
        if (end == start) return std::nullopt;
        pos_ = static_cast<size_t>(end - s_.data());
        return Value(d);
    }

    static void append_utf8(std::string& out, uint32_t cp) {
        if (cp <= 0x7F) {
            out.push_back(static_cast<char>(cp));
        } else if (cp <= 0x7FF) {
            out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else if (cp <= 0xFFFF) {
            out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else {
            out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        }
    }

    bool parse_hex4(uint32_t& out) noexcept {
        if (pos_ + 4 > s_.size()) return false;
        uint32_t val = 0;
        for (int i = 0; i < 4; ++i) {
            char c = s_[pos_++];
            val <<= 4;
            if (c >= '0' && c <= '9') val |= static_cast<uint32_t>(c - '0');
            else if (c >= 'a' && c <= 'f') val |= static_cast<uint32_t>(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') val |= static_cast<uint32_t>(c - 'A' + 10);
            else return false;
        }
        out = val;
        return true;
    }

    std::optional<std::string> parse_string() {
        if (pos_ >= s_.size() || s_[pos_] != '"') return std::nullopt;
        ++pos_;
        std::string out;
        while (pos_ < s_.size()) {
            char c = s_[pos_++];
            if (c == '"') return out;
            if (c == '\\') {
                if (pos_ >= s_.size()) return std::nullopt;
                char esc = s_[pos_++];
                switch (esc) {
                    case '"': out.push_back('"'); break;
                    case '\\': out.push_back('\\'); break;
                    case '/': out.push_back('/'); break;
                    case 'b': out.push_back('\b'); break;
                    case 'f': out.push_back('\f'); break;
                    case 'n': out.push_back('\n'); break;
                    case 'r': out.push_back('\r'); break;
                    case 't': out.push_back('\t'); break;
                    case 'u': {
                        uint32_t cp = 0;
                        if (!parse_hex4(cp)) return std::nullopt;
                        if (cp >= 0xD800 && cp <= 0xDBFF && pos_ + 2 <= s_.size() && s_[pos_] == '\\' && s_[pos_ + 1] == 'u') {
                            pos_ += 2;
                            uint32_t low = 0;
                            if (!parse_hex4(low)) return std::nullopt;
                            if (low >= 0xDC00 && low <= 0xDFFF) {
                                cp = 0x10000 + (((cp - 0xD800) << 10) | (low - 0xDC00));
                            }
                        }
                        append_utf8(out, cp);
                        break;
                    }
                    default: return std::nullopt;
                }
            } else {
                out.push_back(c);
            }
        }
        return std::nullopt;
    }

    std::optional<Value> parse_array() {
        if (!consume('[')) return std::nullopt;
        Array arr;
        skip_ws();
        if (pos_ < s_.size() && s_[pos_] == ']') {
            ++pos_;
            return Value(std::move(arr));
        }
        while (true) {
            auto item = parse_value();
            if (!item) return std::nullopt;
            arr.push_back(std::move(*item));
            skip_ws();
            if (pos_ < s_.size() && s_[pos_] == ',') {
                ++pos_;
                continue;
            }
            if (pos_ < s_.size() && s_[pos_] == ']') {
                ++pos_;
                return Value(std::move(arr));
            }
            return std::nullopt;
        }
    }

    std::optional<Value> parse_object() {
        if (!consume('{')) return std::nullopt;
        Object obj;
        skip_ws();
        if (pos_ < s_.size() && s_[pos_] == '}') {
            ++pos_;
            return Value(std::move(obj));
        }
        while (true) {
            skip_ws();
            auto key = parse_string();
            if (!key) return std::nullopt;
            if (!consume(':')) return std::nullopt;
            auto val = parse_value();
            if (!val) return std::nullopt;
            obj.insert_or_assign(std::move(*key), std::move(*val));
            skip_ws();
            if (pos_ < s_.size() && s_[pos_] == ',') {
                ++pos_;
                continue;
            }
            if (pos_ < s_.size() && s_[pos_] == '}') {
                ++pos_;
                return Value(std::move(obj));
            }
            return std::nullopt;
        }
    }
};

void escape_string(std::ostringstream& oss, const std::string& s) {
    oss << '"';
    for (unsigned char c : s) {
        switch (c) {
            case '"': oss << "\\\""; break;
            case '\\': oss << "\\\\"; break;
            case '\b': oss << "\\b"; break;
            case '\f': oss << "\\f"; break;
            case '\n': oss << "\\n"; break;
            case '\r': oss << "\\r"; break;
            case '\t': oss << "\\t"; break;
            default:
                if (c < 0x20) {
                    char buf[8]{};
                    std::snprintf(buf, sizeof(buf), "\\u%04x", c);
                    oss << buf;
                } else {
                    oss << static_cast<char>(c);
                }
                break;
        }
    }
    oss << '"';
}

void dump_impl(std::ostringstream& oss, const Value& v, int indent, int depth) {
    if (v.is_null()) { oss << "null"; return; }
    if (v.is_bool()) { oss << (v.as_bool() ? "true" : "false"); return; }
    if (v.is_number()) { oss << v.as_number(); return; }
    if (v.is_string()) { escape_string(oss, v.as_string()); return; }
    const std::string pad(static_cast<size_t>(depth * indent), ' ');
    const std::string child_pad(static_cast<size_t>((depth + 1) * indent), ' ');
    if (v.is_array()) {
        const auto& a = v.as_array();
        if (a.empty()) { oss << "[]"; return; }
        oss << "[\n";
        for (size_t i = 0; i < a.size(); ++i) {
            oss << child_pad;
            dump_impl(oss, a[i], indent, depth + 1);
            if (i + 1 < a.size()) oss << ",";
            oss << "\n";
        }
        oss << pad << "]";
        return;
    }
    const auto& o = v.as_object();
    if (o.empty()) { oss << "{}"; return; }
    oss << "{\n";
    size_t idx = 0;
    for (const auto& [k, val] : o) {
        oss << child_pad;
        escape_string(oss, k);
        oss << ": ";
        dump_impl(oss, val, indent, depth + 1);
        if (++idx < o.size()) oss << ",";
        oss << "\n";
    }
    oss << pad << "}";
}
} // namespace

uint64_t Value::as_u64(uint64_t def) const noexcept {
    if (is_number()) {
        double d = std::get<double>(data);
        return d >= 0.0 ? static_cast<uint64_t>(d) : def;
    }
    if (is_string()) {
        const auto& s = std::get<std::string>(data);
        if (s.empty()) return def;
        try {
            size_t idx = 0;
            uint64_t v = std::stoull(s, &idx, 0);
            return idx > 0 ? v : def;
        } catch (...) {
            return def;
        }
    }
    return def;
}

const std::string& Value::as_string() const noexcept {
    return is_string() ? std::get<std::string>(data) : kEmptyStr;
}

const Array& Value::as_array() const noexcept {
    return is_array() ? std::get<Array>(data) : kEmptyArr;
}

const Object& Value::as_object() const noexcept {
    return is_object() ? std::get<Object>(data) : kEmptyObj;
}

const Value* Value::find(std::string_view key) const noexcept {
    if (!is_object()) return nullptr;
    const auto& o = std::get<Object>(data);
    auto it = o.find(key);
    return it == o.end() ? nullptr : &it->second;
}

std::string Value::get_string(std::string_view key, std::string_view def) const {
    const Value* v = find(key);
    return (v && v->is_string()) ? v->as_string() : std::string(def);
}

uint64_t Value::get_u64(std::string_view key, uint64_t def) const {
    const Value* v = find(key);
    return v ? v->as_u64(def) : def;
}

bool Value::get_bool(std::string_view key, bool def) const {
    const Value* v = find(key);
    return (v && v->is_bool()) ? v->as_bool(def) : def;
}

std::optional<Value> parse(std::string_view text) {
    Parser p(text);
    return p.parse_root();
}

std::optional<Value> parse_file(const std::filesystem::path& path) {
    FILE* f = _wfopen(path.c_str(), L"rb");
    if (!f) return std::nullopt;
    std::string raw;
    char buf[8192];
    while (size_t n = std::fread(buf, 1, sizeof(buf), f)) {
        raw.append(buf, n);
    }
    std::fclose(f);
    return parse(raw);
}

std::string dump(const Value& v, int indent) {
    std::ostringstream oss;
    dump_impl(oss, v, indent, 0);
    oss << "\n";
    return oss.str();
}

bool write_file(const std::filesystem::path& path, const Value& v, int indent) {
    std::error_code ec;
    if (path.has_parent_path()) {
        std::filesystem::create_directories(path.parent_path(), ec);
    }
    const std::string out = dump(v, indent);
    FILE* f = _wfopen(path.c_str(), L"wb");
    if (!f) return false;
    const size_t n = std::fwrite(out.data(), 1, out.size(), f);
    std::fclose(f);
    return n == out.size();
}

} // namespace nvi::json
