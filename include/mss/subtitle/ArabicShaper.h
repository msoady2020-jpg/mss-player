#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace mss::sub {

enum class TextDirection { Ltr = 0, Rtl, Neutral };

TextDirection detectDirection(std::string_view utf8);

// Shapes Arabic into Unicode presentation forms (U+FE70..U+FEFC) with correct
// initial/medial/final/isolated forms and lam-alef ligatures. Qt shapes Arabic
// itself through HarfBuzz, so the player uses this only when the text path has no
// shaper (screenshot/export, plain GDI fallback) and to verify shaping in tests.
// Diacritics are kept and treated as transparent for joining.
std::string shapeArabic(std::string_view utf8);

// True when the text already uses presentation forms.
bool isPresentationForm(std::string_view utf8);

// Removes Arabic diacritics (harakat) and tatweel for compact UI labels.
std::string stripDiacritics(std::string_view utf8);

// Reverses the visual order of RTL runs for renderers that do not implement the
// Unicode bidi algorithm. Latin/digit runs keep their internal order.
std::string visualOrder(std::string_view utf8);

// Wraps a cue line at spaces so subtitles never overflow the frame. `maxChars`
// counts UTF-8 code points, not bytes.
std::vector<std::string> wrapLines(std::string_view utf8, size_t maxChars);

size_t codePointCount(std::string_view utf8);

}  // namespace mss::sub
