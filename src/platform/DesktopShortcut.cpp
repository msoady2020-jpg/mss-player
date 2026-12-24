#include "mss/platform/DesktopShortcut.h"

#include "mss/core/Log.h"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <objbase.h>
#include <shlobj.h>
#include <shobjidl.h>

#include <cstdio>
#include <string>

#include "mss/core/Fs.h"
#endif

namespace mss::platform {

#ifdef _WIN32
namespace {

std::string widenToUtf8(const std::wstring& text) {
    if (text.empty()) return {};
    const int size = WideCharToMultiByte(CP_UTF8, 0, text.c_str(), static_cast<int>(text.size()),
                                         nullptr, 0, nullptr, nullptr);
    if (size <= 0) return {};
    std::string out(static_cast<size_t>(size), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text.c_str(), static_cast<int>(text.size()), out.data(), size, nullptr, nullptr);
    return out;
}

std::wstring widen(const std::string& text) {
    if (text.empty()) return {};
    const int size = MultiByteToWideChar(CP_UTF8, 0, text.c_str(), static_cast<int>(text.size()), nullptr, 0);
    if (size <= 0) return {};
    std::wstring out(static_cast<size_t>(size), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.c_str(), static_cast<int>(text.size()), out.data(), size);
    return out;
}

std::string desktopDirectory() {
    PWSTR raw = nullptr;
    // The desktop of the user running the app, wherever Windows put it: OneDrive
    // redirection moves it, and a hard-coded %USERPROFILE%\Desktop then misses.
    if (FAILED(SHGetKnownFolderPath(FOLDERID_Desktop, KF_FLAG_DEFAULT, nullptr, &raw)) || raw == nullptr) {
        if (raw) CoTaskMemFree(raw);
        return {};
    }
    std::wstring wide(raw);
    CoTaskMemFree(raw);
    return widenToUtf8(wide);
}

std::string lastErrorText(const char* step, HRESULT hr) {
    char buffer[96];
    std::snprintf(buffer, sizeof(buffer), "%s failed (0x%08lX)", step, static_cast<unsigned long>(hr));
    return buffer;
}

}  // namespace

std::string desktopShortcutPath() {
    const std::string desktop = desktopDirectory();
    if (desktop.empty()) return {};
    return fs::join(desktop, "MSS Player.lnk");
}

bool desktopShortcutExists(const std::string& path) {
    return !path.empty() && fs::isRegularFile(path);
}

ShortcutResult createDesktopShortcut(const std::string& targetExe) {
    ShortcutResult result;
    result.path = desktopShortcutPath();
    if (result.path.empty()) {
        result.error = "the desktop folder could not be resolved";
        return result;
    }
    if (targetExe.empty() || !fs::isRegularFile(targetExe)) {
        result.error = "the executable path is not a file";
        return result;
    }

    // Qt has usually already put this thread in an apartment; RPC_E_CHANGED_MODE
    // means someone else chose first, which is fine because IShellLink does not
    // care which apartment it runs in.
    const HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    const bool uninit = SUCCEEDED(com);

    IShellLinkW* link = nullptr;
    HRESULT hr = CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_IShellLinkW,
                                  reinterpret_cast<void**>(&link));
    if (FAILED(hr) || link == nullptr) {
        result.error = lastErrorText("CoCreateInstance(ShellLink)", hr);
        if (uninit) CoUninitialize();
        return result;
    }

    const std::wstring exe = widen(targetExe);
    link->SetPath(exe.c_str());
    link->SetWorkingDirectory(widen(fs::parentDir(targetExe)).c_str());
    link->SetDescription(L"MSS Player - offline media player");
    // Index 0 is the icon the executable carries from its resource.
    link->SetIconLocation(exe.c_str(), 0);

    IPersistFile* file = nullptr;
    hr = link->QueryInterface(IID_IPersistFile, reinterpret_cast<void**>(&file));
    if (SUCCEEDED(hr) && file != nullptr) {
        hr = file->Save(widen(result.path).c_str(), TRUE);
        file->Release();
    }
    link->Release();
    if (uninit) CoUninitialize();

    if (FAILED(hr)) {
        result.error = lastErrorText("saving the shortcut", hr);
        return result;
    }
    result.created = true;
    return result;
}

#else

std::string desktopShortcutPath() { return {}; }

bool desktopShortcutExists(const std::string& path) {
    (void)path;
    return false;
}

ShortcutResult createDesktopShortcut(const std::string& targetExe) {
    ShortcutResult result;
    (void)targetExe;
    result.error = "desktop shortcuts are a Windows feature";
    return result;
}

#endif

}  // namespace mss::platform
