#include "platform/FileAssociationWriter.h"

#ifdef Q_OS_WIN
#include <windows.h>

#include <vector>
#endif

namespace mss::platform {

bool associationsAvailable() {
#ifdef Q_OS_WIN
    return true;
#else
    return false;
#endif
}

#ifdef Q_OS_WIN
namespace {

std::wstring widen(const std::string& text) {
    if (text.empty()) return {};
    const int size = MultiByteToWideChar(CP_UTF8, 0, text.c_str(), static_cast<int>(text.size()), nullptr, 0);
    std::wstring wide(static_cast<size_t>(size), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.c_str(), static_cast<int>(text.size()), wide.data(), size);
    return wide;
}

bool writeValue(const std::string& key, const std::string& name, const std::string& value, std::string& error) {
    HKEY handle = nullptr;
    const std::wstring wideKey = widen(key);
    const LONG created = RegCreateKeyExW(HKEY_CURRENT_USER, wideKey.c_str(), 0, nullptr, 0, KEY_WRITE, nullptr, &handle,
                                         nullptr);
    if (created != ERROR_SUCCESS) {
        error = "Could not open HKCU\\" + key + " (error " + std::to_string(created) + ")";
        return false;
    }
    const std::wstring wideName = widen(name);
    const std::wstring wideValue = widen(value);
    const LONG written = RegSetValueExW(handle, name.empty() ? nullptr : wideName.c_str(), 0, REG_SZ,
                                        reinterpret_cast<const BYTE*>(wideValue.c_str()),
                                        static_cast<DWORD>((wideValue.size() + 1) * sizeof(wchar_t)));
    RegCloseKey(handle);
    if (written != ERROR_SUCCESS) {
        error = "Could not write " + name + " under HKCU\\" + key + " (error " + std::to_string(written) + ")";
        return false;
    }
    return true;
}

bool deleteTree(const std::string& key, std::string& error) {
    const std::wstring wideKey = widen(key);
    const LONG removed = RegDeleteTreeW(HKEY_CURRENT_USER, wideKey.c_str());
    if (removed != ERROR_SUCCESS && removed != ERROR_FILE_NOT_FOUND) {
        error = "Could not remove HKCU\\" + key + " (error " + std::to_string(removed) + ")";
        return false;
    }
    return true;
}

}  // namespace
#endif

bool writeAssociations(const AssociationPlan& plan, std::string& error) {
#ifdef Q_OS_WIN
    for (const auto& entry : plan.entries) {
        if (!writeValue(entry.key, entry.name, entry.value, error)) return false;
    }
    return true;
#else
    (void)plan;
    error = "File associations are registered on Windows only.";
    return false;
#endif
}


bool removeAssociations(const AssociationPlan& plan, std::string& error) {
#ifdef Q_OS_WIN
    // Delete whole trees: the entries the plan wrote live under these keys.
    for (const char* progId : {"mss.player.video", "mss.player.audio", "mss.player.subtitle"}) {
        if (!deleteTree(std::string("Software\\Classes\\") + progId, error)) return false;
    }
    for (const auto& ext : plan.extensions) {
        const std::string progId = progIdForExtension(ext);
        if (progId.empty()) continue;
        HKEY handle = nullptr;
        const std::wstring wideKey = widen("Software\\Classes\\" + ext + "\\OpenWithProgids");
        if (RegOpenKeyExW(HKEY_CURRENT_USER, wideKey.c_str(), 0, KEY_SET_VALUE, &handle) == ERROR_SUCCESS) {
            RegDeleteValueW(handle, widen(progId).c_str());
            RegCloseKey(handle);
        }
    }
    if (!plan.applicationsKey.empty() && !deleteTree(plan.applicationsKey, error)) return false;
    if (!deleteTree(plan.capabilitiesKey, error)) return false;
    // Only our own value here: the key is shared with every other app.
    HKEY registered = nullptr;
    const std::wstring registeredKey = widen("Software\\RegisteredApplications");
    if (RegOpenKeyExW(HKEY_CURRENT_USER, registeredKey.c_str(), 0, KEY_SET_VALUE, &registered) == ERROR_SUCCESS) {
        RegDeleteValueW(registered, widen("MSS Player").c_str());
        RegCloseKey(registered);
    }
    return true;
#else
    (void)plan;
    error = "File associations are a Windows feature";
    return false;
#endif
}

}  // namespace mss::platform