#include "mss/plugins/PluginManifest.h"

#include <algorithm>
#include <filesystem>

#include "mss/core/Fs.h"
#include "mss/core/Log.h"
#include "mss/core/Str.h"

namespace mss::plugins {

const std::vector<std::string>& PluginManifest::knownCapabilities() {
    static const std::vector<std::string> capabilities = {"picture-presets", "subtitle-transforms", "themes"};
    return capabilities;
}

bool PluginManifest::hasCapability(const std::string& capability) const {
    return std::find(capabilities.begin(), capabilities.end(), capability) != capabilities.end();
}

size_t PluginManifest::presetCount() const {
    size_t count = 0;
    if (picturePresets.isObject()) count += picturePresets.members().size();
    if (subtitleTransforms.isObject()) count += subtitleTransforms.members().size();
    if (themes.isObject()) count += themes.members().size();
    return count;
}

Result<PluginManifest> PluginManifest::parse(const JsonValue& json, const std::string& sourcePath) {
    if (!json.isObject()) return Result<PluginManifest>(Error("plugin manifest must be a JSON object"));

    PluginManifest manifest;
    manifest.sourcePath = sourcePath;
    manifest.id = json.stringAt("id");
    manifest.name = json.stringAt("name");
    manifest.version = json.stringAt("version");
    manifest.author = json.stringAt("author");
    manifest.description = json.stringAt("description");
    manifest.homepage = json.stringAt("homepage");
    manifest.enabled = json.boolAt("enabled", true);

    if (manifest.id.empty()) return Result<PluginManifest>(Error("plugin manifest needs an id"));
    if (manifest.name.empty()) manifest.name = manifest.id;
    if (manifest.id.size() > 64) return Result<PluginManifest>(Error("plugin id is too long"));
    for (const char c : manifest.id) {
        const bool allowed = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
                             c == '.' || c == '-' || c == '_';
        if (!allowed) return Result<PluginManifest>(Error("plugin id may only contain letters, digits, '.', '-' and '_'"));
    }

    if (const JsonValue* caps = json.find("capabilities"); caps && caps->isArray()) {
        for (const auto& item : caps->items()) {
            if (!item.isString()) continue;
            const std::string capability = item.asString();
            const auto& known = knownCapabilities();
            if (std::find(known.begin(), known.end(), capability) == known.end()) {
                logWarn("plugins", "ignoring unknown capability '" + capability + "' in " + manifest.id);
                continue;
            }
            manifest.capabilities.push_back(capability);
        }
    }
    if (const JsonValue* presets = json.find("picturePresets"); presets && presets->isObject()) {
        manifest.picturePresets = *presets;
    }
    if (const JsonValue* transforms = json.find("subtitleTransforms"); transforms && transforms->isObject()) {
        manifest.subtitleTransforms = *transforms;
    }
    if (const JsonValue* themes = json.find("themes"); themes && themes->isObject()) {
        manifest.themes = *themes;
    }
    return Result<PluginManifest>(std::move(manifest));
}

Result<PluginManifest> PluginManifest::loadFile(const std::string& path) {
    std::string data;
    if (!fs::readFile(path, data)) return Result<PluginManifest>(Error("cannot read plugin manifest: " + path));
    auto parsed = JsonValue::parse(data);
    if (!parsed) return Result<PluginManifest>(Error("invalid plugin JSON: " + parsed.error().message));
    return parse(parsed.value(), path);
}

std::vector<PluginManifest> PluginManifest::loadDirectory(const std::string& directory) {
    std::vector<PluginManifest> plugins;
    if (!fs::isDirectory(directory)) return plugins;
    std::error_code ec;
    for (std::filesystem::directory_iterator it(fs::fromUtf8(directory), ec), end; !ec && it != end; it.increment(ec)) {
        if (!it->is_regular_file(ec)) continue;
        const std::string path = fs::toUtf8(it->path());
        if (fs::extensionLower(path) != "json") continue;
        auto manifest = loadFile(path);
        if (!manifest) {
            logWarn("plugins", manifest.error().message);
            continue;
        }
        plugins.push_back(std::move(manifest.value()));
    }
    std::sort(plugins.begin(), plugins.end(), [](const PluginManifest& a, const PluginManifest& b) {
        return str::naturalCompare(a.name, b.name) < 0;
    });
    return plugins;
}

JsonValue PluginManifest::toJson() const {
    JsonValue root = JsonValue::object();
    root["id"] = JsonValue(id);
    root["name"] = JsonValue(name);
    root["version"] = JsonValue(version);
    root["author"] = JsonValue(author);
    root["description"] = JsonValue(description);
    root["homepage"] = JsonValue(homepage);
    root["enabled"] = JsonValue(enabled);
    JsonValue caps = JsonValue::array();
    for (const auto& capability : capabilities) caps.push(JsonValue(capability));
    root["capabilities"] = caps;
    root["picturePresets"] = picturePresets;
    root["subtitleTransforms"] = subtitleTransforms;
    root["themes"] = themes;
    root["sourcePath"] = JsonValue(sourcePath);
    return root;
}

}  // namespace mss::plugins
