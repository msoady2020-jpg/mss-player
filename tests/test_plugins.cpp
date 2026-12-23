#include <filesystem>
#include <string>

#include "mss/core/Fs.h"
#include "mss/plugins/PluginManifest.h"
#include "test_framework.h"

using namespace mss;
using namespace mss::plugins;

TEST(plugins_parse_valid_manifest) {
    const char* json = R"({
      "id": "com.example.cinema-presets",
      "name": "Cinema Presets",
      "version": "1.0.0",
      "author": "MSS Community",
      "capabilities": ["picture-presets", "themes"],
      "picturePresets": {"noir": {"contrast": 12, "saturation": -40}},
      "themes": {"midnight": {"accent": "#e0a33e"}}
    })";
    auto parsed = JsonValue::parse(json);
    CHECK(parsed.ok());
    auto manifest = PluginManifest::parse(parsed.value(), "/plugins/cinema.json");
    CHECK(manifest.ok());
    CHECK_EQ(manifest.value().id, std::string("com.example.cinema-presets"));
    CHECK_EQ(manifest.value().name, std::string("Cinema Presets"));
    CHECK(manifest.value().hasCapability("picture-presets"));
    CHECK(!manifest.value().hasCapability("subtitle-transforms"));
    CHECK_EQ(manifest.value().presetCount(), static_cast<size_t>(2));
}

TEST(plugins_reject_manifest_without_id) {
    auto parsed = JsonValue::parse(R"({"name":"No id"})");
    CHECK(parsed.ok());
    auto manifest = PluginManifest::parse(parsed.value());
    CHECK(!manifest.ok());
}

TEST(plugins_reject_path_traversal_in_id) {
    auto parsed = JsonValue::parse(R"({"id":"../evil"})");
    CHECK(parsed.ok());
    auto manifest = PluginManifest::parse(parsed.value());
    CHECK(!manifest.ok());
}

TEST(plugins_ignore_unknown_capabilities) {
    auto parsed = JsonValue::parse(R"({"id":"x.y","capabilities":["native-code","picture-presets"]})");
    CHECK(parsed.ok());
    auto manifest = PluginManifest::parse(parsed.value());
    CHECK(manifest.ok());
    CHECK_EQ(manifest.value().capabilities.size(), static_cast<size_t>(1));
    CHECK_EQ(manifest.value().capabilities[0], std::string("picture-presets"));
}

TEST(plugins_load_directory) {
    const std::string dir = fs::tempDir() + "/mss_plugins_test";
    fs::ensureDirectory(dir);
    fs::writeFileAtomic(dir + "/a.json", R"({"id":"a.one","name":"A"})");
    fs::writeFileAtomic(dir + "/b.json", R"({"id":"b.two","name":"B"})");
    fs::writeFileAtomic(dir + "/broken.json", "{oops");
    fs::writeFileAtomic(dir + "/notes.txt", "not a plugin");

    const auto plugins = PluginManifest::loadDirectory(dir);
    CHECK_EQ(plugins.size(), static_cast<size_t>(2));
    CHECK_EQ(plugins[0].id, std::string("a.one"));
    CHECK_EQ(plugins[1].id, std::string("b.two"));
}

TEST(plugins_manifest_roundtrip) {
    auto parsed = JsonValue::parse(R"({"id":"x.y","name":"X","capabilities":["themes"]})");
    auto manifest = PluginManifest::parse(parsed.value()).value();
    const JsonValue json = manifest.toJson();
    auto again = PluginManifest::parse(json);
    CHECK(again.ok());
    CHECK_EQ(again.value().id, std::string("x.y"));
    CHECK(again.value().hasCapability("themes"));
}
