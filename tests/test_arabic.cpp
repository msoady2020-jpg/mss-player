#include <string>

#include "mss/subtitle/ArabicShaper.h"
#include "test_framework.h"

using namespace mss::sub;

namespace {
std::string shape(const std::string& text) { return shapeArabic(text); }
const char* kSalam = "\u0633\u0644\u0627\u0645";      // سلام
const char* kSalamShaped = "\uFEB3\uFEFC\uFEE1";      // ﺳﻼﻡ
}  // namespace

TEST(arabic_shapes_isolated_letters) {
    // Single letters take the isolated form.
    CHECK_EQ(shape("\u0628"), std::string("\uFE8F"));  // ب -> ﺏ
    CHECK_EQ(shape("\u0627"), std::string("\uFE8D"));  // ا -> ﺍ
    CHECK_EQ(shape("\u0645"), std::string("\uFEE1"));  // م -> ﻡ
}

TEST(arabic_shapes_connected_word) {
    CHECK_EQ(shape(kSalam), std::string(kSalamShaped));
}

TEST(arabic_lam_alef_ligature) {
    // لا must become the lam-alef ligature, not two separate forms.
    const std::string la = shape("\u0644\u0627");
    CHECK_EQ(la, std::string("\uFEFB"));
    CHECK(isPresentationForm(la));

    // With a joining letter before it the ligature takes the final form.
    const std::string bala = shape("\u0628\u0644\u0627");
    CHECK_EQ(bala, std::string("\uFE91\uFEFC"));
}

TEST(arabic_diacritics_are_transparent) {
    // بَ = ب + fatha; the fatha does not break joining.
    const std::string withFatha = shape("\u0628\u064E\u0627");
    // The fatha stays in the text but does not break the joining.
    CHECK_EQ(withFatha, std::string("\uFE91\u064E\uFE8E"));
    CHECK_EQ(stripDiacritics("\u0645\u064E\u0631\u0652\u062D\u064E\u0628\u064B\u0627"),
             std::string("\u0645\u0631\u062D\u0628\u0627"));
}

TEST(arabic_latin_passthrough) {
    CHECK_EQ(shape("MSS 2.1"), std::string("MSS 2.1"));
    CHECK(!isPresentationForm("MSS Player"));
    CHECK(isPresentationForm(kSalamShaped));
}

TEST(arabic_direction_detection) {
    CHECK(detectDirection("مرحبا") == TextDirection::Rtl);
    CHECK(detectDirection("hello") == TextDirection::Ltr);
    CHECK(detectDirection("12345") == TextDirection::Neutral);
    CHECK(detectDirection("مشغل MSS") == TextDirection::Rtl);
}

TEST(arabic_wrap_lines) {
    const auto lines = wrapLines("the quick brown fox jumps over the lazy dog", 10);
    CHECK(lines.size() > 1);
    for (const auto& line : lines) CHECK(codePointCount(line) <= 10);
    CHECK_EQ(lines.front(), std::string("the quick"));
}

TEST(arabic_visual_order_reverses_rtl) {
    const std::string logical = "اب";
    const std::string visual = visualOrder(logical);
    CHECK(visual != logical);
    CHECK_EQ(visualOrder("abc"), std::string("abc"));
}

TEST(arabic_code_point_count) {
    CHECK_EQ(codePointCount("abc"), static_cast<size_t>(3));
    CHECK_EQ(codePointCount(kSalam), static_cast<size_t>(4));
    CHECK_EQ(codePointCount(kSalamShaped), static_cast<size_t>(3));
}
