#include <string>

#include "mss/subtitle/SubtitleParser.h"
#include "test_framework.h"

using namespace mss;
using namespace mss::sub;

namespace {

const char* kSrt = R"(1
00:00:01,000 --> 00:00:03,500
Hello <i>world</i>

2
00:00:04,000 --> 00:00:06,000
Second line
of the cue

3
00:00:07,000 --> 00:00:09,000
مرحبا بالعالم
)";

const char* kVtt = R"(WEBVTT

NOTE this is a comment

cue-1
00:01.000 --> 00:03.000 align:start position:10%
Hello VTT

00:00:04.500 --> 00:00:06.000
Second <c.yellow>cue</c>
)";

const char* kAss = R"([Script Info]
Title: Test
ScriptType: v4.00+

[V4+ Styles]
Format: Name, Fontname, Fontsize, PrimaryColour, Bold, Italic, Alignment
Style: Default,Arial,48,&H00FFFFFF,0,0,2

[Events]
Format: Layer, Start, End, Style, Name, MarginL, MarginR, MarginV, Effect, Text
Dialogue: 0,0:00:01.00,0:00:03.00,Default,,0,0,0,,{\an8}Top line\NSecond line
Dialogue: 0,0:00:04.00,0:00:05.50,Default,,0,0,0,,Text with, commas, inside
)";

const char* kSubViewer = R"([INFORMATION]
[TITLE] Test

[SUBTITLE]
00:00:01.00,00:00:03.00
First line|Second line

00:00:04.00,00:00:05.00
Next cue
)";

}  // namespace

TEST(subtitle_parse_srt) {
    const auto cues = parseSrt(kSrt);
    CHECK_EQ(cues.size(), static_cast<size_t>(3));
    CHECK_NEAR(cues[0].startSec, 1.0, 1e-6);
    CHECK_NEAR(cues[0].endSec, 3.5, 1e-6);
    CHECK_EQ(cues[0].text, std::string("Hello world"));
    CHECK_EQ(cues[1].text, std::string("Second line\nof the cue"));
    CHECK(cues[2].text.find("مرحبا") != std::string::npos);
}

TEST(subtitle_parse_vtt) {
    const auto cues = parseVtt(kVtt);
    CHECK_EQ(cues.size(), static_cast<size_t>(2));
    CHECK_NEAR(cues[0].startSec, 1.0, 1e-6);
    CHECK_EQ(cues[0].text, std::string("Hello VTT"));
    CHECK_NEAR(cues[1].startSec, 4.5, 1e-6);
    CHECK_EQ(cues[1].text, std::string("Second cue"));
}

TEST(subtitle_parse_ass) {
    const auto cues = parseAss(kAss);
    CHECK_EQ(cues.size(), static_cast<size_t>(2));
    CHECK_EQ(cues[0].text, std::string("Top line\nSecond line"));
    CHECK_EQ(cues[0].style.align, std::string("center"));
    CHECK_EQ(cues[1].text, std::string("Text with, commas, inside"));
    CHECK_NEAR(cues[1].endSec, 5.5, 1e-6);
}

TEST(subtitle_parse_subviewer) {
    const auto cues = parseSubViewer(kSubViewer);
    CHECK_EQ(cues.size(), static_cast<size_t>(2));
    CHECK_EQ(cues[0].text, std::string("First line\nSecond line"));
}

TEST(subtitle_format_detection) {
    CHECK(formatFromPath("movie.srt") == SubtitleFormat::Srt);
    CHECK(formatFromPath("movie.ASS") == SubtitleFormat::Ass);
    CHECK(formatFromPath("movie.ssa") == SubtitleFormat::Ssa);
    CHECK(formatFromPath("movie.vtt") == SubtitleFormat::Vtt);
    CHECK(formatFromText(kAss) == SubtitleFormat::Ass);
    CHECK(formatFromText(kVtt) == SubtitleFormat::Vtt);
    CHECK(formatFromText(kSrt) == SubtitleFormat::Srt);
}

TEST(subtitle_parse_text_reports_cues) {
    auto parsed = parseText(kSrt, "movie.srt");
    CHECK(parsed.ok());
    CHECK_EQ(parsed.value().cues.size(), static_cast<size_t>(3));
    CHECK(parsed.value().format == SubtitleFormat::Srt);
    CHECK_EQ(parsed.value().path, std::string("movie.srt"));

    auto empty = parseText("nothing useful here", "bad.srt");
    CHECK(!empty.ok());
}

TEST(subtitle_decode_cp1256) {
    // "مرحبا" encoded as Windows-1256.
    const std::string bytes = "\xE3\xD1\xCD\xC8\xC7";
    const std::string decoded = decodeToUtf8(bytes);
    CHECK_EQ(decoded, std::string("مرحبا"));
    CHECK_EQ(decodeToUtf8("\xEF\xBB\xBFhello"), std::string("hello"));
    CHECK_EQ(decodeToUtf8("plain utf8"), std::string("plain utf8"));
}

TEST(subtitle_cue_lookup) {
    const auto cues = parseSrt(kSrt);
    CHECK(cueAt(cues, 2.0) != nullptr);
    CHECK_EQ(cueAt(cues, 2.0)->text, std::string("Hello world"));
    CHECK(cueAt(cues, 3.6) == nullptr);
    CHECK(cueAt(cues, 0.5) == nullptr);
    CHECK(cueAt(cues, 4.5) != nullptr);

    // A negative delay shows cues earlier; a positive one shows them later.
    CHECK(cueAt(cues, 0.5, -1.0) != nullptr);
    CHECK(cueAt(cues, 0.5, 1.0) == nullptr);
    CHECK(cueAt(cues, 2.0, 1.0) != nullptr);

    const auto active = cuesAt(cues, 2.0);
    CHECK_EQ(active.size(), static_cast<size_t>(1));
}

TEST(subtitle_delay_and_clamp) {
    auto cues = parseSrt(kSrt);
    applyDelay(cues, -0.5);
    CHECK_NEAR(cues[0].startSec, 0.5, 1e-6);
    clampCues(cues, 5.0);
    CHECK(cues.back().endSec <= 5.0);
}

TEST(subtitle_merge_tracks) {
    std::vector<SubtitleCue> a{{0.0, 2.0, "English", {}}};
    std::vector<SubtitleCue> b{{0.5, 2.5, "عربي", {}}};
    const auto merged = mergeTracks(a, b);
    CHECK_EQ(merged.size(), static_cast<size_t>(1));
    CHECK(merged[0].text.find("English") != std::string::npos);
    CHECK(merged[0].text.find("عربي") != std::string::npos);
    CHECK_NEAR(merged[0].startSec, 0.0, 1e-9);
    CHECK_NEAR(merged[0].endSec, 2.5, 1e-9);
}

TEST(subtitle_srt_export) {
    const auto cues = parseSrt(kSrt);
    const std::string exported = cuesToSrt(cues);
    const auto reparsed = parseSrt(exported);
    CHECK_EQ(reparsed.size(), cues.size());
    CHECK_EQ(reparsed[0].text, cues[0].text);
    CHECK_NEAR(reparsed[2].startSec, cues[2].startSec, 1e-3);
}
