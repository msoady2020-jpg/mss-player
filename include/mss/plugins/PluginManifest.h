#pragma once

#include <string>
#include <vector>

#include "mss/core/Json.h"
#include "mss/core/Result.h"

namespace mss::plugins {

// Declarative plugin package. MSS Player does not load native code from a plugin:
// a package may add picture presets, subtitle text transforms and themes, which
// the app validates and applies itself. That keeps the player's security story
// simple while still leaving room for community content.
struct PluginManifest {
    std::string id;
    std::string name;
    std::string version;
    std::string author;
    std::string description;
    std::string homepage;
    std::vector<std::string> capabilities;   // "picture-presets" | "subtitle-transforms" | "themes"
    JsonValue picturePresets = JsonValue::object();
    JsonValue subtitleTransforms = JsonValue::object();
    JsonValue themes = JsonValue::object();
    bool enabled = true;
    std::string sourcePath;

    [[nodiscard]] bool hasCapability(const std::string& capability) const;
    [[nodiscard]] size_t presetCount() const;

    static Result<PluginManifest> parse(const JsonValue& json, const std::string& sourcePath = {});
    static Result<PluginManifest> loadFile(const std::string& path);
    static std::vector<PluginManifest> loadDirectory(const std::string& directory);
    static const std::vector<std::string>& knownCapabilities();

    [[nodiscard]] JsonValue toJson() const;
};

}  // namespace mss::plugins
