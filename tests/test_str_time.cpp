#include <string>

#include "mss/core/Str.h"
#include "mss/core/Time.h"
#include "test_framework.h"

using namespace mss;

TEST(str_trim_and_case) {
    CHECK_EQ(str::trim("  hello  "), std::string("hello"));
    CHECK_EQ(str::trim("\t\n"), std::string(""));
    CHECK_EQ(str::toLower("MSS Player"), std::string("mss player"));
    CHECK_EQ(str::toUpper("mss"), std::string("MSS"));
    CHECK(str::startsWith("MSS Player", "MSS"));
    CHECK(str::endsWith("movie.mkv", ".mkv"));
    CHECK(!str::endsWith("movie.mkv", ".mp4"));
}

TEST(str_split_join) {
    const auto parts = str::split("a,b,,c", ',');
    CHECK_EQ(parts.size(), static_cast<size_t>(4));
    CHECK_EQ(parts[2], std::string(""));
    CHECK_EQ(str::join({"x", "y", "z"}, "-"), std::string("x-y-z"));
    CHECK_EQ(str::replaceAll("a.b.c", ".", " "), std::string("a b c"));
    CHECK_EQ(str::collapseSpaces("  a   b  "), std::string("a b"));
}

TEST(str_format_clock) {
    CHECK_EQ(str::formatClock(0), std::string("0:00"));
    CHECK_EQ(str::formatClock(59), std::string("0:59"));
    CHECK_EQ(str::formatClock(61), std::string("1:01"));
    CHECK_EQ(str::formatClock(3723), std::string("1:02:03"));
    CHECK_EQ(str::formatClock(3723, true), std::string("1:02:03"));
    CHECK_EQ(str::formatClock(-5), std::string("0:00"));
    CHECK_EQ(str::formatDurationShort(6120), std::string("1h 42m"));
    CHECK_EQ(str::formatDurationShort(600), std::string("10m"));
}

TEST(str_format_bytes) {
    CHECK_EQ(str::formatBytes(512), std::string("512 B"));
    CHECK_EQ(str::formatBytes(1536), std::string("1.50 KB"));
    CHECK_EQ(str::formatBytes(1024LL * 1024 * 820), std::string("820 MB"));
    CHECK_EQ(str::formatBytes(4LL * 1024 * 1024 * 1024), std::string("4.00 GB"));
}

TEST(str_natural_compare) {
    CHECK(str::naturalCompare("Ep 2", "Ep 10") < 0);
    CHECK(str::naturalCompare("Ep 10", "Ep 2") > 0);
    CHECK(str::naturalCompare("abc", "ABC") == 0);
    CHECK(str::naturalCompare("S01E02", "S01E10") < 0);
    CHECK(str::naturalCompare("a", "ab") < 0);
}

TEST(str_arabic_detection) {
    CHECK(str::hasArabic("مرحبا بالعالم"));
    CHECK(!str::hasArabic("hello world"));
    CHECK(str::isRtlText("مسلسل عربي"));
    CHECK(!str::isRtlText("English subtitle"));
    CHECK(str::isRtlText("مشغل MSS"));
}

TEST(time_parse_srt_style) {
    double seconds = 0.0;
    CHECK(timeutil::parseTimestamp("00:00:01,000", seconds));
    CHECK_NEAR(seconds, 1.0, 1e-9);
    CHECK(timeutil::parseTimestamp("01:02:03,500", seconds));
    CHECK_NEAR(seconds, 3723.5, 1e-9);
    CHECK(timeutil::parseTimestamp("00:00:05", seconds));
    CHECK_NEAR(seconds, 5.0, 1e-9);
    CHECK(timeutil::parseTimestamp("00:01.250", seconds));
    CHECK_NEAR(seconds, 1.25, 1e-9);
    CHECK(!timeutil::parseTimestamp("not a time", seconds));
    CHECK(!timeutil::parseTimestamp("", seconds));
}

TEST(time_format_roundtrip) {
    const double value = 3723.456;
    double parsed = 0.0;
    CHECK(timeutil::parseTimestamp(timeutil::formatSrtTimestamp(value), parsed));
    CHECK_NEAR(parsed, value, 0.002);
    CHECK(timeutil::parseTimestamp(timeutil::formatVttTimestamp(value), parsed));
    CHECK_NEAR(parsed, value, 0.002);
    CHECK_EQ(timeutil::formatSrtTimestamp(0.0), std::string("00:00:00,000"));
    CHECK_EQ(timeutil::formatAssTimestamp(1.5), std::string("0:00:01.50"));
}

TEST(time_parse_ass_style) {
    double seconds = 0.0;
    CHECK(timeutil::parseTimestamp("0:00:01.50", seconds));
    CHECK_NEAR(seconds, 1.5, 1e-9);
    CHECK(timeutil::parseTimestamp("0:12:34.99", seconds));
    CHECK_NEAR(seconds, 754.99, 1e-6);
}
