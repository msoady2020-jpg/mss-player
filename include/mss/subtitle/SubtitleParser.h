#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "mss/core/Result.h"
#include "mss/core/Types.h"

namespace mss::sub {

SubtitleFormat formatFromPath(const std::string& path);
SubtitleFormat formatFromText(std::string_view text, const std::string& pathHint = {});

// Decodes subtitle bytes to UTF-8. Handles UTF-8 (with or without BOM),
// UTF-16 LE/BE and falls back to Windows-1256 for legacy Arabic files, then to
// Latin-1. Legacy files are common in Arabic subtitle archives.
std::string decodeToUtf8(std::string_view bytes);

Result<SubtitleTrackData> parseText(std::string_view utf8Text, const std::string& pathHint = {});
Result<SubtitleTrackData> parseFile(const std::string& path);

std::vector<SubtitleCue> parseSrt(std::string_view text);
std::vector<SubtitleCue> parseVtt(std::string_view text);
std::vector<SubtitleCue> parseAss(std::string_view text);
std::vector<SubtitleCue> parseSubViewer(std::string_view text);

// Cue active at `timeSec`, including the user delay. Binary search; returns the
// first match when cues overlap (dual-line dialogue).
const SubtitleCue* cueAt(const std::vector<SubtitleCue>& cues, double timeSec, double delaySec = 0.0);

// Returns every cue visible at `timeSec` (up to `maxLines`), so stacked dialogue
// and dual subtitles both work.
std::vector<const SubtitleCue*> cuesAt(const std::vector<SubtitleCue>& cues, double timeSec,
                                       double delaySec = 0.0, size_t maxLines = 3);

void applyDelay(std::vector<SubtitleCue>& cues, double deltaSec);
void clampCues(std::vector<SubtitleCue>& cues, double durationSec);
size_t countCuesInRange(const std::vector<SubtitleCue>& cues, double fromSec, double toSec);

// Joins a primary and a secondary track into one display list, keeping the
// secondary under the primary. Used by the "two subtitles at once" feature.
std::vector<SubtitleCue> mergeTracks(const std::vector<SubtitleCue>& primary,
                                     const std::vector<SubtitleCue>& secondary);

std::string cuesToSrt(const std::vector<SubtitleCue>& cues);

}  // namespace mss::sub
