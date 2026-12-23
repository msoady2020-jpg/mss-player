#pragma once

#include <string>
#include <string_view>

namespace mss::timeutil {

// Parses "HH:MM:SS,mmm", "HH:MM:SS.mmm", "MM:SS.mmm" and ASS style "H:MM:SS.cc".
// Returns false when the text is not a timestamp.
bool parseTimestamp(std::string_view text, double& seconds);

// Formats for the given container. SRT uses a comma, VTT a dot, ASS centiseconds.
std::string formatSrtTimestamp(double seconds);
std::string formatVttTimestamp(double seconds);
std::string formatAssTimestamp(double seconds);

// Unix epoch seconds -> "2026-12-23 01:58" in local time (ISO-ish, sortable).
std::string formatDateTime(int64_t unixSeconds);
std::string formatDate(int64_t unixSeconds);

int64_t nowUnix();

}  // namespace mss::timeutil
