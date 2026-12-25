#pragma once

#include <array>
#include <map>
#include <string>
#include <vector>

#include "mss/core/I18n.h"
#include "mss/core/Json.h"
#include "mss/core/Types.h"
#include "mss/media/PictureAuto.h"
#include "mss/settings/PerFileState.h"

namespace mss {

struct EffectKnob {
    bool enabled = false;
    double value = 0.0;
};

struct Effects {
    EffectKnob sharpen{false, 30};
    EffectKnob edge{false, 30};
    EffectKnob denoise{false, 25};
    EffectKnob deband{false, 30};
    EffectKnob brightness{true, 1};
    EffectKnob contrast{true, 1};
    EffectKnob saturation{true, 1};
    EffectKnob gamma{true, 1};
    EffectKnob temperature{true, 0};

    [[nodiscard]] bool anyHeavyStage() const { return sharpen.enabled || edge.enabled || denoise.enabled || deband.enabled; }
};

// Everything the user can change. Serialized to settings.json next to the
// database (or beside the executable in portable mode).
struct Settings {
    int schemaVersion = 2;

    // interface
    Language language = Language::English;
    UiMode uiMode = UiMode::Advanced;
    std::string theme = "graphite-amber";
    bool highContrast = false;
    bool reduceMotion = false;
    std::map<std::string, bool> sections{{"continueWatching", true}, {"recent", true}, {"favorites", true},
                                         {"quick", true}, {"system", true}};
    std::map<std::string, std::string> shortcuts;

    // playback
    PerfMode perfMode = PerfMode::Balanced;
    HwDecMode hwdec = HwDecMode::AutoSafe;
    bool allowSoftwareFallback = true;
    FitMode fit = FitMode::Contain;
    double zoom = 1.0;
    Effects effects;
    std::string picturePreset = "natural";
    std::string toneMapping = "auto";
    media::AutoUpscaleMode autoUpscale = media::AutoUpscaleMode::Auto;
    // Shader upscaling, embedded in the exe and written out at run time. One
    // choice, not two switches: two CNN chains stacked is worse than either, and
    // "off" has to be unambiguous. off | light | anime | live; "light" is the
    // one CNN pass, for the machines that cannot hold the heavier chains.
    std::string shaderMode = "off";
    // What this build is, so the app can say what changed once per build, and
    // whether the one-time hint about the shortcut list has been shown.
    // Intro windows learned from him, keyed by the folder the series lives in:
    // "folder|start|end" joined by ";;". Learning beats detection: one skip and
    // the next episode of the same series can offer the same window.
    std::string introWindows;
    std::string lastSeenBuild;
    bool keyHintShown = false;
    SubtitleStyle subtitle;
    std::array<double, 10> eq{0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
    double bassDb = 0.0;
    double trebleDb = 0.0;
    bool normalize = false;
    bool dialogueBoost = false;
    bool boostQuiet = false;
    bool nightMode = false;
    bool audioPassthrough = false;
    double audioDelaySec = 0.0;
    double volume = 1.0;   // 0..1.5, 100% is the natural maximum
    // Remember volume and speed per file, and keep the mini player above other windows.
    bool rememberPerFile = true;
    bool alwaysOnTop = false;
    int sleepTimerMinutes = 0;
    std::string sleepAction = "stop";   // stop | sleep | shutdown
    PerFileStore perFile;
    SeriesAudioPrefs seriesAudio;
    // Local-network remote control for a phone: off until the user turns it on.
    bool remoteEnabled = false;
    int remotePort = 8099;
    // Toolbox and playback helpers.
    bool autoCropBars = false;
    // Rescue Mode remembered per file: the profile that finally opened it.
    std::map<std::string, std::string> rescueProfiles;
    bool muted = false;
    double speed = 1.0;
    RepeatMode repeat = RepeatMode::Off;
    bool autoplayNext = true;
    bool autoResume = true;
    bool restoreSession = true;
    int64_t demuxerCacheMb = 512;

    // library
    std::vector<std::string> folders;
    bool watchFolders = true;
    int scanIntervalMinutes = 30;
    int thumbCacheMb = 256;
    bool generateThumbnails = true;
    std::string organizerLayout = "movies/{title} ({year})/{filename}";
    bool organizerDryRun = true;

    // diagnostics / advanced
    bool logging = true;
    bool adaptiveAsked = false;
    bool seen = false;
    std::string screenshotFormat = "png";
    int screenshotQuality = 92;
    bool screenshotProcessed = true;
    std::string updateChannel = "stable";
    bool checkUpdates = false;
    std::string lastFile;
    std::string lastFolder;
    // Last directory the open-file picker used, so it reopens there.
    std::string lastMediaDir;
    // Desktop shortcut: opt-out, and only ever created once.
    bool createDesktopShortcut = true;
    bool desktopShortcutCreated = false;
    // File types: registered once on first run so Explorer knows the program,
    // with the same opt-out and the same "only once" rule.
    bool registerFileTypes = true;
    bool fileTypesRegistered = false;
    std::string lastView = "home";

    [[nodiscard]] JsonValue toJson() const;
    // Applies a JSON object on top of the defaults, clamping every value.
    static Settings fromJson(const JsonValue& json);
    static Settings defaults();

    [[nodiscard]] std::string shortcutFor(const std::string& action) const;
    void setShortcut(const std::string& action, const std::string& keys);

    static const std::map<std::string, std::string>& defaultShortcuts();
    static const std::vector<std::string>& shortcutActions();
};

// Reads and writes settings.json. Missing or corrupt files fall back to
// defaults instead of failing the application start.
class SettingsStore {
public:
    explicit SettingsStore(std::string path);

    bool load(std::string* error = nullptr);
    bool save(std::string* error = nullptr) const;

    [[nodiscard]] Settings& settings() { return settings_; }
    [[nodiscard]] const Settings& settings() const { return settings_; }
    [[nodiscard]] const std::string& path() const { return path_; }
    void setPath(std::string path) { path_ = std::move(path); }

    bool exportTo(const std::string& path, std::string* error = nullptr) const;
    bool importFrom(const std::string& path, std::string* error = nullptr);
    void reset();

private:
    std::string path_;
    Settings settings_ = Settings::defaults();
};

const char* uiModeName(UiMode mode);
const char* perfModeName(PerfMode mode);
const char* autoUpscaleName(media::AutoUpscaleMode mode);
media::AutoUpscaleMode autoUpscaleFromName(const std::string& name);
const char* hwdecName(HwDecMode mode);
HwDecMode hwdecFromName(const std::string& name);
const char* fitModeName(FitMode mode);
FitMode fitModeFromName(const std::string& name);
const char* repeatModeName(RepeatMode mode);

}  // namespace mss
