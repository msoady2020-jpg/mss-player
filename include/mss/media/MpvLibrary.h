#pragma once

#include <cstdint>
#include <string>
#include <vector>

struct mpv_handle;
struct mpv_render_context;

namespace mss::media {

// Loads libmpv at runtime. The player is not linked against libmpv, so a missing
// or mismatched runtime produces a clear error instead of a load-time crash.
class MpvLibrary {
public:
    static MpvLibrary& instance();

    bool load(const std::string& explicitPath = {});
    [[nodiscard]] bool loaded() const { return handle_ != nullptr; }
    [[nodiscard]] std::string path() const { return path_; }
    [[nodiscard]] std::string error() const { return error_; }
    [[nodiscard]] std::string version() const { return version_; }

    // mpv client API
    mpv_handle* (*create)() = nullptr;
    int (*initialize)(mpv_handle*) = nullptr;
    void (*terminateDestroy)(mpv_handle*) = nullptr;
    int (*setOptionString)(mpv_handle*, const char*, const char*) = nullptr;
    int (*setPropertyString)(mpv_handle*, const char*, const char*) = nullptr;
    int (*setProperty)(mpv_handle*, const char*, int, void*) = nullptr;
    int (*getProperty)(mpv_handle*, const char*, int, void*) = nullptr;
    char* (*getPropertyString)(mpv_handle*, const char*) = nullptr;
    int (*command)(mpv_handle*, const char**) = nullptr;
    // Optional: the only way to ask mpv for a frame step without blocking the
    // thread that draws the window.
    int (*commandAsync)(mpv_handle*, uint64_t, const char**) = nullptr;
    int (*observeProperty)(mpv_handle*, uint64_t, const char*, int) = nullptr;
    int (*unobserveProperty)(mpv_handle*, uint64_t) = nullptr;
    void* (*waitEvent)(mpv_handle*, double) = nullptr;
    int (*requestLogMessages)(mpv_handle*, const char*) = nullptr;
    const char* (*errorString)(int) = nullptr;
    unsigned long (*clientApiVersion)() = nullptr;
    void (*free)(void*) = nullptr;
    void (*freeNodeContents)(void* /*mpv_node*/) = nullptr;

    // render API (optional: the UI falls back to window embedding when absent)
    int (*renderContextCreate)(mpv_render_context**, mpv_handle*, void* /*params*/) = nullptr;
    void (*renderContextSetUpdateCallback)(mpv_render_context*, void (*)(void*), void*) = nullptr;
    uint64_t (*renderContextUpdate)(mpv_render_context*) = nullptr;
    int (*renderContextRender)(mpv_render_context*, void* /*params*/) = nullptr;
    void (*renderContextReportSwap)(mpv_render_context*) = nullptr;
    void (*renderContextFree)(mpv_render_context*) = nullptr;

    // Every entry point the widget calls, not just the two obvious ones: a
    // partially bound render API is a null call waiting for the first frame.
    [[nodiscard]] bool hasRenderApi() const {
        return renderContextCreate != nullptr && renderContextSetUpdateCallback != nullptr &&
               renderContextUpdate != nullptr && renderContextRender != nullptr &&
               renderContextReportSwap != nullptr && renderContextFree != nullptr;
    }

private:
    MpvLibrary() = default;
    void* handle_ = nullptr;
    std::string path_;
    std::string error_;
    std::string version_;
};

}  // namespace mss::media
