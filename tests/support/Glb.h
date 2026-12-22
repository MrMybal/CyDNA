// CyDNA — Strict JSON and GLB reader for the export tests. It is written apart from the exporter, so
// that a mistake is not made twice.
// Copyright (c) 2026 MrMybal CyberAlien — MIT License.
#pragma once

#include "Check.h"

#include <charconv>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace testsupport {

struct Json {
    enum class Kind { Null, Bool, Number, String, Array, Object } kind = Kind::Null;
    bool boolean = false;
    double number = 0.0;
    std::string string;
    std::vector<Json> array;
    std::map<std::string, Json> object;

    bool has(const std::string& key) const { return object.count(key) != 0u; }
    const Json& operator[](const std::string& key) const {
        const auto it = object.find(key);
        CHECK_MSG(it != object.end(), "no member \"%s\"", key.c_str());
        return it->second;
    }
    const Json& operator[](std::size_t index) const {
        CHECK_MSG(index < array.size(), "no element %zu", index);
        return array[index];
    }
    std::size_t size() const { return array.size(); }
    std::size_t index() const {
        CHECK(kind == Kind::Number && number >= 0.0);
        return static_cast<std::size_t>(number);
    }
};

/// Refuses what RFC 8259 refuses. `error` says what and where.
class JsonParser {
public:
    explicit JsonParser(std::string_view text) : text_(text) {}

    bool parse(Json& out, std::string& error) {
        const bool ok = value(out) && (space(), pos_ == text_.size());
        if (!ok) error = "at byte " + std::to_string(pos_) + ": " + std::string(text_.substr(pos_, 40));
        return ok;
    }

private:
    void space() {
        while (pos_ < text_.size() && std::string_view(" \t\r\n").find(text_[pos_]) != std::string_view::npos) ++pos_;
    }
    bool take(char c) {
        space();
        if (pos_ >= text_.size() || text_[pos_] != c) return false;
        ++pos_;
        return true;
    }
    bool word(std::string_view w) {
        if (text_.substr(pos_, w.size()) != w) return false;
        pos_ += w.size();
        return true;
    }
    bool string(std::string& out) {
        if (!take('"')) return false;
        while (pos_ < text_.size()) {
            const char c = text_[pos_];
            if (static_cast<unsigned char>(c) < 0x20u) return false;  // control characters must be escaped
            ++pos_;
            if (c == '"') return true;
            if (c != '\\') {
                out.push_back(c);
                continue;
            }
            if (pos_ >= text_.size()) return false;
            const char e = text_[pos_++];
            const std::size_t known = std::string_view("\"\\/bfnrt").find(e);
            if (known != std::string_view::npos) {
                out.push_back("\"\\/\b\f\n\r\t"[known]);
            } else if (e == 'u') {
                unsigned code = 0;
                const char* first = text_.data() + pos_;
                if (pos_ + 4u > text_.size() || std::from_chars(first, first + 4, code, 16).ptr != first + 4) return false;
                pos_ += 4u;
                if (code >= 0x80u) return false;  // the exporter only escapes control characters
                out.push_back(static_cast<char>(code));
            } else {
                return false;
            }
        }
        return false;
    }
    bool number(double& out) {
        const std::size_t start = pos_;
        const auto digits = [&] {
            const std::size_t from = pos_;
            while (pos_ < text_.size() && text_[pos_] >= '0' && text_[pos_] <= '9') ++pos_;
            return pos_ - from;
        };
        if (text_[pos_] == '-') ++pos_;
        const std::size_t whole = pos_;
        const std::size_t count = digits();
        if (count == 0u || (count > 1u && text_[whole] == '0')) return false;
        if (pos_ < text_.size() && text_[pos_] == '.') {
            ++pos_;
            if (digits() == 0u) return false;
        }
        if (pos_ < text_.size() && (text_[pos_] == 'e' || text_[pos_] == 'E')) {
            ++pos_;
            if (pos_ < text_.size() && (text_[pos_] == '+' || text_[pos_] == '-')) ++pos_;
            if (digits() == 0u) return false;
        }
        const auto r = std::from_chars(text_.data() + start, text_.data() + pos_, out);
        return r.ec == std::errc{} && r.ptr == text_.data() + pos_;
    }
    bool value(Json& out) {
        space();
        if (pos_ >= text_.size()) return false;
        switch (text_[pos_]) {
            case '{':
                ++pos_;
                out.kind = Json::Kind::Object;
                if (take('}')) return true;
                do {
                    std::string key;
                    space();
                    if (!string(key) || !take(':') || out.object.count(key) != 0u || !value(out.object[key])) return false;
                } while (take(','));
                return take('}');
            case '[':
                ++pos_;
                out.kind = Json::Kind::Array;
                if (take(']')) return true;
                do {
                    out.array.emplace_back();
                    if (!value(out.array.back())) return false;
                } while (take(','));
                return take(']');
            case '"': out.kind = Json::Kind::String; return string(out.string);
            case 't': out.kind = Json::Kind::Bool; out.boolean = true; return word("true");
            case 'f': out.kind = Json::Kind::Bool; return word("false");
            case 'n': return word("null");
            default: out.kind = Json::Kind::Number; return number(out.number);
        }
    }

    std::string_view text_;
    std::size_t pos_ = 0u;
};

inline Json parseJson(std::string_view text) {
    Json out;
    std::string error;
    CHECK_MSG(JsonParser(text).parse(out, error), "invalid JSON %s", error.c_str());
    return out;
}

inline std::string readFile(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    CHECK_MSG(static_cast<bool>(in), "%s", path.string().c_str());
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

struct Glb {
    Json doc;
    std::string bin;

    explicit Glb(const std::filesystem::path& path) {
        const std::string bytes = readFile(path);
        const auto u32At = [&](std::size_t at) {
            CHECK(at + 4u <= bytes.size());
            std::uint32_t v = 0;
            std::memcpy(&v, bytes.data() + at, 4);
            return v;
        };
        CHECK(u32At(0) == 0x46546C67u && u32At(4) == 2u && u32At(8) == bytes.size());
        const std::size_t jsonSize = u32At(12);
        CHECK(u32At(16) == 0x4E4F534Au && jsonSize % 4u == 0u);
        doc = parseJson(std::string_view(bytes).substr(20u, jsonSize));
        const std::size_t binAt = 20u + jsonSize;
        CHECK(u32At(binAt + 4u) == 0x004E4942u && binAt + 8u + u32At(binAt) == bytes.size());
        bin = bytes.substr(binAt + 8u);
        CHECK(doc["buffers"][0]["byteLength"].index() == bin.size());
    }

    /// Values of an accessor, `width` components per element.
    template <typename T>
    std::vector<T> read(std::size_t accessor, std::size_t width) const {
        const Json& a = doc["accessors"][accessor];
        const Json& view = doc["bufferViews"][a["bufferView"].index()];
        const std::string& type = a["type"].string;
        const std::size_t want = type == "SCALAR" ? 1u : type == "VEC2" ? 2u : type == "VEC3" ? 3u : type == "VEC4" ? 4u : 16u;
        const std::size_t component = a["componentType"].index();
        CHECK(want == width && sizeof(T) == (component == 5123u ? 2u : 4u));
        std::vector<T> out(a["count"].index() * width);
        CHECK(out.size() * sizeof(T) == view["byteLength"].index());
        CHECK(view["byteOffset"].index() + view["byteLength"].index() <= bin.size());
        std::memcpy(out.data(), bin.data() + view["byteOffset"].index(), out.size() * sizeof(T));
        return out;
    }
    const Json& primitive(std::size_t i = 0u) const { return doc["meshes"][0]["primitives"][i]; }
    std::size_t attribute(const char* name) const { return primitive()["attributes"][name].index(); }
};

}  // namespace testsupport
