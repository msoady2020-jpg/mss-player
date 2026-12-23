#include "mss/subtitle/SubtitleParser.h"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <sstream>

#include "Cp1256Table.h"
#include "mss/core/Fs.h"
#include "mss/core/Json.h"  // appendUtf8
#include "mss/core/Log.h"
#include "mss/core/Str.h"
#include "mss/core/Time.h"

namespace mss::sub {
namespace {

bool isValidUtf8(std::string_view bytes) {
    size_t i = 0;
    while (i < bytes.size()) {
        const unsigned char c = static_cast<unsigned char>(bytes[i]);
        if (c < 0x80) {
            ++i;
            continue;
        }
        size_t extra = 0;
        if ((c & 0xE0) == 0xC0) extra = 1;
        else if ((c & 0xF0) == 0xE0) extra = 2;
        else if ((c & 0xF8) == 0xF0) extra = 3;
        else return false;
        if (i + extra >= bytes.size()) return false;
        for (size_t k = 1; k <= extra; ++k) {
            if ((static_cast<unsigned char>(bytes[i + k]) & 0xC0) != 0x80) return false;
        }
        i += extra + 1;
    }
    return true;
}

std::string decodeCp1256(std::string_view bytes) {
    std::string out;
    out.reserve(bytes.size() * 2);
    for (const char ch : bytes) {
        const unsigned char b = static_cast<unsigned char>(ch);
        if (b < 0x80) {
            out.push_back(ch);
        } else {
            const uint16_t cp = cp1256::kHigh[b - 0x80];
            if (cp == 0) out.push_back('?');
            else appendUtf8(out, cp);
        }
    }
    return out;
}

std::string decodeLatin1(std::string_view bytes) {
    std::string out;
    out.reserve(bytes.size() * 2);
    for (const char ch : bytes) appendUtf8(out, static_cast<unsigned char>(ch));
    return out;
}

std::vector<std::string> splitBlocks(std::string_view text) {
    std::vector<std::string> blocks;
    std::string current;
    std::istringstream stream{std::string(text)};
    std::string line;
    while (std::getline(stream, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (str::trimView(line).empty()) {
            if (!str::trimView(current).empty()) blocks.push_back(current);
            current.clear();
            continue;
        }
        if (!current.empty()) current.push_back('\n');
        current += line;
    }
    if (!str::trimView(current).empty()) blocks.push_back(current);
    return blocks;
}

std::string cleanAssText(std::string text, std::string& align, bool& italic) {
    std::string out;
    size_t i = 0;
    while (i < text.size()) {
        if (text[i] == '{') {
            const size_t close = text.find('}', i);
            if (close == std::string::npos) break;
            const std::string tag = text.substr(i + 1, close - i - 1);
            if (tag.find("an8") != std::string::npos || tag.find("an9") != std::string::npos) align = "center";
            if (tag.find("an1") != std::string::npos || tag.find("an2") != std::string::npos ||
                tag.find("an3") != std::string::npos) {
                align = "left";
            }
            if (tag.find("an4") != std::string::npos || tag.find("an5") != std::string::npos ||
                tag.find("an6") != std::string::npos) {
                align = "center";
            }
            if (tag.find("an7") != std::string::npos || tag.find("an8") != std::string::npos ||
                tag.find("an9") != std::string::npos) {
                align = "center";
            }
            if (tag.find("i1") != std::string::npos) italic = true;
            if (tag.find("i0") != std::string::npos) italic = false;
            i = close + 1;
            continue;
        }
        out.push_back(text[i]);
        ++i;
    }
    out = str::replaceAll(out, "\\N", "\n");
    out = str::replaceAll(out, "\\n", "\n");
    out = str::replaceAll(out, "\\h", " ");
    return str::trim(out);
}

std::string stripMarkup(std::string_view text) {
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
    return str::trim(out);
}

SubtitleCueStyle styleFromAssColour(const std::string& value) {
    SubtitleCueStyle style;
    // &HAABBGGRR or &HBBGGRR
    std::string hex = value;
    const size_t amp = hex.find("&H");
    if (amp == std::string::npos) return style;
    hex = hex.substr(amp + 2);
    for (auto& c : hex) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    while (!hex.empty() && !std::isxdigit(static_cast<unsigned char>(hex.back()))) hex.pop_back();
    if (hex.size() == 6) hex = "00" + hex;
    if (hex.size() < 8) return style;
    const std::string bb = hex.substr(2, 2);
    const std::string gg = hex.substr(4, 2);
    const std::string rr = hex.substr(6, 2);
    style.color = "#" + str::toLower(rr + gg + bb);
    return style;
}

}  // namespace

std::string decodeToUtf8(std::string_view bytes) {
    if (bytes.size() >= 3 && static_cast<unsigned char>(bytes[0]) == 0xEF &&
        static_cast<unsigned char>(bytes[1]) == 0xBB && static_cast<unsigned char>(bytes[2]) == 0xBF) {
        return std::string(bytes.substr(3));
    }
    if (bytes.size() >= 2 && static_cast<unsigned char>(bytes[0]) == 0xFF &&
        static_cast<unsigned char>(bytes[1]) == 0xFE) {
        std::string out;
        for (size_t i = 2; i + 1 < bytes.size(); i += 2) {
            const uint32_t cp = static_cast<unsigned char>(bytes[i]) |
                                (static_cast<unsigned char>(bytes[i + 1]) << 8);
            appendUtf8(out, cp);
        }
        return out;
    }
    if (bytes.size() >= 2 && static_cast<unsigned char>(bytes[0]) == 0xFE &&
        static_cast<unsigned char>(bytes[1]) == 0xFF) {
        std::string out;
        for (size_t i = 2; i + 1 < bytes.size(); i += 2) {
            const uint32_t cp = (static_cast<unsigned char>(bytes[i]) << 8) |
                                static_cast<unsigned char>(bytes[i + 1]);
            appendUtf8(out, cp);
        }
        return out;
    }
    if (isValidUtf8(bytes)) return std::string(bytes);

    // Not UTF-8. Arabic subtitle archives are overwhelmingly Windows-1256; use it
    // when the bytes fall in the Arabic range, otherwise Latin-1.
    size_t arabicBytes = 0;
    for (const char ch : bytes) {
        const unsigned char b = static_cast<unsigned char>(ch);
        if (b >= 0xC1 && b <= 0xEF) ++arabicBytes;
    }
    return arabicBytes > 0 ? decodeCp1256(bytes) : decodeLatin1(bytes);
}

SubtitleFormat formatFromPath(const std::string& path) {
    const std::string ext = fs::extensionLower(path);
    if (ext == "srt") return SubtitleFormat::Srt;
    if (ext == "vtt") return SubtitleFormat::Vtt;
    if (ext == "ass") return SubtitleFormat::Ass;
    if (ext == "ssa") return SubtitleFormat::Ssa;
    if (ext == "sub" || ext == "sbv") return SubtitleFormat::SubViewer;
    return SubtitleFormat::Unknown;
}

SubtitleFormat formatFromText(std::string_view text, const std::string& pathHint) {
    const SubtitleFormat byPath = formatFromPath(pathHint);
    if (byPath != SubtitleFormat::Unknown) return byPath;
    if (text.find("[Script Info]") != std::string_view::npos || text.find("[Events]") != std::string_view::npos) {
        return SubtitleFormat::Ass;
    }
    if (str::startsWith(str::trimView(text), "WEBVTT")) return SubtitleFormat::Vtt;
    if (text.find("-->") != std::string_view::npos) return SubtitleFormat::Srt;
    return SubtitleFormat::Unknown;
}

std::vector<SubtitleCue> parseSrt(std::string_view text) {
    std::vector<SubtitleCue> cues;
    for (const auto& block : splitBlocks(text)) {
        std::istringstream stream(block);
        std::string line;
        double start = 0.0;
        double end = 0.0;
        bool haveTime = false;
        std::string body;
        bool bodyStarted = false;
        while (std::getline(stream, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (!haveTime) {
                const size_t arrow = line.find("-->");
                if (arrow == std::string::npos) continue;
                const std::string left = std::string(str::trimView(std::string_view(line).substr(0, arrow)));
                std::string right = std::string(str::trimView(std::string_view(line).substr(arrow + 3)));
                // Strip VTT cue settings after the timestamp.
                const size_t space = right.find(' ');
                if (space != std::string::npos) right = right.substr(0, space);
                if (!timeutil::parseTimestamp(left, start)) continue;
                if (!timeutil::parseTimestamp(right, end)) end = start + 3.0;
                haveTime = true;
                continue;
            }
            if (bodyStarted) body.push_back('\n');
            body += line;
            bodyStarted = true;
        }
        if (!haveTime) continue;
        const std::string clean = stripMarkup(body);
        if (clean.empty()) continue;
        SubtitleCue cue;
        cue.startSec = start;
        cue.endSec = end > start ? end : start + 3.0;
        cue.text = clean;
        cues.push_back(std::move(cue));
    }
    std::sort(cues.begin(), cues.end(), [](const SubtitleCue& a, const SubtitleCue& b) {
        return a.startSec < b.startSec;
    });
    return cues;
}

std::vector<SubtitleCue> parseVtt(std::string_view text) {
    std::vector<SubtitleCue> cues;
    for (const auto& block : splitBlocks(text)) {
        const std::string head = str::toUpper(std::string(str::trimView(block)));
        if (str::startsWith(head, "WEBVTT") || str::startsWith(head, "NOTE") || str::startsWith(head, "STYLE") ||
            str::startsWith(head, "REGION")) {
            continue;
        }
        std::istringstream stream(block);
        std::string line;
        bool foundTiming = false;
        double start = 0.0;
        double end = 0.0;
        std::string body;
        while (std::getline(stream, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (!foundTiming) {
                const size_t arrow = line.find("-->");
                if (arrow == std::string::npos) continue;  // cue identifier
                const std::string left = std::string(str::trimView(std::string_view(line).substr(0, arrow)));
                std::string right = std::string(str::trimView(std::string_view(line).substr(arrow + 3)));
                const size_t space = right.find(' ');
                if (space != std::string::npos) right = right.substr(0, space);
                if (!timeutil::parseTimestamp(left, start)) break;
                if (!timeutil::parseTimestamp(right, end)) end = start + 3.0;
                foundTiming = true;
                continue;
            }
            if (!body.empty()) body.push_back('\n');
            body += stripMarkup(line);
        }
        if (!foundTiming || str::trimView(body).empty()) continue;
        SubtitleCue cue;
        cue.startSec = start;
        cue.endSec = end > start ? end : start + 3.0;
        cue.text = str::trim(body);
        cues.push_back(std::move(cue));
    }
    std::sort(cues.begin(), cues.end(), [](const SubtitleCue& a, const SubtitleCue& b) {
        return a.startSec < b.startSec;
    });
    return cues;
}

std::vector<SubtitleCue> parseAss(std::string_view text) {
    std::vector<SubtitleCue> cues;
    enum class Section { None, ScriptInfo, Styles, Events } section = Section::None;
    std::vector<std::string> eventFormat;
    std::vector<std::string> styleFormat;
    SubtitleCueStyle defaultStyle;
    std::string defaultAlign = "center";

    std::istringstream stream{std::string(text)};
    std::string line;
    while (std::getline(stream, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        const std::string trimmed = str::trim(line);
        if (trimmed.empty()) continue;
        if (trimmed.front() == '[' && trimmed.back() == ']') {
            const std::string name = str::toLower(trimmed);
            if (name.find("script info") != std::string::npos) section = Section::ScriptInfo;
            else if (name.find("styles") != std::string::npos) section = Section::Styles;
            else if (name.find("events") != std::string::npos) section = Section::Events;
            else section = Section::None;
            continue;
        }
        const size_t colon = trimmed.find(':');
        if (colon == std::string::npos) continue;
        const std::string key = str::toLower(str::trimView(std::string_view(trimmed).substr(0, colon)));
        const std::string value = str::trim(std::string_view(trimmed).substr(colon + 1));

        if (key == "format") {
            std::vector<std::string> fields;
            for (const auto& part : str::split(value, ',')) fields.push_back(str::toLower(str::trim(part)));
            if (section == Section::Events) eventFormat = std::move(fields);
            else if (section == Section::Styles) styleFormat = std::move(fields);
            continue;
        }
        if (key == "style" && section == Section::Styles) {
            std::vector<std::string> parts = str::split(value, ',');
            SubtitleCueStyle style;
            for (size_t i = 0; i < parts.size() && i < styleFormat.size(); ++i) {
                const std::string& field = styleFormat[i];
                if (field == "fontsize") {
                    double size = 0.0;
                    if (str::toDouble(parts[i], size)) style.size = static_cast<int>(size);
                } else if (field == "primarycolour") {
                    style = styleFromAssColour(parts[i]);
                } else if (field == "bold") {
                    style.bold = str::trim(parts[i]) == "-1" || str::trim(parts[i]) == "1";
                } else if (field == "italic") {
                    style.italic = str::trim(parts[i]) == "-1" || str::trim(parts[i]) == "1";
                } else if (field == "alignment") {
                    int alignment = 0;
                    if (str::toInt(parts[i], alignment)) {
                        style.align = (alignment == 1 || alignment == 4 || alignment == 7) ? "left"
                                       : (alignment == 3 || alignment == 6 || alignment == 9) ? "right"
                                                                                              : "center";
                    }
                }
            }
            if (defaultStyle.color.empty()) defaultStyle = style;
            continue;
        }
        if (key == "dialogue" && section == Section::Events) {
            std::vector<std::string> parts;
            if (!eventFormat.empty()) {
                std::string rest = value;
                for (size_t i = 0; i + 1 < eventFormat.size(); ++i) {
                    const size_t comma = rest.find(',');
                    if (comma == std::string::npos) break;
                    parts.push_back(rest.substr(0, comma));
                    rest = rest.substr(comma + 1);
                }
                parts.push_back(rest);
            } else {
                parts = str::split(value, ',');
            }
            auto field = [&](const char* name) -> std::string {
                for (size_t i = 0; i < eventFormat.size() && i < parts.size(); ++i) {
                    if (eventFormat[i] == name) return parts[i];
                }
                return {};
            };
            double start = 0.0;
            double end = 0.0;
            if (!timeutil::parseTimestamp(field("start"), start)) continue;
            if (!timeutil::parseTimestamp(field("end"), end)) end = start + 3.0;
            std::string align = defaultStyle.align.empty() ? defaultAlign : defaultStyle.align;
            bool italic = false;
            const std::string body = cleanAssText(field("text"), align, italic);
            if (body.empty()) continue;
            SubtitleCue cue;
            cue.startSec = start;
            cue.endSec = end > start ? end : start + 3.0;
            cue.text = body;
            cue.style = defaultStyle;
            cue.style.align = align;
            if (italic) cue.style.italic = true;
            cues.push_back(std::move(cue));
            continue;
        }
    }
    std::sort(cues.begin(), cues.end(), [](const SubtitleCue& a, const SubtitleCue& b) {
        return a.startSec < b.startSec;
    });
    return cues;
}

std::vector<SubtitleCue> parseSubViewer(std::string_view text) {
    std::vector<SubtitleCue> cues;
    for (const auto& block : splitBlocks(text)) {
        std::istringstream stream(block);
        std::string line;
        // Skip headers such as [INFORMATION] or [SUBTITLE] until a timing line.
        double start = 0.0;
        double end = 0.0;
        bool foundTiming = false;
        while (std::getline(stream, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            const size_t comma = line.find(',');
            if (comma == std::string::npos) continue;
            if (!timeutil::parseTimestamp(line.substr(0, comma), start)) continue;
            if (!timeutil::parseTimestamp(line.substr(comma + 1), end)) end = start + 3.0;
            foundTiming = true;
            break;
        }
        if (!foundTiming) continue;
        std::string body;
        while (std::getline(stream, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (!body.empty()) body.push_back('\n');
            body += str::replaceAll(line, "|", "\n");
        }
        const std::string clean = stripMarkup(body);
        if (clean.empty()) continue;
        SubtitleCue cue;
        cue.startSec = start;
        cue.endSec = end > start ? end : start + 3.0;
        cue.text = clean;
        cues.push_back(std::move(cue));
    }
    return cues;
}

Result<SubtitleTrackData> parseText(std::string_view utf8Text, const std::string& pathHint) {
    SubtitleTrackData track;
    track.path = pathHint;
    track.format = formatFromText(utf8Text, pathHint);
    track.source = pathHint.empty() ? SubtitleSource::None : SubtitleSource::External;
    const std::string text = decodeToUtf8(utf8Text);
    switch (track.format) {
        case SubtitleFormat::Srt: track.cues = parseSrt(text); break;
        case SubtitleFormat::Vtt: track.cues = parseVtt(text); break;
        case SubtitleFormat::Ass:
        case SubtitleFormat::Ssa: track.cues = parseAss(text); break;
        case SubtitleFormat::SubViewer: track.cues = parseSubViewer(text); break;
        default:
            track.cues = parseSrt(text);
            if (track.cues.empty()) track.cues = parseAss(text);
            break;
    }
    if (track.cues.empty()) {
        track.error = "no subtitle cues found";
        return Result<SubtitleTrackData>(Error(track.error));
    }
    return Result<SubtitleTrackData>(std::move(track));
}

Result<SubtitleTrackData> parseFile(const std::string& path) {
    std::string bytes;
    if (!fs::readFile(path, bytes)) {
        return Result<SubtitleTrackData>(Error("cannot read subtitle file: " + path));
    }
    auto parsed = parseText(bytes, path);
    if (parsed) {
        parsed.value().path = path;
        parsed.value().source = SubtitleSource::External;
    }
    return parsed;
}

const SubtitleCue* cueAt(const std::vector<SubtitleCue>& cues, double timeSec, double delaySec) {
    const double t = timeSec - delaySec;
    if (cues.empty()) return nullptr;
    size_t lo = 0;
    size_t hi = cues.size();
    while (lo < hi) {
        const size_t mid = lo + (hi - lo) / 2;
        if (cues[mid].startSec <= t) lo = mid + 1;
        else hi = mid;
    }
    if (lo == 0) return nullptr;
    for (size_t i = lo; i-- > 0;) {
        if (t <= cues[i].endSec) return &cues[i];
        if (i + 1 < lo && cues[i].endSec < t && cues[lo - 1].startSec > t) break;
        if (i == 0) break;
        if (cues[i].startSec < t - 30.0) break;
    }
    return nullptr;
}

std::vector<const SubtitleCue*> cuesAt(const std::vector<SubtitleCue>& cues, double timeSec, double delaySec,
                                       size_t maxLines) {
    std::vector<const SubtitleCue*> active;
    const double t = timeSec - delaySec;
    if (cues.empty()) return active;
    size_t lo = 0;
    size_t hi = cues.size();
    while (lo < hi) {
        const size_t mid = lo + (hi - lo) / 2;
        if (cues[mid].startSec <= t) lo = mid + 1;
        else hi = mid;
    }
    for (size_t i = lo; i-- > 0 && active.size() < maxLines;) {
        if (cues[i].startSec < t - 60.0) break;
        if (t >= cues[i].startSec && t <= cues[i].endSec) active.push_back(&cues[i]);
    }
    std::reverse(active.begin(), active.end());
    return active;
}

void applyDelay(std::vector<SubtitleCue>& cues, double deltaSec) {
    for (auto& cue : cues) {
        cue.startSec += deltaSec;
        cue.endSec += deltaSec;
        if (cue.startSec < 0.0) cue.startSec = 0.0;
        if (cue.endSec < cue.startSec) cue.endSec = cue.startSec;
    }
    std::sort(cues.begin(), cues.end(), [](const SubtitleCue& a, const SubtitleCue& b) {
        return a.startSec < b.startSec;
    });
}

void clampCues(std::vector<SubtitleCue>& cues, double durationSec) {
    if (!(durationSec > 0.0)) return;
    for (auto& cue : cues) {
        if (cue.startSec > durationSec) cue.startSec = durationSec;
        if (cue.endSec > durationSec) cue.endSec = durationSec;
        if (cue.endSec < cue.startSec) cue.endSec = cue.startSec;
    }
}

size_t countCuesInRange(const std::vector<SubtitleCue>& cues, double fromSec, double toSec) {
    size_t count = 0;
    for (const auto& cue : cues) {
        if (cue.endSec >= fromSec && cue.startSec <= toSec) ++count;
    }
    return count;
}

std::vector<SubtitleCue> mergeTracks(const std::vector<SubtitleCue>& primary,
                                     const std::vector<SubtitleCue>& secondary) {
    std::vector<SubtitleCue> merged = primary;
    for (const auto& extra : secondary) {
        bool attached = false;
        for (auto& cue : merged) {
            if (extra.startSec < cue.endSec && extra.endSec > cue.startSec) {
                cue.text += "\n" + extra.text;
                cue.startSec = std::min(cue.startSec, extra.startSec);
                cue.endSec = std::max(cue.endSec, extra.endSec);
                attached = true;
                break;
            }
        }
        if (!attached) merged.push_back(extra);
    }
    std::sort(merged.begin(), merged.end(), [](const SubtitleCue& a, const SubtitleCue& b) {
        return a.startSec < b.startSec;
    });
    return merged;
}

std::string cuesToSrt(const std::vector<SubtitleCue>& cues) {
    std::string out;
    int index = 1;
    for (const auto& cue : cues) {
        out += std::to_string(index++) + "\n";
        out += timeutil::formatSrtTimestamp(cue.startSec) + " --> " + timeutil::formatSrtTimestamp(cue.endSec) + "\n";
        out += cue.text + "\n\n";
    }
    return out;
}

}  // namespace mss::sub
