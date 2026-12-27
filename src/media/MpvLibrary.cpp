#include "mss/media/MpvLibrary.h"

#include <cstdint>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <type_traits>
#include <vector>

#include "mss/core/Fs.h"
#include "mss/media/PeImports.h"
#include "mss/core/Log.h"

#if defined(_WIN32)
#include <windows.h>
#else
#include <dlfcn.h>
#endif

namespace mss::media {
namespace {

void* openLibrary(const std::string& path) {
#if defined(_WIN32)
    // UTF-8 to UTF-16 properly: widening byte by byte breaks any install path
    // with an Arabic or other non-ASCII character in it.
    const int size = MultiByteToWideChar(CP_UTF8, 0, path.c_str(), static_cast<int>(path.size()), nullptr, 0);
    if (size <= 0) return nullptr;
    std::wstring wide(static_cast<size_t>(size), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, path.c_str(), static_cast<int>(path.size()), wide.data(), size);
    return reinterpret_cast<void*>(LoadLibraryW(wide.c_str()));
#else
    return dlopen(path.c_str(), RTLD_NOW | RTLD_LOCAL);
#endif
}

void* resolve(void* handle, const char* name) {
#if defined(_WIN32)
    return reinterpret_cast<void*>(GetProcAddress(reinterpret_cast<HMODULE>(handle), name));
#else
    return dlsym(handle, name);
#endif
}

std::string lastLoadError() {
#if defined(_WIN32)
    return "LoadLibrary failed (error " + std::to_string(GetLastError()) + ")";
#else
    const char* message = dlerror();
    return message ? message : "dlopen failed";
#endif
}

#if defined(_WIN32)
std::wstring widen(const std::string& text) {
    if (text.empty()) return {};
    const int size = MultiByteToWideChar(CP_UTF8, 0, text.c_str(), static_cast<int>(text.size()), nullptr, 0);
    if (size <= 0) return {};
    std::wstring out(static_cast<size_t>(size), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.c_str(), static_cast<int>(text.size()), out.data(), size);
    return out;
}

// Windows says "error 126" and stops there: it never names the module it could
// not find. libmpv is built without delay-load imports, so one absent import
// (vulkan-1.dll on a machine with no Vulkan loader) makes the whole library
// unloadable. Read the import table out of the file and ask Windows to load
// each dependency in turn; the first one that fails is the answer the user
// needs, and it costs one file read that only happens on failure.
std::string firstMissingImport(const std::string& dllPath) {
    for (const auto& name : peImportNames(dllPath)) {
        // API sets (api-ms-win-*) are resolved by the loader, not by a file.
        if (name.rfind("api-ms-", 0) == 0 || name.rfind("ext-ms-", 0) == 0) continue;
        const HMODULE probe = LoadLibraryW(widen(name).c_str());
        if (probe == nullptr) return name;
        // Deliberately left loaded: it is one of libmpv's own dependencies and
        // will be resident anyway once the engine runs.
    }
    return {};
}
#endif

}  // namespace

MpvLibrary& MpvLibrary::instance() {
    static MpvLibrary library;
    return library;
}

bool MpvLibrary::load(const std::string& explicitPath) {
    if (handle_) return true;
    error_.clear();

    std::vector<std::string> candidates;
    if (!explicitPath.empty()) candidates.push_back(explicitPath);
#if defined(_WIN32)
    const std::string dir = fs::executableDir();
    for (const char* name : {"mpv-2.dll", "libmpv-2.dll", "mpv-1.dll", "libmpv.dll"}) {
        candidates.push_back(fs::join(dir, name));
    }
    for (const char* name : {"mpv-2.dll", "libmpv-2.dll", "mpv-1.dll", "libmpv.dll"}) candidates.push_back(name);
#elif defined(__APPLE__)
    const std::string dir = fs::executableDir();
    candidates.push_back(fs::join(dir, "libmpv.2.dylib"));
    candidates.push_back("libmpv.2.dylib");
    candidates.push_back("libmpv.dylib");
    candidates.push_back("/opt/homebrew/lib/libmpv.dylib");
    candidates.push_back("/usr/local/lib/libmpv.dylib");
#else
    const std::string dir = fs::executableDir();
    for (const char* name : {"libmpv.so.2", "libmpv.so.1", "libmpv.so"}) {
        candidates.push_back(fs::join(dir, name));
        candidates.push_back(name);
    }
    candidates.push_back("/usr/lib/x86_64-linux-gnu/libmpv.so.2");
    candidates.push_back("/usr/local/lib/libmpv.so");
#endif

    std::string existing;
    for (const auto& candidate : candidates) {
        if (existing.empty() && fs::isRegularFile(candidate)) existing = candidate;
        void* handle = openLibrary(candidate);
        if (!handle) continue;
        handle_ = handle;
        path_ = candidate;
        break;
    }
    if (!handle_) {
        std::string detail = lastLoadError();
        if (!existing.empty()) {
            // The file is there and Windows refused it. Say which dependency it
            // wanted, so the next report names a file instead of a number.
#if defined(_WIN32)
            const std::string missing = firstMissingImport(existing);
            if (!missing.empty()) detail += ", first import Windows could not load: " + missing;
#endif
            error_ = "libmpv is present but Windows could not load it (" + existing + "): " + detail;
        } else {
            error_ = "libmpv not found (" + detail + "). Place mpv-2.dll beside the executable.";
        }
        logError("mpv", error_);
        return false;
    }

    auto bind = [&](auto& slot, const char* name) {
        slot = reinterpret_cast<std::decay_t<decltype(slot)>>(resolve(handle_, name));
        return slot != nullptr;
    };

    bool ok = true;
    ok &= bind(create, "mpv_create");
    ok &= bind(initialize, "mpv_initialize");
    ok &= bind(terminateDestroy, "mpv_terminate_destroy");
    ok &= bind(setOptionString, "mpv_set_option_string");
    ok &= bind(setPropertyString, "mpv_set_property_string");
    ok &= bind(setProperty, "mpv_set_property");
    ok &= bind(getProperty, "mpv_get_property");
    ok &= bind(getPropertyString, "mpv_get_property_string");
    ok &= bind(command, "mpv_command");
    ok &= bind(observeProperty, "mpv_observe_property");
    ok &= bind(unobserveProperty, "mpv_unobserve_property");
    ok &= bind(waitEvent, "mpv_wait_event");
    ok &= bind(requestLogMessages, "mpv_request_log_messages");
    ok &= bind(errorString, "mpv_error_string");
    ok &= bind(clientApiVersion, "mpv_client_api_version");
    ok &= bind(free, "mpv_free");
    // Optional in older builds, but the engine frees node contents after every
    // node read: an unbound slot here was a null call at address 0.
    bind(freeNodeContents, "mpv_free_node_contents");
    // Optional: without it the engine runs a frame step on the mpv thread
    // instead of asking for it asynchronously from the UI thread.
    bind(commandAsync, "mpv_command_async");

    // Optional render API; absence only downgrades the video output path.
    bind(renderContextCreate, "mpv_render_context_create");
    bind(renderContextSetUpdateCallback, "mpv_render_context_set_update_callback");
    bind(renderContextUpdate, "mpv_render_context_update");
    bind(renderContextRender, "mpv_render_context_render");
    bind(renderContextReportSwap, "mpv_render_context_report_swap");
    bind(renderContextFree, "mpv_render_context_free");

    if (!ok) {
        error_ = "libmpv is missing required client API symbols: " + path_;
        logError("mpv", error_);
#if defined(_WIN32)
        FreeLibrary(reinterpret_cast<HMODULE>(handle_));
#else
        dlclose(handle_);
#endif
        handle_ = nullptr;
        return false;
    }

    if (clientApiVersion) {
        const unsigned long version = clientApiVersion();
        const unsigned long major = version >> 16;
        version_ = std::to_string(major) + "." + std::to_string(version & 0xFFFF);
    }
    logInfo("mpv", "loaded libmpv " + version_ + " from " + path_);
    return true;
}

}  // namespace mss::media
