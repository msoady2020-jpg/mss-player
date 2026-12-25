#include "mss/settings/Settings.h"

#include <algorithm>
#include <cmath>

#include "mss/core/Fs.h"
#include "mss/core/I18n.h"
#include "mss/core/Log.h"
#include "mss/core/Str.h"

namespace mss {
namespace {

double clamp(double value, double low, double high) { return std::min(high, std::max(low, value)); }

int clampInt(int value, int low, int high) { return std::min(high, std::max(low, value)); }

JsonValue knobToJson(const EffectKnob& knob) {
    JsonValue value = JsonValue::object();
    value["on"] = JsonValue(knob.enabled);
    value["v"] = JsonValue(knob.value);
    return value;
}

EffectKnob knobFromJson(const JsonValue* json, const EffectKnob& fallback, double low, double high) {
    if (!json || !json->isObject()) return fallback;
    EffectKnob knob = fallback;
    if (json->find("on") && json->find("on")->isBool()) knob.enabled = json->boolAt("on", fallback.enabled);
    const double value = json->numberAt("v", fallback.value);
    if (std::isfinite(value)) knob.value = clamp(value, low, high);
    return knob;
}

}  // namespace

const std::map<std::string, std::string>& Settings::defaultShortcuts() {
    static const std::map<std::string, std::string> defaults = {
        {"playPause", "Space"},   {"seekBack", "Left"},      {"seekFwd", "Right"},   {"volDown", "Down"},
        {"volUp", "Up"},          {"mute", "M"},             {"fullscreen", "F"},    {"subs", "S"},
        {"theatre", "T"},         {"compare", "B"},          {"info", "I"},          {"screenshot", "P"},
        {"open", "Ctrl+O"},       {"prev", "["},             {"next", "]"},          {"speedUp", "="},
        {"speedDown", "-"},       {"frameBack", ","},        {"frameFwd", "."},      {"ab", "A"},
        {"mini", "G"},            {"cinema", "C"},           {"cycleSubs", "V"},     {"cycleAudio", "U"},
        {"sleep", "Z"},           {"nightMode", "N"},        {"alwaysOnTop", "Y"},   {"shortcuts", "?"},
    };
    return defaults;
}

const std::vector<std::string>& Settings::shortcutActions() {
    static const std::vector<std::string> actions = {
        "playPause", "seekBack", "seekFwd", "volDown", "volUp", "mute", "fullscreen", "subs",
        "theatre", "compare", "info", "screenshot", "open", "prev", "next", "speedUp",
        "speedDown", "frameBack", "frameFwd", "ab", "mini", "cinema", "cycleSubs", "cycleAudio",
        "sleep", "nightMode", "alwaysOnTop", "shortcuts"};
    return actions;
}

Settings Settings::defaults() {
    Settings settings;
    settings.shortcuts = defaultShortcuts();
    return settings;
}

std::string Settings::shortcutFor(const std::string& action) const {
    const auto it = shortcuts.find(action);
    if (it != shortcuts.end()) return it->second;
    const auto def = defaultShortcuts().find(action);
    return def != defaultShortcuts().end() ? def->second : std::string();
}

void Settings::setShortcut(const std::string& action, const std::string& keys) {
    if (keys.size() <= 40) shortcuts[action] = keys;
}

JsonValue Settings::toJson() const {
    JsonValue root = JsonValue::object();
    root["schemaVersion"] = JsonValue(schemaVersion);

    JsonValue iface = JsonValue::object();
    iface["language"] = JsonValue(I18n::languageCode(language));
    iface["uiMode"] = JsonValue(uiModeName(uiMode));
    iface["theme"] = JsonValue(theme);
    iface["highContrast"] = JsonValue(highContrast);
    iface["reduceMotion"] = JsonValue(reduceMotion);
    JsonValue sectionsJson = JsonValue::object();
    for (const auto& kv : sections) sectionsJson[kv.first] = JsonValue(kv.second);
    iface["sections"] = sectionsJson;
    root["interface"] = iface;

    JsonValue playback = JsonValue::object();
    playback["perfMode"] = JsonValue(perfModeName(perfMode));
    playback["hwdec"] = JsonValue(hwdecName(hwdec));
    playback["allowSoftwareFallback"] = JsonValue(allowSoftwareFallback);
    playback["fit"] = JsonValue(fitModeName(fit));
    playback["zoom"] = JsonValue(zoom);
    playback["preset"] = JsonValue(picturePreset);
    JsonValue effectsJson = JsonValue::object();
    effectsJson["sharpen"] = knobToJson(effects.sharpen);
    effectsJson["edge"] = knobToJson(effects.edge);
    effectsJson["denoise"] = knobToJson(effects.denoise);
    effectsJson["deband"] = knobToJson(effects.deband);
    effectsJson["brightness"] = knobToJson(effects.brightness);
    effectsJson["contrast"] = knobToJson(effects.contrast);
    effectsJson["saturation"] = knobToJson(effects.saturation);
    effectsJson["gamma"] = knobToJson(effects.gamma);
    effectsJson["temperature"] = knobToJson(effects.temperature);
    playback["effects"] = effectsJson;
    playback["volume"] = JsonValue(volume);
    playback["muted"] = JsonValue(muted);
    playback["speed"] = JsonValue(speed);
    playback["repeat"] = JsonValue(repeatModeName(repeat));
    playback["autoplayNext"] = JsonValue(autoplayNext);
    playback["autoResume"] = JsonValue(autoResume);
    playback["restoreSession"] = JsonValue(restoreSession);
    playback["demuxerCacheMb"] = JsonValue(static_cast<int64_t>(demuxerCacheMb));
    playback["autoUpscale"] = JsonValue(autoUpscaleName(autoUpscale));
    playback["shaderMode"] = JsonValue(shaderMode);
    playback["introWindows"] = JsonValue(introWindows);
    playback["lastSeenBuild"] = JsonValue(lastSeenBuild);
    playback["keyHintShown"] = JsonValue(keyHintShown);
    root["playback"] = playback;

    JsonValue audio = JsonValue::object();
    JsonValue eqJson = JsonValue::array();
    for (const double band : eq) eqJson.push(JsonValue(band));
    audio["eq"] = eqJson;
    audio["bass"] = JsonValue(bassDb);
    audio["treble"] = JsonValue(trebleDb);
    audio["normalize"] = JsonValue(normalize);
    audio["dialogue"] = JsonValue(dialogueBoost);
    audio["passthrough"] = JsonValue(audioPassthrough);
    audio["toneMapping"] = JsonValue(toneMapping);
    audio["delay"] = JsonValue(audioDelaySec);
    audio["boostQuiet"] = JsonValue(boostQuiet);
    audio["nightMode"] = JsonValue(nightMode);
    audio["rememberPerFile"] = JsonValue(rememberPerFile);
    audio["alwaysOnTop"] = JsonValue(alwaysOnTop);
    audio["sleepTimerMinutes"] = JsonValue(sleepTimerMinutes);
    audio["sleepAction"] = JsonValue(sleepAction);
    JsonValue perFileJson = JsonValue::object();
    for (const auto& [filePath, state] : perFile.entries()) {
        JsonValue entry = JsonValue::object();
        entry["volume"] = JsonValue(state.volume);
        entry["speed"] = JsonValue(state.speed);
        entry["hasVolume"] = JsonValue(state.hasVolume);
        entry["hasSpeed"] = JsonValue(state.hasSpeed);
        perFileJson[filePath] = entry;
    }
    audio["perFile"] = perFileJson;
    audio["autoCropBars"] = JsonValue(autoCropBars);
    JsonValue seriesJson = JsonValue::object();
    for (const auto& [seriesKey, language] : seriesAudio.entries()) seriesJson[seriesKey] = JsonValue(language);
    audio["seriesAudio"] = seriesJson;
    audio["remoteEnabled"] = JsonValue(remoteEnabled);
    audio["remotePort"] = JsonValue(remotePort);
    JsonValue rescueJson = JsonValue::object();
    for (const auto& [filePath, profile] : rescueProfiles) rescueJson[filePath] = JsonValue(profile);
    audio["rescueProfiles"] = rescueJson;
    root["audio"] = audio;

    JsonValue subtitles = JsonValue::object();
    subtitles["size"] = JsonValue(subtitle.size);
    subtitles["color"] = JsonValue(subtitle.color);
    subtitles["outline"] = JsonValue(subtitle.outline);
    subtitles["shadow"] = JsonValue(subtitle.shadow);
    subtitles["bg"] = JsonValue(subtitle.backgroundOpacity);
    subtitles["offset"] = JsonValue(subtitle.offset);
    subtitles["delay"] = JsonValue(subtitle.delaySec);
    subtitles["dir"] = JsonValue(subtitle.direction);
    subtitles["bold"] = JsonValue(subtitle.bold);
    root["subtitles"] = subtitles;

    JsonValue library = JsonValue::object();
    JsonValue foldersJson = JsonValue::array();
    for (const auto& folder : folders) foldersJson.push(JsonValue(folder));
    library["folders"] = foldersJson;
    library["watchFolders"] = JsonValue(watchFolders);
    library["scanIntervalMinutes"] = JsonValue(scanIntervalMinutes);
    library["thumbCacheMb"] = JsonValue(thumbCacheMb);
    library["generateThumbnails"] = JsonValue(generateThumbnails);
    library["organizerLayout"] = JsonValue(organizerLayout);
    library["organizerDryRun"] = JsonValue(organizerDryRun);
    root["library"] = library;

    JsonValue advanced = JsonValue::object();
    advanced["logging"] = JsonValue(logging);
    advanced["adaptiveAsked"] = JsonValue(adaptiveAsked);
    advanced["seen"] = JsonValue(seen);
    advanced["screenshotFormat"] = JsonValue(screenshotFormat);
    advanced["screenshotQuality"] = JsonValue(screenshotQuality);
    advanced["screenshotProcessed"] = JsonValue(screenshotProcessed);
    advanced["updateChannel"] = JsonValue(updateChannel);
    advanced["checkUpdates"] = JsonValue(checkUpdates);
    advanced["lastFile"] = JsonValue(lastFile);
    advanced["lastFolder"] = JsonValue(lastFolder);
    advanced["lastMediaDir"] = JsonValue(lastMediaDir);
    advanced["createDesktopShortcut"] = JsonValue(createDesktopShortcut);
    advanced["desktopShortcutCreated"] = JsonValue(desktopShortcutCreated);
    advanced["registerFileTypes"] = JsonValue(registerFileTypes);
    advanced["fileTypesRegistered"] = JsonValue(fileTypesRegistered);
    advanced["lastView"] = JsonValue(lastView);
    root["advanced"] = advanced;

    JsonValue shortcutsJson = JsonValue::object();
    for (const auto& kv : shortcuts) shortcutsJson[kv.first] = JsonValue(kv.second);
    root["shortcuts"] = shortcutsJson;
    return root;
}

Settings Settings::fromJson(const JsonValue& json) {
    Settings settings = defaults();
    if (!json.isObject()) return settings;

    const JsonValue* iface = json.find("interface");
    if (iface) {
        settings.language = I18n::languageFromCode(iface->stringAt("language", "en"));
        const std::string mode = iface->stringAt("uiMode", "advanced");
        settings.uiMode = mode == "simple" ? UiMode::Simple : mode == "studio" ? UiMode::Studio : UiMode::Advanced;
        settings.theme = iface->stringAt("theme", settings.theme);
        settings.highContrast = iface->boolAt("highContrast", false);
        settings.reduceMotion = iface->boolAt("reduceMotion", false);
        if (const JsonValue* sectionsJson = iface->find("sections"); sectionsJson && sectionsJson->isObject()) {
            for (const auto& kv : sectionsJson->members()) {
                if (kv.second.isBool()) settings.sections[kv.first] = kv.second.asBool();
            }
        }
    }

    if (const JsonValue* playback = json.find("playback")) {
        const std::string perf = playback->stringAt("perfMode", "balanced");
        settings.perfMode = perf == "low" ? PerfMode::Low
                            : perf == "quality" ? PerfMode::Quality
                            : perf == "performance" ? PerfMode::Performance
                                                    : PerfMode::Balanced;
        settings.hwdec = hwdecFromName(playback->stringAt("hwdec", "auto-safe"));
        settings.allowSoftwareFallback = playback->boolAt("allowSoftwareFallback", true);
        settings.fit = fitModeFromName(playback->stringAt("fit", "contain"));
        settings.zoom = clamp(playback->numberAt("zoom", 1.0), 0.5, 4.0);
        settings.picturePreset = playback->stringAt("preset", "natural");
        settings.volume = clamp(playback->numberAt("volume", 1.0), 0.0, 1.5);
        settings.muted = playback->boolAt("muted", false);
        settings.speed = clamp(playback->numberAt("speed", 1.0), 0.25, 4.0);
        const std::string repeat = playback->stringAt("repeat", "off");
        settings.repeat = repeat == "one" ? RepeatMode::One : repeat == "all" ? RepeatMode::All : RepeatMode::Off;
        settings.autoplayNext = playback->boolAt("autoplayNext", true);
        settings.autoResume = playback->boolAt("autoResume", true);
        settings.restoreSession = playback->boolAt("restoreSession", true);
        settings.demuxerCacheMb = clamp(playback->intAt("demuxerCacheMb", 512), 64, 4096);
        settings.autoUpscale = autoUpscaleFromName(playback->stringAt("autoUpscale", "auto"));
        // The old build had a single on/off switch for the anime shaders; carry
        // it over rather than silently turning it off under someone who chose it.
        settings.introWindows = playback->stringAt("introWindows", "");
        settings.lastSeenBuild = playback->stringAt("lastSeenBuild", "");
        settings.keyHintShown = playback->boolAt("keyHintShown", false);
        settings.shaderMode = playback->stringAt("shaderMode", "");
        if (settings.shaderMode.empty()) {
            settings.shaderMode = playback->boolAt("animeShaders", false) ? "anime" : "off";
        }
        if (settings.shaderMode != "anime" && settings.shaderMode != "live" && settings.shaderMode != "light")
            settings.shaderMode = "off";

        if (const JsonValue* effectsJson = playback->find("effects")) {
            settings.effects.sharpen = knobFromJson(effectsJson->find("sharpen"), settings.effects.sharpen, 0, 100);
            settings.effects.edge = knobFromJson(effectsJson->find("edge"), settings.effects.edge, 0, 100);
            settings.effects.denoise = knobFromJson(effectsJson->find("denoise"), settings.effects.denoise, 0, 100);
            settings.effects.deband = knobFromJson(effectsJson->find("deband"), settings.effects.deband, 0, 100);
            settings.effects.brightness = knobFromJson(effectsJson->find("brightness"), settings.effects.brightness, -100, 100);
            settings.effects.contrast = knobFromJson(effectsJson->find("contrast"), settings.effects.contrast, -100, 100);
            settings.effects.saturation = knobFromJson(effectsJson->find("saturation"), settings.effects.saturation, -100, 100);
            settings.effects.gamma = knobFromJson(effectsJson->find("gamma"), settings.effects.gamma, -100, 100);
            settings.effects.temperature = knobFromJson(effectsJson->find("temperature"), settings.effects.temperature, -100, 100);
        }
    }

    if (const JsonValue* audio = json.find("audio")) {
        if (const JsonValue* eqJson = audio->find("eq"); eqJson && eqJson->isArray() && eqJson->items().size() == 10) {
            for (size_t i = 0; i < 10; ++i) settings.eq[i] = clamp(eqJson->items()[i].asNumber(0.0), -12.0, 12.0);
        }
        settings.bassDb = clamp(audio->numberAt("bass", 0.0), -12.0, 12.0);
        settings.trebleDb = clamp(audio->numberAt("treble", 0.0), -12.0, 12.0);
        settings.normalize = audio->boolAt("normalize", false);
        settings.dialogueBoost = audio->boolAt("dialogue", false);
        settings.audioPassthrough = audio->boolAt("passthrough", false);
        settings.toneMapping = audio->stringAt("toneMapping", "auto");
        settings.audioDelaySec = clamp(audio->numberAt("delay", 0.0), -10.0, 10.0);
        settings.boostQuiet = audio->boolAt("boostQuiet", false);
        settings.nightMode = audio->boolAt("nightMode", false);
        settings.rememberPerFile = audio->boolAt("rememberPerFile", true);
        settings.alwaysOnTop = audio->boolAt("alwaysOnTop", false);
        settings.sleepTimerMinutes = clampInt(static_cast<int>(audio->numberAt("sleepTimerMinutes", 0)), 0, 1440);
        const std::string sleepAction = audio->stringAt("sleepAction", "stop");
        settings.sleepAction = sleepAction == "sleep" || sleepAction == "shutdown" ? sleepAction : "stop";
        if (const JsonValue* perFile = audio->find("perFile"); perFile && perFile->isObject()) {
            std::map<std::string, FilePlaybackState> entries;
            for (const auto& [filePath, value] : perFile->members()) {
                FilePlaybackState state;
                state.volume = clamp(value.numberAt("volume", 1.0), 0.0, 1.5);
                state.speed = clamp(value.numberAt("speed", 1.0), 0.1, 4.0);
                state.hasVolume = value.boolAt("hasVolume", false);
                state.hasSpeed = value.boolAt("hasSpeed", false);
                if (!state.empty()) entries[filePath] = state;
            }
            settings.perFile.load(entries);
        }
        settings.autoCropBars = audio->boolAt("autoCropBars", false);
        if (const JsonValue* rescue = audio->find("rescueProfiles"); rescue && rescue->isObject()) {
            for (const auto& [filePath, value] : rescue->members()) {
                if (value.isString() && !value.asString().empty()) settings.rescueProfiles[filePath] = value.asString();
            }
        }
        settings.remoteEnabled = audio->boolAt("remoteEnabled", false);
        settings.remotePort = clampInt(static_cast<int>(audio->numberAt("remotePort", 8099)), 1024, 65535);
        if (const JsonValue* series = audio->find("seriesAudio"); series && series->isObject()) {
            std::map<std::string, std::string> entries;
            for (const auto& [seriesKey, value] : series->members()) {
                if (value.isString() && !value.asString().empty()) entries[seriesKey] = value.asString();
            }
            settings.seriesAudio.load(entries);
        }
    }

    if (const JsonValue* subtitles = json.find("subtitles")) {
        settings.subtitle.size = clampInt(static_cast<int>(subtitles->numberAt("size", 42)), 12, 160);
        const std::string color = subtitles->stringAt("color", "#ffffff");
        if (color.size() == 7 && color.front() == '#') settings.subtitle.color = color;
        settings.subtitle.outline = clampInt(static_cast<int>(subtitles->numberAt("outline", 2)), 0, 8);
        settings.subtitle.shadow = subtitles->boolAt("shadow", true);
        settings.subtitle.backgroundOpacity = clamp(subtitles->numberAt("bg", 0.35), 0.0, 1.0);
        settings.subtitle.offset = clampInt(static_cast<int>(subtitles->numberAt("offset", 64)), 0, 500);
        settings.subtitle.delaySec = clamp(subtitles->numberAt("delay", 0.0), -60.0, 60.0);
        const std::string dir = subtitles->stringAt("dir", "auto");
        settings.subtitle.direction = (dir == "rtl" || dir == "ltr") ? dir : "auto";
        settings.subtitle.bold = subtitles->boolAt("bold", false);
    }

    if (const JsonValue* library = json.find("library")) {
        if (const JsonValue* foldersJson = library->find("folders"); foldersJson && foldersJson->isArray()) {
            for (const auto& item : foldersJson->items()) {
                if (item.isString() && !item.asString().empty()) settings.folders.push_back(item.asString());
            }
        }
        settings.watchFolders = library->boolAt("watchFolders", true);
        settings.scanIntervalMinutes = clampInt(static_cast<int>(library->numberAt("scanIntervalMinutes", 30)), 0, 1440);
        settings.thumbCacheMb = clampInt(static_cast<int>(library->numberAt("thumbCacheMb", 256)), 0, 4096);
        settings.generateThumbnails = library->boolAt("generateThumbnails", true);
        settings.organizerLayout = library->stringAt("organizerLayout", settings.organizerLayout);
        settings.organizerDryRun = library->boolAt("organizerDryRun", true);
    }

    if (const JsonValue* advanced = json.find("advanced")) {
        settings.logging = advanced->boolAt("logging", true);
        settings.adaptiveAsked = advanced->boolAt("adaptiveAsked", false);
        settings.seen = advanced->boolAt("seen", false);
        const std::string format = advanced->stringAt("screenshotFormat", "png");
        settings.screenshotFormat = format == "jpg" ? "jpg" : "png";
        settings.screenshotQuality = clampInt(static_cast<int>(advanced->numberAt("screenshotQuality", 92)), 30, 100);
        settings.screenshotProcessed = advanced->boolAt("screenshotProcessed", true);
        settings.updateChannel = advanced->stringAt("updateChannel", "stable");
        settings.checkUpdates = advanced->boolAt("checkUpdates", false);
        settings.lastFile = advanced->stringAt("lastFile", "");
        settings.lastFolder = advanced->stringAt("lastFolder", "");
        settings.lastMediaDir = advanced->stringAt("lastMediaDir", "");
        settings.createDesktopShortcut = advanced->boolAt("createDesktopShortcut", true);
        settings.desktopShortcutCreated = advanced->boolAt("desktopShortcutCreated", false);
        settings.registerFileTypes = advanced->boolAt("registerFileTypes", true);
        settings.fileTypesRegistered = advanced->boolAt("fileTypesRegistered", false);
        settings.lastView = advanced->stringAt("lastView", "home");
    }

    if (const JsonValue* shortcutsJson = json.find("shortcuts"); shortcutsJson && shortcutsJson->isObject()) {
        for (const auto& kv : shortcutsJson->members()) {
            if (kv.second.isString() && kv.second.asString().size() <= 40) settings.shortcuts[kv.first] = kv.second.asString();
        }
    }
    return settings;
}

SettingsStore::SettingsStore(std::string path) : path_(std::move(path)) {}

bool SettingsStore::load(std::string* error) {
    if (path_.empty()) {
        if (error) *error = "settings path is empty";
        return false;
    }
    if (!fs::exists(path_)) {
        settings_ = Settings::defaults();
        return true;
    }
    std::string data;
    if (!fs::readFile(path_, data)) {
        if (error) *error = "cannot read settings file";
        settings_ = Settings::defaults();
        return false;
    }
    auto parsed = JsonValue::parse(data);
    if (!parsed) {
        logWarn("settings", "settings file is not valid JSON; using defaults");
        if (error) *error = parsed.error().message;
        settings_ = Settings::defaults();
        return false;
    }
    settings_ = Settings::fromJson(parsed.value());
    return true;
}

bool SettingsStore::save(std::string* error) const {
    if (path_.empty()) {
        if (error) *error = "settings path is empty";
        return false;
    }
    fs::ensureDirectory(fs::parentDir(path_));
    const std::string data = settings_.toJson().dump(2) + "\n";
    if (!fs::writeFileAtomic(path_, data)) {
        if (error) *error = "cannot write settings file: " + path_;
        return false;
    }
    return true;
}

bool SettingsStore::exportTo(const std::string& path, std::string* error) const {
    JsonValue root = JsonValue::object();
    root["exportedAt"] = JsonValue(static_cast<int64_t>(0));
    root["app"] = JsonValue("MSS Player");
    root["settings"] = settings_.toJson();
    const std::string data = root.dump(2) + "\n";
    if (!fs::writeFileAtomic(path, data)) {
        if (error) *error = "cannot write export file";
        return false;
    }
    return true;
}

bool SettingsStore::importFrom(const std::string& path, std::string* error) {
    std::string data;
    if (!fs::readFile(path, data)) {
        if (error) *error = "cannot read import file";
        return false;
    }
    auto parsed = JsonValue::parse(data);
    if (!parsed) {
        if (error) *error = parsed.error().message;
        return false;
    }
    const JsonValue* settingsJson = parsed.value().find("settings");
    settings_ = Settings::fromJson(settingsJson ? *settingsJson : parsed.value());
    return true;
}

void SettingsStore::reset() { settings_ = Settings::defaults(); }

const char* uiModeName(UiMode mode) {
    switch (mode) {
        case UiMode::Simple: return "simple";
        case UiMode::Studio: return "studio";
        default: return "advanced";
    }
}

const char* autoUpscaleName(media::AutoUpscaleMode mode) {
    switch (mode) {
        case media::AutoUpscaleMode::Always: return "always";
        case media::AutoUpscaleMode::Off: return "off";
        default: return "auto";
    }
}

media::AutoUpscaleMode autoUpscaleFromName(const std::string& name) {
    if (name == "always" || name == "on") return media::AutoUpscaleMode::Always;
    if (name == "off" || name == "never") return media::AutoUpscaleMode::Off;
    return media::AutoUpscaleMode::Auto;
}

const char* perfModeName(PerfMode mode) {
    switch (mode) {
        case PerfMode::Low: return "low";
        case PerfMode::Quality: return "quality";
        case PerfMode::Performance: return "performance";
        default: return "balanced";
    }
}

const char* hwdecName(HwDecMode mode) {
    switch (mode) {
        case HwDecMode::Auto: return "auto";
        case HwDecMode::D3D11: return "d3d11va";
        case HwDecMode::DXVA2: return "dxva2";
        case HwDecMode::NvDec: return "nvdec";
        case HwDecMode::Vulkan: return "vulkan";
        case HwDecMode::Off: return "no";
        default: return "auto-safe";
    }
}

HwDecMode hwdecFromName(const std::string& name) {
    if (name == "auto") return HwDecMode::Auto;
    if (name == "d3d11va" || name == "d3d11") return HwDecMode::D3D11;
    if (name == "dxva2") return HwDecMode::DXVA2;
    if (name == "nvdec" || name == "cuda") return HwDecMode::NvDec;
    if (name == "vulkan") return HwDecMode::Vulkan;
    if (name == "no" || name == "off") return HwDecMode::Off;
    return HwDecMode::AutoSafe;
}

const char* fitModeName(FitMode mode) {
    switch (mode) {
        case FitMode::Cover: return "cover";
        case FitMode::Stretch: return "stretch";
        case FitMode::Original: return "original";
        default: return "contain";
    }
}

FitMode fitModeFromName(const std::string& name) {
    if (name == "cover") return FitMode::Cover;
    if (name == "stretch") return FitMode::Stretch;
    if (name == "original") return FitMode::Original;
    return FitMode::Contain;
}

const char* repeatModeName(RepeatMode mode) {
    switch (mode) {
        case RepeatMode::One: return "one";
        case RepeatMode::All: return "all";
        default: return "off";
    }
}

}  // namespace mss
