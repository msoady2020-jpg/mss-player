#include "mss/subtitle/ArabicShaper.h"

#include <cstdint>

#include "mss/core/Json.h"  // appendUtf8
#include "mss/core/Str.h"

namespace mss::sub {
namespace {

constexpr uint32_t kLam = 0x0644;
constexpr uint32_t kTatweel = 0x0640;

struct LetterForms {
    uint32_t base;
    uint32_t isolated;
    uint32_t finalForm;
    uint32_t initialForm;
    uint32_t medialForm;
    bool dual;          // connects to the following letter as well
    bool rightJoining;  // connects to the preceding letter
};

// Unicode Arabic presentation forms (U+FE70..U+FEFC).
const LetterForms kLetters[] = {
    {0x0621, 0xFE80, 0, 0, 0, false, false},          // hamza
    {0x0622, 0xFE81, 0xFE82, 0, 0, false, true},       // alef with madda
    {0x0623, 0xFE83, 0xFE84, 0, 0, false, true},       // alef with hamza above
    {0x0624, 0xFE85, 0xFE86, 0, 0, false, true},       // waw with hamza
    {0x0625, 0xFE87, 0xFE88, 0, 0, false, true},       // alef with hamza below
    {0x0626, 0xFE89, 0xFE8A, 0xFE8B, 0xFE8C, true, true},   // yeh with hamza
    {0x0627, 0xFE8D, 0xFE8E, 0, 0, false, true},       // alef
    {0x0628, 0xFE8F, 0xFE90, 0xFE91, 0xFE92, true, true},
    {0x0629, 0xFE93, 0xFE94, 0, 0, false, true},       // teh marbuta
    {0x062A, 0xFE95, 0xFE96, 0xFE97, 0xFE98, true, true},
    {0x062B, 0xFE99, 0xFE9A, 0xFE9B, 0xFE9C, true, true},
    {0x062C, 0xFE9D, 0xFE9E, 0xFE9F, 0xFEA0, true, true},
    {0x062D, 0xFEA1, 0xFEA2, 0xFEA3, 0xFEA4, true, true},
    {0x062E, 0xFEA5, 0xFEA6, 0xFEA7, 0xFEA8, true, true},
    {0x062F, 0xFEA9, 0xFEAA, 0, 0, false, true},       // dal
    {0x0630, 0xFEAB, 0xFEAC, 0, 0, false, true},       // thal
    {0x0631, 0xFEAD, 0xFEAE, 0, 0, false, true},       // reh
    {0x0632, 0xFEAF, 0xFEB0, 0, 0, false, true},       // zain
    {0x0633, 0xFEB1, 0xFEB2, 0xFEB3, 0xFEB4, true, true},
    {0x0634, 0xFEB5, 0xFEB6, 0xFEB7, 0xFEB8, true, true},
    {0x0635, 0xFEB9, 0xFEBA, 0xFEBB, 0xFEBC, true, true},
    {0x0636, 0xFEBD, 0xFEBE, 0xFEBF, 0xFEC0, true, true},
    {0x0637, 0xFEC1, 0xFEC2, 0xFEC3, 0xFEC4, true, true},
    {0x0638, 0xFEC5, 0xFEC6, 0xFEC7, 0xFEC8, true, true},
    {0x0639, 0xFEC9, 0xFECA, 0xFECB, 0xFECC, true, true},
    {0x063A, 0xFECD, 0xFECE, 0xFECF, 0xFED0, true, true},
    {0x0641, 0xFED1, 0xFED2, 0xFED3, 0xFED4, true, true},
    {0x0642, 0xFED5, 0xFED6, 0xFED7, 0xFED8, true, true},
    {0x0643, 0xFED9, 0xFEDA, 0xFEDB, 0xFEDC, true, true},
    {0x0644, 0xFEDD, 0xFEDE, 0xFEDF, 0xFEE0, true, true},
    {0x0645, 0xFEE1, 0xFEE2, 0xFEE3, 0xFEE4, true, true},
    {0x0646, 0xFEE5, 0xFEE6, 0xFEE7, 0xFEE8, true, true},
    {0x0647, 0xFEE9, 0xFEEA, 0xFEEB, 0xFEEC, true, true},
    {0x0648, 0xFEED, 0xFEEE, 0, 0, false, true},       // waw
    {0x0649, 0xFEEF, 0xFEF0, 0, 0, false, true},       // alef maksura
    {0x064A, 0xFEF1, 0xFEF2, 0xFEF3, 0xFEF4, true, true},
};

const LetterForms* findLetter(uint32_t cp) {
    for (const auto& letter : kLetters) {
        if (letter.base == cp) return &letter;
    }
    return nullptr;
}

bool isDiacritic(uint32_t cp) {
    return (cp >= 0x064B && cp <= 0x0652) || cp == 0x0670 || (cp >= 0x0653 && cp <= 0x0655) ||
           (cp >= 0x06D6 && cp <= 0x06ED) || cp == 0x0610 || cp == 0x0611 || cp == 0x0612 || cp == 0x0613 ||
           cp == 0x0614 || cp == 0x0615;
}

bool joinsForward(uint32_t cp) {
    if (cp == kTatweel) return true;
    const LetterForms* letter = findLetter(cp);
    return letter && letter->dual;
}

bool joinsBackward(uint32_t cp) {
    if (cp == kTatweel) return true;
    const LetterForms* letter = findLetter(cp);
    return letter && (letter->dual || letter->rightJoining);
}

std::vector<uint32_t> toCodePoints(std::string_view utf8) {
    std::vector<uint32_t> out;
    size_t i = 0;
    while (i < utf8.size()) {
        const unsigned char c = static_cast<unsigned char>(utf8[i]);
        uint32_t cp = c;
        size_t len = 1;
        if (c >= 0xF0 && i + 3 < utf8.size()) {
            cp = static_cast<uint32_t>(c & 0x07) << 18 |
                 (static_cast<unsigned char>(utf8[i + 1]) & 0x3F) << 12 |
                 (static_cast<unsigned char>(utf8[i + 2]) & 0x3F) << 6 |
                 (static_cast<unsigned char>(utf8[i + 3]) & 0x3F);
            len = 4;
        } else if (c >= 0xE0 && i + 2 < utf8.size()) {
            cp = static_cast<uint32_t>(c & 0x0F) << 12 |
                 (static_cast<unsigned char>(utf8[i + 1]) & 0x3F) << 6 |
                 (static_cast<unsigned char>(utf8[i + 2]) & 0x3F);
            len = 3;
        } else if (c >= 0xC0 && i + 1 < utf8.size()) {
            cp = static_cast<uint32_t>(c & 0x1F) << 6 | (static_cast<unsigned char>(utf8[i + 1]) & 0x3F);
            len = 2;
        }
        out.push_back(cp);
        i += len;
    }
    return out;
}

uint32_t lamAlefLigature(uint32_t alef, bool finalForm) {
    switch (alef) {
        case 0x0622: return finalForm ? 0xFEF6 : 0xFEF5;  // lam + alef madda
        case 0x0623: return finalForm ? 0xFEF8 : 0xFEF7;  // lam + alef hamza above
        case 0x0625: return finalForm ? 0xFEFA : 0xFEF9;  // lam + alef hamza below
        case 0x0627: return finalForm ? 0xFEFC : 0xFEFB;  // lam + alef
        default: return 0;
    }
}

}  // namespace

size_t codePointCount(std::string_view utf8) { return toCodePoints(utf8).size(); }

TextDirection detectDirection(std::string_view utf8) {
    if (str::isRtlText(utf8)) return TextDirection::Rtl;
    for (const char c : utf8) {
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z')) return TextDirection::Ltr;
    }
    return TextDirection::Neutral;
}

bool isPresentationForm(std::string_view utf8) {
    for (const uint32_t cp : toCodePoints(utf8)) {
        if (cp >= 0xFE70 && cp <= 0xFEFC) return true;
    }
    return false;
}

std::string shapeArabic(std::string_view utf8) {
    const std::vector<uint32_t> input = toCodePoints(utf8);
    std::string out;
    out.reserve(utf8.size() * 2);

    auto previousJoiner = [&](size_t index) -> int {
        for (size_t k = index; k > 0; --k) {
            const uint32_t cp = input[k - 1];
            if (isDiacritic(cp)) continue;
            return static_cast<int>(cp);
        }
        return -1;
    };
    auto nextJoiner = [&](size_t index) -> int {
        for (size_t k = index + 1; k < input.size(); ++k) {
            const uint32_t cp = input[k];
            if (isDiacritic(cp)) continue;
            return static_cast<int>(cp);
        }
        return -1;
    };

    for (size_t i = 0; i < input.size(); ++i) {
        const uint32_t cp = input[i];

        if (cp == kLam) {
            const int next = nextJoiner(i);
            if (next > 0) {
                const uint32_t ligature = lamAlefLigature(static_cast<uint32_t>(next), true);
                if (ligature != 0) {
                    const int prev = previousJoiner(i);
                    const bool joinPrev = prev > 0 && joinsForward(static_cast<uint32_t>(prev));
                    appendUtf8(out, lamAlefLigature(static_cast<uint32_t>(next), joinPrev));
                    // Skip the alef that formed the ligature.
                    for (size_t k = i + 1; k < input.size(); ++k) {
                        if (isDiacritic(input[k])) continue;
                        i = k;
                        break;
                    }
                    continue;
                }
            }
        }

        const LetterForms* letter = findLetter(cp);
        if (!letter) {
            appendUtf8(out, cp);
            continue;
        }

        const int prev = previousJoiner(i);
        const int next = nextJoiner(i);
        const bool joinPrev = prev > 0 && joinsForward(static_cast<uint32_t>(prev));
        const bool joinNext = next > 0 && joinsBackward(static_cast<uint32_t>(next));

        uint32_t form = letter->isolated;
        if (letter->dual) {
            if (joinPrev && joinNext && letter->medialForm) form = letter->medialForm;
            else if (joinPrev && letter->finalForm) form = letter->finalForm;
            else if (joinNext && letter->initialForm) form = letter->initialForm;
        } else if (joinPrev && letter->finalForm) {
            form = letter->finalForm;
        }
        appendUtf8(out, form);
    }
    return out;
}

std::string stripDiacritics(std::string_view utf8) {
    std::string out;
    for (const uint32_t cp : toCodePoints(utf8)) {
        if (isDiacritic(cp) || cp == kTatweel) continue;
        appendUtf8(out, cp);
    }
    return out;
}

std::string visualOrder(std::string_view utf8) {
    std::vector<uint32_t> cps = toCodePoints(utf8);
    if (detectDirection(utf8) != TextDirection::Rtl) {
        std::string out;
        for (const uint32_t cp : cps) appendUtf8(out, cp);
        return out;
    }

    // Reverse everything, then restore the internal order of LTR runs (Latin
    // letters, digits and the punctuation that belongs to them).
    std::reverse(cps.begin(), cps.end());
    auto isLtrCodePoint = [](uint32_t cp) {
        return (cp >= 'A' && cp <= 'Z') || (cp >= 'a' && cp <= 'z') || (cp >= '0' && cp <= '9') ||
               cp == '.' || cp == ':' || cp == '/' || cp == '-' || cp == '%';
    };
    size_t i = 0;
    while (i < cps.size()) {
        if (!isLtrCodePoint(cps[i])) {
            ++i;
            continue;
        }
        size_t j = i;
        while (j < cps.size() && isLtrCodePoint(cps[j])) ++j;
        std::reverse(cps.begin() + static_cast<long>(i), cps.begin() + static_cast<long>(j));
        i = j;
    }
    std::string out;
    for (const uint32_t cp : cps) appendUtf8(out, cp);
    return out;
}

std::vector<std::string> wrapLines(std::string_view utf8, size_t maxChars) {
    std::vector<std::string> lines;
    if (maxChars == 0) {
        lines.emplace_back(utf8);
        return lines;
    }
    std::string current;
    size_t currentCount = 0;
    std::string word;
    size_t wordCount = 0;

    auto flushLine = [&]() {
        if (!current.empty()) lines.push_back(current);
        current.clear();
        currentCount = 0;
    };

    for (const uint32_t cp : toCodePoints(utf8)) {
        if (cp == '\n') {
            if (!word.empty()) {
                current += word;
                word.clear();
                wordCount = 0;
            }
            flushLine();
            continue;
        }
        if (cp == ' ') {
            if (!word.empty()) {
                if (currentCount + wordCount + (current.empty() ? 0 : 1) > maxChars) flushLine();
                if (!current.empty()) {
                    current.push_back(' ');
                    ++currentCount;
                }
                current += word;
                currentCount += wordCount;
                word.clear();
                wordCount = 0;
            }
            continue;
        }
        std::string piece;
        appendUtf8(piece, cp);
        word += piece;
        ++wordCount;
    }
    if (!word.empty()) {
        if (currentCount + wordCount + (current.empty() ? 0 : 1) > maxChars) flushLine();
        if (!current.empty()) {
            current.push_back(' ');
            ++currentCount;
        }
        current += word;
    }
    flushLine();
    if (lines.empty()) lines.emplace_back();
    return lines;
}

}  // namespace mss::sub
