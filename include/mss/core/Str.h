#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace mss::str {

std::string_view trimView(std::string_view text);
std::string trim(std::string_view text);
std::string toLower(std::string_view text);
std::string toUpper(std::string_view text);
bool startsWith(std::string_view text, std::string_view prefix);
bool endsWith(std::string_view text, std::string_view suffix);
bool contains(std::string_view text, std::string_view needle);
std::vector<std::string> split(std::string_view text, char separator);
std::string join(const std::vector<std::string>& parts, std::string_view separator);
std::string replaceAll(std::string text, std::string_view from, std::string_view to);
std::string removeControlChars(std::string_view text);
std::string collapseSpaces(std::string_view text);

bool toInt(std::string_view text, int& out);
bool toDouble(std::string_view text, double& out);

// "1.5 GB", "820 MB" - binary units, matching the reference UI.
std::string formatBytes(int64_t bytes);
// "12:04" / "1:02:03". `forceHours` keeps the hours field.
std::string formatClock(double seconds, bool forceHours = false);
// Compact duration for cards: "1h 42m", "48m", "3m".
std::string formatDurationShort(double seconds);

bool hasArabic(std::string_view utf8);
bool isRtlText(std::string_view utf8);
std::string stripHtmlTags(std::string_view text);

// Case-insensitive natural ordering: "Ep 2" sorts before "Ep 10".
int naturalCompare(std::string_view a, std::string_view b);

}  // namespace mss::str
