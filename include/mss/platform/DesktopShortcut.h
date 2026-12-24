#pragma once

#include <string>

namespace mss::platform {

// The desktop shortcut is a plain .lnk on the current user's desktop: no
// installer, no admin rights, no registry entry. Windows itself refuses to let
// an app set a file association quietly, but a shortcut the user can delete is
// fair game.
struct ShortcutResult {
    bool created = false;
    std::string path;      // the .lnk the attempt used, even when it failed
    std::string error;     // empty when created
};

// Full path of "<Desktop>/MSS Player.lnk" for the current user.
std::string desktopShortcutPath();

// True when that .lnk already exists on disk.
bool desktopShortcutExists(const std::string& path);

// Creates the shortcut pointing at targetExe, with the exe's own icon.
ShortcutResult createDesktopShortcut(const std::string& targetExe);

}  // namespace mss::platform
