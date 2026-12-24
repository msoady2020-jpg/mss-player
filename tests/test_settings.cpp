#include <string>

#include "mss/core/Fs.h"
#include "mss/settings/Settings.h"
#include "test_framework.h"

using namespace mss;

TEST(settings_defaults_match_reference) {
    const Settings settings = Settings::defaults();
    CHECK(settings.language == Language::English);
    CHECK(settings.uiMode == UiMode::Advanced);
    CHECK(settings.perfMode == PerfMode::Balanced);
    CHECK(settings.hwdec == HwDecMode::AutoSafe);
    CHECK_NEAR(settings.volume, 1.0, 1e-9);
    CHECK(settings.autoResume);
    CHECK(settings.autoplayNext);
    CHECK_EQ(settings.subtitle.size, 42);
    CHECK_EQ(settings.subtitle.color, std::string("#ffffff"));
    CHECK_EQ(settings.shortcutFor("playPause"), std::string("Space"));
    CHECK_EQ(settings.shortcutFor("fullscreen"), std::string("F"));
    CHECK_EQ(settings.shortcutFor("seekBack"), std::string("Left"));
}

TEST(settings_roundtrip_json) {
    Settings settings = Settings::defaults();
    settings.language = Language::Arabic;
    settings.uiMode = UiMode::Studio;
    settings.perfMode = PerfMode::Quality;
    settings.hwdec = HwDecMode::D3D11;
    settings.volume = 0.42;
    settings.subtitle.size = 58;
    settings.eq[3] = 6.5;
    settings.folders = {"/media/movies", "/media/shows"};
    settings.setShortcut("playPause", "K");

    const JsonValue json = settings.toJson();
    const Settings restored = Settings::fromJson(json);
    CHECK(restored.language == Language::Arabic);
    CHECK(restored.uiMode == UiMode::Studio);
    CHECK(restored.perfMode == PerfMode::Quality);
    CHECK(restored.hwdec == HwDecMode::D3D11);
    CHECK_NEAR(restored.volume, 0.42, 1e-9);
    CHECK_EQ(restored.subtitle.size, 58);
    CHECK_NEAR(restored.eq[3], 6.5, 1e-9);
    CHECK_EQ(restored.folders.size(), static_cast<size_t>(2));
    CHECK_EQ(restored.shortcutFor("playPause"), std::string("K"));
}

TEST(settings_clamps_untrusted_values) {
    auto parsed = JsonValue::parse(R"({
        "playback": {"volume": 42.0, "speed": 99, "zoom": -3,
                     "effects": {"sharpen": {"on": true, "v": 900}}},
        "subtitles": {"size": 900, "outline": 40, "bg": 5, "delay": 9000},
        "audio": {"eq": [99,99,99,99,99,99,99,99,99,99]},
        "library": {"thumbCacheMb": -5},
        "interface": {"language": "fr"}
    })");
    CHECK(parsed.ok());
    const Settings settings = Settings::fromJson(parsed.value());
    CHECK_NEAR(settings.volume, 1.5, 1e-9);
    CHECK_NEAR(settings.speed, 4.0, 1e-9);
    CHECK_NEAR(settings.zoom, 0.5, 1e-9);
    CHECK_NEAR(settings.effects.sharpen.value, 100.0, 1e-9);
    CHECK_EQ(settings.subtitle.size, 160);
    CHECK_EQ(settings.subtitle.outline, 8);
    CHECK_NEAR(settings.subtitle.backgroundOpacity, 1.0, 1e-9);
    CHECK_NEAR(settings.subtitle.delaySec, 60.0, 1e-9);
    CHECK_NEAR(settings.eq[0], 12.0, 1e-9);
    CHECK_EQ(settings.thumbCacheMb, 0);
    CHECK(settings.language == Language::English);  // unknown language falls back
}

TEST(settings_garbage_input_keeps_defaults) {
    const Settings fromArray = Settings::fromJson(JsonValue::array());
    CHECK(fromArray.language == Language::English);
    CHECK_NEAR(fromArray.volume, 1.0, 1e-9);

    const Settings fromString = Settings::fromJson(JsonValue("nonsense"));
    CHECK_NEAR(fromString.volume, 1.0, 1e-9);
}

TEST(settings_store_roundtrip_file) {
    const std::string path = fs::tempDir() + "/mss_settings_test.json";
    fs::removeFile(path);
    SettingsStore store(path);
    CHECK(store.load());
    store.settings().language = Language::Arabic;
    store.settings().subtitle.size = 50;
    std::string error;
    CHECK(store.save(&error));
    CHECK(error.empty());

    SettingsStore reloaded(path);
    CHECK(reloaded.load(&error));
    CHECK(reloaded.settings().language == Language::Arabic);
    CHECK_EQ(reloaded.settings().subtitle.size, 50);

    const std::string exportPath = fs::tempDir() + "/mss_settings_export.json";
    CHECK(store.exportTo(exportPath, &error));
    SettingsStore imported(fs::tempDir() + "/mss_settings_import_target.json");
    CHECK(imported.importFrom(exportPath, &error));
    CHECK(imported.settings().language == Language::Arabic);
}

TEST(settings_store_corrupt_file_uses_defaults) {
    const std::string path = fs::tempDir() + "/mss_settings_corrupt.json";
    fs::writeFileAtomic(path, "{not json at all");
    SettingsStore store(path);
    std::string error;
    CHECK(!store.load(&error));
    CHECK(!error.empty());
    CHECK_NEAR(store.settings().volume, 1.0, 1e-9);
}

TEST(settings_mode_names) {
    CHECK_EQ(std::string(hwdecName(HwDecMode::D3D11)), std::string("d3d11va"));
    CHECK(hwdecFromName("dxva2") == HwDecMode::DXVA2);
    CHECK(hwdecFromName("auto-safe") == HwDecMode::AutoSafe);
    CHECK_EQ(std::string(uiModeName(UiMode::Studio)), std::string("studio"));
    CHECK_EQ(std::string(fitModeName(FitMode::Cover)), std::string("cover"));
    CHECK(fitModeFromName("stretch") == FitMode::Stretch);
    CHECK_EQ(std::string(repeatModeName(RepeatMode::One)), std::string("one"));
}

TEST(media_folder_and_shortcut_flags_survive_a_round_trip) {
    // The picker reopens where the user left it, and the desktop shortcut is
    // only ever placed once: both facts live in settings.json.
    Settings s;
    s.lastMediaDir = "D:/Media/Arabic";
    s.createDesktopShortcut = false;
    s.desktopShortcutCreated = true;
    const Settings back = Settings::fromJson(s.toJson());
    CHECK_EQ(back.lastMediaDir, std::string("D:/Media/Arabic"));
    CHECK(!back.createDesktopShortcut);
    CHECK(back.desktopShortcutCreated);

    // Defaults for a fresh install: one shortcut on first run, never a repeat.
    const Settings fresh = Settings::fromJson(JsonValue::parse("{}").value());
    CHECK(fresh.createDesktopShortcut);
    CHECK(!fresh.desktopShortcutCreated);
}
