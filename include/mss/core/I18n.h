#pragma once

#include <string>
#include <string_view>
#include <unordered_map>

namespace mss {

enum class Language { English = 0, Arabic };

// Bilingual UI dictionary. Strings are generated from the MSS Player 2.0.0
// reference (src/lib/i18n.ts) so the native build shows exactly the same copy,
// including the Arabic set, without a Qt translation toolchain.
class I18n {
public:
    static I18n& instance();

    void setLanguage(Language language);
    [[nodiscard]] Language language() const { return language_; }
    [[nodiscard]] bool isRtl() const { return language_ == Language::Arabic; }

    // Returns the translation, or the English fallback, or the key itself.
    [[nodiscard]] std::string tr(std::string_view key) const;
    [[nodiscard]] bool has(std::string_view key) const;

    [[nodiscard]] size_t keyCount() const { return english_.size(); }

    static const char* languageCode(Language language);
    static Language languageFromCode(std::string_view code);

private:
    I18n();
    void load();

    Language language_ = Language::English;
    std::unordered_map<std::string, std::string> english_;
    std::unordered_map<std::string, std::string> arabic_;
};

inline std::string tr(std::string_view key) { return I18n::instance().tr(key); }

}  // namespace mss
