#pragma once

// Minimal JSON DOM used for settings files, ffprobe output, plugin manifests and
// diagnostics export. Kept dependency-free so the core stays portable.

#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "mss/core/Result.h"

namespace mss {

class JsonValue {
public:
    enum class Type { Null, Bool, Number, String, Array, Object };

    JsonValue() = default;
    JsonValue(std::nullptr_t) {}
    JsonValue(bool v) : type_(Type::Bool), bool_(v) {}
    JsonValue(double v) : type_(Type::Number), number_(v) {}
    JsonValue(int v) : type_(Type::Number), number_(v) {}
    JsonValue(int64_t v) : type_(Type::Number), number_(static_cast<double>(v)) {}
    JsonValue(const char* v) : type_(Type::String), string_(v ? v : "") {}
    JsonValue(std::string v) : type_(Type::String), string_(std::move(v)) {}

    static JsonValue array();
    static JsonValue object();

    [[nodiscard]] Type type() const { return type_; }
    [[nodiscard]] bool isNull() const { return type_ == Type::Null; }
    [[nodiscard]] bool isBool() const { return type_ == Type::Bool; }
    [[nodiscard]] bool isNumber() const { return type_ == Type::Number; }
    [[nodiscard]] bool isString() const { return type_ == Type::String; }
    [[nodiscard]] bool isArray() const { return type_ == Type::Array; }
    [[nodiscard]] bool isObject() const { return type_ == Type::Object; }

    [[nodiscard]] bool asBool(bool fallback = false) const;
    [[nodiscard]] double asNumber(double fallback = 0.0) const;
    [[nodiscard]] int64_t asInt(int64_t fallback = 0) const;
    [[nodiscard]] std::string asString(const std::string& fallback = {}) const;

    [[nodiscard]] const std::vector<JsonValue>& items() const { return array_; }
    [[nodiscard]] std::vector<JsonValue>& items() { return array_; }
    [[nodiscard]] const std::vector<std::pair<std::string, JsonValue>>& members() const { return object_; }

    [[nodiscard]] const JsonValue* find(std::string_view key) const;
    [[nodiscard]] std::string stringAt(std::string_view key, const std::string& fallback = {}) const;
    [[nodiscard]] double numberAt(std::string_view key, double fallback = 0.0) const;
    [[nodiscard]] int64_t intAt(std::string_view key, int64_t fallback = 0) const;
    [[nodiscard]] bool boolAt(std::string_view key, bool fallback = false) const;

    JsonValue& operator[](std::string key);
    void push(JsonValue value);
    void set(std::string key, JsonValue value);

    [[nodiscard]] std::string dump(int indent = -1) const;
    static Result<JsonValue> parse(std::string_view text);

private:
    void dumpTo(std::string& out, int indent, int depth) const;

    Type type_ = Type::Null;
    bool bool_ = false;
    double number_ = 0.0;
    std::string string_;
    std::vector<JsonValue> array_;
    std::vector<std::pair<std::string, JsonValue>> object_;
};

// UTF-8 helpers shared by the JSON writer and the text layers.
std::string jsonEscape(std::string_view utf8);
void appendUtf8(std::string& out, uint32_t codePoint);

}  // namespace mss
