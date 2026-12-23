#include "mss/core/Str.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace mss::str {
namespace {

bool isSpaceChar(char c) {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f' || c == '\v';
}

}  // namespace

std::string_view trimView(std::string_view text) {
    size_t begin = 0;
    size_t end = text.size();
    while (begin < end && isSpaceChar(text[begin])) ++begin;
    while (end > begin && isSpaceChar(text[end - 1])) --end;
    return text.substr(begin, end - begin);
}

std::string trim(std::string_view text) { return std::string(trimView(text)); }

std::string toLower(std::string_view text) {
    std::string out(text);
    std::transform(out.begin(), out.end(), out.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return out;
}

std::string toUpper(std::string_view text) {
    std::string out(text);
    std::transform(out.begin(), out.end(), out.begin(), [](unsigned char c) {
        return static_cast<char>(std::toupper(c));
    });
    return out;
}

bool startsWith(std::string_view text, std::string_view prefix) {
    return text.size() >= prefix.size() && text.compare(0, prefix.size(), prefix) == 0;
}

bool endsWith(std::string_view text, std::string_view suffix) {
    return text.size() >= suffix.size() && text.compare(text.size() - suffix.size(), suffix.size(), suffix) == 0;
}

bool contains(std::string_view text, std::string_view needle) {
    return text.find(needle) != std::string_view::npos;
}

std::vector<std::string> split(std::string_view text, char separator) {
    std::vector<std::string> parts;
    size_t start = 0;
    while (start <= text.size()) {
        const size_t pos = text.find(separator, start);
        if (pos == std::string_view::npos) {
            parts.emplace_back(text.substr(start));
            break;
        }
        parts.emplace_back(text.substr(start, pos - start));
        start = pos + 1;
    }
    return parts;
}

std::string join(const std::vector<std::string>& parts, std::string_view separator) {
    std::string out;
    for (size_t i = 0; i < parts.size(); ++i) {
        if (i) out += separator;
        out += parts[i];
    }
    return out;
}

std::string replaceAll(std::string text, std::string_view from, std::string_view to) {
    if (from.empty()) return text;
    size_t pos = 0;
    while ((pos = text.find(from, pos)) != std::string::npos) {
        text.replace(pos, from.size(), to);
        pos += to.size();
    }
    return text;
}

std::string removeControlChars(std::string_view text) {
    std::string out;
    out.reserve(text.size());
    for (const char c : text) {
        const unsigned char u = static_cast<unsigned char>(c);
        if (u == '\n' || u == '\t' || u >= 0x20) out.push_back(c);
    }
    return out;
}

std::string collapseSpaces(std::string_view text) {
    std::string out;
    out.reserve(text.size());
    bool lastSpace = false;
    for (const char c : trimView(text)) {
        if (isSpaceChar(c)) {
            if (!lastSpace) out.push_back(' ');
            lastSpace = true;
        } else {
            out.push_back(c);
            lastSpace = false;
        }
    }
    return out;
}

bool toInt(std::string_view text, int& out) {
    const std::string value(trimView(text));
    if (value.empty()) return false;
    char* end = nullptr;
    const long parsed = std::strtol(value.c_str(), &end, 10);
    if (end == value.c_str() || *end != '\0') return false;
    out = static_cast<int>(parsed);
    return true;
}

bool toDouble(std::string_view text, double& out) {
    const std::string value(trimView(text));
    if (value.empty()) return false;
    char* end = nullptr;
    const double parsed = std::strtod(value.c_str(), &end);
    if (end == value.c_str() || *end != '\0') return false;
    out = parsed;
    return true;
}

std::string formatBytes(int64_t bytes) {
    if (bytes < 0) return "—";
    const char* units[] = {"B", "KB", "MB", "GB", "TB"};
    double value = static_cast<double>(bytes);
    int unit = 0;
    while (value >= 1024.0 && unit < 4) {
        value /= 1024.0;
        ++unit;
    }
    char buf[32];
    if (unit == 0) {
        std::snprintf(buf, sizeof buf, "%lld %s", static_cast<long long>(bytes), units[unit]);
    } else if (value >= 100.0) {
        std::snprintf(buf, sizeof buf, "%.0f %s", value, units[unit]);
    } else if (value >= 10.0) {
        std::snprintf(buf, sizeof buf, "%.1f %s", value, units[unit]);
    } else {
        std::snprintf(buf, sizeof buf, "%.2f %s", value, units[unit]);
    }
    return buf;
}

std::string formatClock(double seconds, bool forceHours) {
    if (!(seconds >= 0.0) || !std::isfinite(seconds)) seconds = 0.0;
    const long long total = static_cast<long long>(seconds + 0.5);
    const long long h = total / 3600;
    const long long m = (total % 3600) / 60;
    const long long s = total % 60;
    char buf[48];
    if (h > 0 || forceHours) {
        std::snprintf(buf, sizeof buf, "%lld:%02lld:%02lld", h, m, s);
    } else {
        std::snprintf(buf, sizeof buf, "%lld:%02lld", m, s);
    }
    return buf;
}

std::string formatDurationShort(double seconds) {
    if (!(seconds > 0.0)) return "—";
    const int total = static_cast<int>(seconds + 0.5);
    const int h = total / 3600;
    const int m = (total % 3600) / 60;
    char buf[32];
    if (h > 0) {
        std::snprintf(buf, sizeof buf, "%dh %02dm", h, m);
    } else if (m > 0) {
        std::snprintf(buf, sizeof buf, "%dm", m);
    } else {
        std::snprintf(buf, sizeof buf, "%ds", total);
    }
    return buf;
}

bool hasArabic(std::string_view utf8) {
    size_t i = 0;
    while (i < utf8.size()) {
        const unsigned char c = static_cast<unsigned char>(utf8[i]);
        uint32_t cp = 0;
        size_t len = 1;
        if (c < 0x80) {
            cp = c;
        } else if ((c & 0xE0) == 0xC0 && i + 1 < utf8.size()) {
            cp = static_cast<uint32_t>(c & 0x1F) << 6 | (static_cast<unsigned char>(utf8[i + 1]) & 0x3F);
            len = 2;
        } else if ((c & 0xF0) == 0xE0 && i + 2 < utf8.size()) {
            cp = static_cast<uint32_t>(c & 0x0F) << 12 |
                 (static_cast<unsigned char>(utf8[i + 1]) & 0x3F) << 6 |
                 (static_cast<unsigned char>(utf8[i + 2]) & 0x3F);
            len = 3;
        } else if ((c & 0xF8) == 0xF0 && i + 3 < utf8.size()) {
            cp = static_cast<uint32_t>(c & 0x07) << 18 |
                 (static_cast<unsigned char>(utf8[i + 1]) & 0x3F) << 12 |
                 (static_cast<unsigned char>(utf8[i + 2]) & 0x3F) << 6 |
                 (static_cast<unsigned char>(utf8[i + 3]) & 0x3F);
            len = 4;
        }
        if ((cp >= 0x0600 && cp <= 0x06FF) || (cp >= 0x0750 && cp <= 0x077F) ||
            (cp >= 0x08A0 && cp <= 0x08FF) || (cp >= 0xFB50 && cp <= 0xFDFF) ||
            (cp >= 0xFE70 && cp <= 0xFEFF)) {
            return true;
        }
        i += len;
    }
    return false;
}

bool isRtlText(std::string_view utf8) {
    int rtl = 0;
    int ltr = 0;
    size_t i = 0;
    while (i < utf8.size()) {
        const unsigned char c = static_cast<unsigned char>(utf8[i]);
        uint32_t cp = 0;
        size_t len = 1;
        if (c < 0x80) {
            cp = c;
        } else if ((c & 0xE0) == 0xC0 && i + 1 < utf8.size()) {
            cp = static_cast<uint32_t>(c & 0x1F) << 6 | (static_cast<unsigned char>(utf8[i + 1]) & 0x3F);
            len = 2;
        } else if ((c & 0xF0) == 0xE0 && i + 2 < utf8.size()) {
            cp = static_cast<uint32_t>(c & 0x0F) << 12 |
                 (static_cast<unsigned char>(utf8[i + 1]) & 0x3F) << 6 |
                 (static_cast<unsigned char>(utf8[i + 2]) & 0x3F);
            len = 3;
        } else if ((c & 0xF8) == 0xF0 && i + 3 < utf8.size()) {
            cp = static_cast<uint32_t>(c & 0x07) << 18 |
                 (static_cast<unsigned char>(utf8[i + 1]) & 0x3F) << 12 |
                 (static_cast<unsigned char>(utf8[i + 2]) & 0x3F) << 6 |
                 (static_cast<unsigned char>(utf8[i + 3]) & 0x3F);
            len = 4;
        }
        if ((cp >= 0x0590 && cp <= 0x08FF) || (cp >= 0xFB1D && cp <= 0xFDFF) || (cp >= 0xFE70 && cp <= 0xFEFF)) {
            ++rtl;
        } else if ((cp >= 'A' && cp <= 'Z') || (cp >= 'a' && cp <= 'z')) {
            ++ltr;
        }
        i += len;
    }
    return rtl > ltr;
}

std::string stripHtmlTags(std::string_view text) {
    std::string out;
    out.reserve(text.size());
    bool inTag = false;
    for (const char c : text) {
        if (c == '<') {
            inTag = true;
            continue;
        }
        if (c == '>') {
            inTag = false;
            continue;
        }
        if (!inTag) out.push_back(c);
    }
    return out;
}

int naturalCompare(std::string_view a, std::string_view b) {
    size_t i = 0;
    size_t j = 0;
    while (i < a.size() && j < b.size()) {
        const unsigned char ca = static_cast<unsigned char>(a[i]);
        const unsigned char cb = static_cast<unsigned char>(b[j]);
        if (std::isdigit(ca) && std::isdigit(cb)) {
            size_t si = i;
            size_t sj = j;
            while (si < a.size() && std::isdigit(static_cast<unsigned char>(a[si]))) ++si;
            while (sj < b.size() && std::isdigit(static_cast<unsigned char>(b[sj]))) ++sj;
            const long long na = std::strtoll(std::string(a.substr(i, si - i)).c_str(), nullptr, 10);
            const long long nb = std::strtoll(std::string(b.substr(j, sj - j)).c_str(), nullptr, 10);
            if (na != nb) return na < nb ? -1 : 1;
            i = si;
            j = sj;
            continue;
        }
        const int la = std::tolower(ca);
        const int lb = std::tolower(cb);
        if (la != lb) return la < lb ? -1 : 1;
        ++i;
        ++j;
    }
    if (i < a.size()) return 1;
    if (j < b.size()) return -1;
    return 0;
}

}  // namespace mss::str
