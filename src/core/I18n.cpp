#include "mss/core/I18n.h"

#include "mss/core/I18nData.h"
#include "mss/core/Json.h"
#include "mss/core/Log.h"

namespace mss {
namespace {

void loadInto(const char* json, std::unordered_map<std::string, std::string>& out) {
    auto parsed = JsonValue::parse(json);
    if (!parsed || !parsed.value().isObject()) {
        logError("i18n", "translation table could not be parsed");
        return;
    }
    for (const auto& kv : parsed.value().members()) {
        if (kv.second.isString()) out[kv.first] = kv.second.asString();
    }
}

}  // namespace

I18n::I18n() { load(); }

I18n& I18n::instance() {
    static I18n instance;
    return instance;
}

void I18n::load() {
    loadInto(i18n_data::kEnglishJson, english_);
    loadInto(i18n_data::kArabicJson, arabic_);
    logInfo("i18n", "loaded " + std::to_string(english_.size()) + " english and " +
                        std::to_string(arabic_.size()) + " arabic strings");
}

void I18n::setLanguage(Language language) { language_ = language; }

std::string I18n::tr(std::string_view key) const {
    const std::string k(key);
    if (language_ == Language::Arabic) {
        const auto it = arabic_.find(k);
        if (it != arabic_.end() && !it->second.empty()) return it->second;
    }
    const auto en = english_.find(k);
    if (en != english_.end()) return en->second;
    return k;
}

bool I18n::has(std::string_view key) const { return english_.find(std::string(key)) != english_.end(); }

const char* I18n::languageCode(Language language) {
    return language == Language::Arabic ? "ar" : "en";
}

Language I18n::languageFromCode(std::string_view code) {
    return code == "ar" ? Language::Arabic : Language::English;
}

}  // namespace mss
