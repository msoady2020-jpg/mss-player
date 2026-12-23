#include "mss/core/Json.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace mss {
namespace {

constexpr int kMaxDepth = 200;

class Parser {
public:
    explicit Parser(std::string_view text) : text_(text) {}

    Result<JsonValue> parse() {
        skipSpace();
        auto value = parseValue(0);
        if (!value) return value;
        skipSpace();
        if (pos_ != text_.size()) return fail("trailing characters after JSON value");
        return value;
    }

private:
    Result<JsonValue> fail(const std::string& message) {
        return Result<JsonValue>(Error(message + " at offset " + std::to_string(pos_)));
    }

    void skipSpace() {
        while (pos_ < text_.size()) {
            const char c = text_[pos_];
            if (c == ' ' || c == '\t' || c == '\n' || c == '\r') {
                ++pos_;
            } else {
                break;
            }
        }
    }

    bool consume(char expected) {
        if (pos_ < text_.size() && text_[pos_] == expected) {
            ++pos_;
            return true;
        }
        return false;
    }

    Result<JsonValue> parseValue(int depth) {
        if (depth > kMaxDepth) return fail("nesting too deep");
        if (pos_ >= text_.size()) return fail("unexpected end of input");
        const char c = text_[pos_];
        switch (c) {
            case '{': return parseObject(depth);
            case '[': return parseArray(depth);
            case '"': {
                auto str = parseString();
                if (!str) return Result<JsonValue>(str.error());
                return Result<JsonValue>(JsonValue(str.value()));
            }
            case 't':
                if (text_.compare(pos_, 4, "true") == 0) {
                    pos_ += 4;
                    return Result<JsonValue>(JsonValue(true));
                }
                return fail("invalid literal");
            case 'f':
                if (text_.compare(pos_, 5, "false") == 0) {
                    pos_ += 5;
                    return Result<JsonValue>(JsonValue(false));
                }
                return fail("invalid literal");
            case 'n':
                if (text_.compare(pos_, 4, "null") == 0) {
                    pos_ += 4;
                    return Result<JsonValue>(JsonValue());
                }
                return fail("invalid literal");
            default: return parseNumber();
        }
    }

    Result<JsonValue> parseNumber() {
        const size_t start = pos_;
        if (pos_ < text_.size() && (text_[pos_] == '-' || text_[pos_] == '+')) ++pos_;
        while (pos_ < text_.size() && std::isdigit(static_cast<unsigned char>(text_[pos_]))) ++pos_;
        if (pos_ < text_.size() && text_[pos_] == '.') {
            ++pos_;
            while (pos_ < text_.size() && std::isdigit(static_cast<unsigned char>(text_[pos_]))) ++pos_;
        }
        if (pos_ < text_.size() && (text_[pos_] == 'e' || text_[pos_] == 'E')) {
            ++pos_;
            if (pos_ < text_.size() && (text_[pos_] == '-' || text_[pos_] == '+')) ++pos_;
            while (pos_ < text_.size() && std::isdigit(static_cast<unsigned char>(text_[pos_]))) ++pos_;
        }
        if (pos_ == start) return fail("unexpected character");
        const std::string token(text_.substr(start, pos_ - start));
        char* end = nullptr;
        const double value = std::strtod(token.c_str(), &end);
        if (end == token.c_str()) return fail("invalid number");
        return Result<JsonValue>(JsonValue(value));
    }

    Result<std::string> parseString() {
        if (!consume('"')) return Result<std::string>(Error("expected string"));
        std::string out;
        while (pos_ < text_.size()) {
            const char c = text_[pos_++];
            if (c == '"') return Result<std::string>(std::move(out));
            if (c != '\\') {
                out.push_back(c);
                continue;
            }
            if (pos_ >= text_.size()) return Result<std::string>(Error("unterminated escape"));
            const char esc = text_[pos_++];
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
                    if (pos_ + 4 > text_.size()) return Result<std::string>(Error("bad \\u escape"));
                    uint32_t cp = 0;
                    for (int i = 0; i < 4; ++i) {
                        const char h = text_[pos_++];
                        cp <<= 4;
                        if (h >= '0' && h <= '9') cp |= static_cast<uint32_t>(h - '0');
                        else if (h >= 'a' && h <= 'f') cp |= static_cast<uint32_t>(h - 'a' + 10);
                        else if (h >= 'A' && h <= 'F') cp |= static_cast<uint32_t>(h - 'A' + 10);
                        else return Result<std::string>(Error("bad hex digit in \\u escape"));
                    }
                    if (cp >= 0xD800 && cp <= 0xDBFF && pos_ + 6 <= text_.size() && text_[pos_] == '\\' &&
                        text_[pos_ + 1] == 'u') {
                        pos_ += 2;
                        uint32_t low = 0;
                        for (int i = 0; i < 4; ++i) {
                            const char h = text_[pos_++];
                            low <<= 4;
                            if (h >= '0' && h <= '9') low |= static_cast<uint32_t>(h - '0');
                            else if (h >= 'a' && h <= 'f') low |= static_cast<uint32_t>(h - 'a' + 10);
                            else if (h >= 'A' && h <= 'F') low |= static_cast<uint32_t>(h - 'A' + 10);
                            else return Result<std::string>(Error("bad surrogate escape"));
                        }
                        cp = 0x10000 + ((cp - 0xD800) << 10) + (low - 0xDC00);
                    }
                    appendUtf8(out, cp);
                    break;
                }
                default: return Result<std::string>(Error("unknown escape"));
            }
        }
        return Result<std::string>(Error("unterminated string"));
    }

    Result<JsonValue> parseArray(int depth) {
        consume('[');
        JsonValue arr = JsonValue::array();
        skipSpace();
        if (consume(']')) return Result<JsonValue>(std::move(arr));
        while (true) {
            skipSpace();
            auto value = parseValue(depth + 1);
            if (!value) return value;
            arr.push(std::move(value.value()));
            skipSpace();
            if (consume(',')) continue;
            if (consume(']')) break;
            return fail("expected ',' or ']'");
        }
        return Result<JsonValue>(std::move(arr));
    }

    Result<JsonValue> parseObject(int depth) {
        consume('{');
        JsonValue obj = JsonValue::object();
        skipSpace();
        if (consume('}')) return Result<JsonValue>(std::move(obj));
        while (true) {
            skipSpace();
            auto key = parseString();
            if (!key) return Result<JsonValue>(key.error());
            skipSpace();
            if (!consume(':')) return fail("expected ':'");
            skipSpace();
            auto value = parseValue(depth + 1);
            if (!value) return value;
            obj.set(std::move(key.value()), std::move(value.value()));
            skipSpace();
            if (consume(',')) continue;
            if (consume('}')) break;
            return fail("expected ',' or '}'");
        }
        return Result<JsonValue>(std::move(obj));
    }

    std::string_view text_;
    size_t pos_ = 0;
};

}  // namespace

void appendUtf8(std::string& out, uint32_t cp) {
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

std::string jsonEscape(std::string_view utf8) {
    std::string out;
    out.reserve(utf8.size() + 8);
    for (const char c : utf8) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            default:
                if (static_cast<unsigned char>(c) < 0x20) {
                    char buf[8];
                    std::snprintf(buf, sizeof buf, "\\u%04x", static_cast<unsigned>(c));
                    out += buf;
                } else {
                    out.push_back(c);
                }
        }
    }
    return out;
}

JsonValue JsonValue::array() {
    JsonValue v;
    v.type_ = Type::Array;
    return v;
}

JsonValue JsonValue::object() {
    JsonValue v;
    v.type_ = Type::Object;
    return v;
}

bool JsonValue::asBool(bool fallback) const { return type_ == Type::Bool ? bool_ : fallback; }

double JsonValue::asNumber(double fallback) const {
    if (type_ == Type::Number) return number_;
    if (type_ == Type::String) {
        char* end = nullptr;
        const double parsed = std::strtod(string_.c_str(), &end);
        if (end != string_.c_str()) return parsed;
    }
    return fallback;
}

int64_t JsonValue::asInt(int64_t fallback) const {
    if (type_ == Type::Number) return static_cast<int64_t>(std::llround(number_));
    if (type_ == Type::String) {
        char* end = nullptr;
        const long long parsed = std::strtoll(string_.c_str(), &end, 10);
        if (end != string_.c_str()) return parsed;
    }
    return fallback;
}

std::string JsonValue::asString(const std::string& fallback) const {
    if (type_ == Type::String) return string_;
    if (type_ == Type::Number) {
        char buf[32];
        std::snprintf(buf, sizeof buf, "%g", number_);
        return buf;
    }
    return fallback;
}

const JsonValue* JsonValue::find(std::string_view key) const {
    if (type_ != Type::Object) return nullptr;
    for (const auto& kv : object_) {
        if (kv.first == key) return &kv.second;
    }
    return nullptr;
}

std::string JsonValue::stringAt(std::string_view key, const std::string& fallback) const {
    const JsonValue* v = find(key);
    return v ? v->asString(fallback) : fallback;
}

double JsonValue::numberAt(std::string_view key, double fallback) const {
    const JsonValue* v = find(key);
    return v ? v->asNumber(fallback) : fallback;
}

int64_t JsonValue::intAt(std::string_view key, int64_t fallback) const {
    const JsonValue* v = find(key);
    return v ? v->asInt(fallback) : fallback;
}

bool JsonValue::boolAt(std::string_view key, bool fallback) const {
    const JsonValue* v = find(key);
    return v ? v->asBool(fallback) : fallback;
}

JsonValue& JsonValue::operator[](std::string key) {
    if (type_ != Type::Object) {
        type_ = Type::Object;
        object_.clear();
    }
    for (auto& kv : object_) {
        if (kv.first == key) return kv.second;
    }
    object_.emplace_back(std::move(key), JsonValue());
    return object_.back().second;
}

void JsonValue::push(JsonValue value) {
    if (type_ != Type::Array) {
        type_ = Type::Array;
        array_.clear();
    }
    array_.push_back(std::move(value));
}

void JsonValue::set(std::string key, JsonValue value) { (*this)[std::move(key)] = std::move(value); }

std::string JsonValue::dump(int indent) const {
    std::string out;
    dumpTo(out, indent, 0);
    return out;
}

void JsonValue::dumpTo(std::string& out, int indent, int depth) const {
    const bool pretty = indent >= 0;
    const std::string pad = pretty ? std::string(static_cast<size_t>((depth + 1) * indent), ' ') : std::string();
    const std::string padEnd = pretty ? std::string(static_cast<size_t>(depth * indent), ' ') : std::string();
    switch (type_) {
        case Type::Null: out += "null"; break;
        case Type::Bool: out += bool_ ? "true" : "false"; break;
        case Type::Number: {
            char buf[40];
            if (std::isfinite(number_) && number_ == std::floor(number_) && std::fabs(number_) < 1e15) {
                std::snprintf(buf, sizeof buf, "%lld", static_cast<long long>(number_));
            } else {
                std::snprintf(buf, sizeof buf, "%.10g", number_);
            }
            out += buf;
            break;
        }
        case Type::String:
            out.push_back('"');
            out += jsonEscape(string_);
            out.push_back('"');
            break;
        case Type::Array: {
            out.push_back('[');
            if (!array_.empty()) {
                if (pretty) out.push_back('\n');
                for (size_t i = 0; i < array_.size(); ++i) {
                    if (pretty) out += pad;
                    array_[i].dumpTo(out, indent, depth + 1);
                    if (i + 1 < array_.size()) out.push_back(',');
                    if (pretty) out.push_back('\n');
                }
                if (pretty) out += padEnd;
            }
            out.push_back(']');
            break;
        }
        case Type::Object: {
            out.push_back('{');
            if (!object_.empty()) {
                if (pretty) out.push_back('\n');
                for (size_t i = 0; i < object_.size(); ++i) {
                    if (pretty) out += pad;
                    out.push_back('"');
                    out += jsonEscape(object_[i].first);
                    out += pretty ? "\": " : "\":";
                    object_[i].second.dumpTo(out, indent, depth + 1);
                    if (i + 1 < object_.size()) out.push_back(',');
                    if (pretty) out.push_back('\n');
                }
                if (pretty) out += padEnd;
            }
            out.push_back('}');
            break;
        }
    }
}

Result<JsonValue> JsonValue::parse(std::string_view text) {
    Parser parser(text);
    return parser.parse();
}

}  // namespace mss
