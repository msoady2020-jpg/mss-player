#include "mss/core/Time.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <vector>

#include "mss/core/Str.h"

namespace mss::timeutil {

bool parseTimestamp(std::string_view text, double& seconds) {
    const std::string value(str::trim(text));
    if (value.empty()) return false;

    std::string main = value;
    std::string fraction;
    const size_t sep = value.find_first_of(",.");
    if (sep != std::string::npos) {
        main = value.substr(0, sep);
        fraction = value.substr(sep + 1);
        if (fraction.empty() || fraction.size() > 3) return false;
        for (const char c : fraction) {
            if (c < '0' || c > '9') return false;
        }
        while (fraction.size() < 3) fraction.push_back('0');
    }

    const std::vector<std::string> parts = str::split(main, ':');
    if (parts.size() < 2 || parts.size() > 3) return false;
    auto allDigits = [](const std::string& part) {
        if (part.empty() || part.size() > 3) return false;
        for (const char c : part) {
            if (c < '0' || c > '9') return false;
        }
        return true;
    };
    for (const auto& part : parts) {
        if (!allDigits(part)) return false;
    }

    int h = 0;
    int m = 0;
    int s = 0;
    if (parts.size() == 3) {
        h = std::atoi(parts[0].c_str());
        m = std::atoi(parts[1].c_str());
        s = std::atoi(parts[2].c_str());
    } else {
        m = std::atoi(parts[0].c_str());
        s = std::atoi(parts[1].c_str());
    }
    const double frac = fraction.empty() ? 0.0 : std::atoi(fraction.c_str()) / 1000.0;
    seconds = h * 3600.0 + m * 60.0 + s + frac;
    return true;
}

namespace {

std::string formatWith(double seconds, char fractionSep, bool centiseconds) {
    if (!std::isfinite(seconds) || seconds < 0.0) seconds = 0.0;
    const long long totalMs = static_cast<long long>(std::llround(seconds * 1000.0));
    const long long h = totalMs / 3600000;
    const long long m = (totalMs % 3600000) / 60000;
    const long long s = (totalMs % 60000) / 1000;
    const long long ms = totalMs % 1000;
    char buf[64];
    if (centiseconds) {
        std::snprintf(buf, sizeof buf, "%lld:%02lld:%02lld.%02lld", h, m, s, ms / 10);
    } else {
        std::snprintf(buf, sizeof buf, "%02lld:%02lld:%02lld%c%03lld", h, m, s, fractionSep, ms);
    }
    return buf;
}

}  // namespace

std::string formatSrtTimestamp(double seconds) { return formatWith(seconds, ',', false); }
std::string formatVttTimestamp(double seconds) { return formatWith(seconds, '.', false); }
std::string formatAssTimestamp(double seconds) { return formatWith(seconds, '.', true); }

std::string formatDateTime(int64_t unixSeconds) {
    const std::time_t t = static_cast<std::time_t>(unixSeconds);
    std::tm tmValue{};
#if defined(_WIN32)
    localtime_s(&tmValue, &t);
#else
    localtime_r(&t, &tmValue);
#endif
    char buf[64];
    std::snprintf(buf, sizeof buf, "%04d-%02d-%02d %02d:%02d", tmValue.tm_year + 1900, tmValue.tm_mon + 1,
                  tmValue.tm_mday, tmValue.tm_hour, tmValue.tm_min);
    return buf;
}

std::string formatDate(int64_t unixSeconds) { return formatDateTime(unixSeconds).substr(0, 10); }

int64_t nowUnix() { return static_cast<int64_t>(std::time(nullptr)); }

}  // namespace mss::timeutil
