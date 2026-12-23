#include <string>

#include "mss/core/I18n.h"
#include "test_framework.h"

using namespace mss;

TEST(i18n_dictionary_is_complete) {
    // The reference React dictionary has 229 keys; the native build must carry
    // the same set so no screen falls back to a raw key.
    CHECK(I18n::instance().keyCount() >= 229);
    CHECK(I18n::instance().has("app"));
    CHECK(I18n::instance().has("continueWatching"));
    CHECK(I18n::instance().has("subDelay"));
    CHECK(I18n::instance().has("adaptiveTitle"));
}

TEST(i18n_english_and_arabic) {
    auto& i18n = I18n::instance();
    i18n.setLanguage(Language::English);
    CHECK_EQ(i18n.tr("play"), std::string("Play"));
    CHECK_EQ(i18n.tr("settings"), std::string("Settings"));
    CHECK(!i18n.isRtl());

    i18n.setLanguage(Language::Arabic);
    CHECK_EQ(i18n.tr("play"), std::string("تشغيل"));
    CHECK_EQ(i18n.tr("settings"), std::string("الإعدادات"));
    CHECK(i18n.isRtl());
    CHECK(i18n.tr("app").find("MSS") != std::string::npos);

    i18n.setLanguage(Language::English);
}

TEST(i18n_unknown_key_returns_key) {
    auto& i18n = I18n::instance();
    i18n.setLanguage(Language::English);
    CHECK_EQ(i18n.tr("no.such.key"), std::string("no.such.key"));
}

TEST(i18n_language_codes) {
    CHECK_EQ(std::string(I18n::languageCode(Language::Arabic)), std::string("ar"));
    CHECK_EQ(std::string(I18n::languageCode(Language::English)), std::string("en"));
    CHECK(I18n::languageFromCode("ar") == Language::Arabic);
    CHECK(I18n::languageFromCode("en") == Language::English);
    CHECK(I18n::languageFromCode("fr") == Language::English);
}
