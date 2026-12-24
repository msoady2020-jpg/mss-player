// A deliberately small libmpv exercise, used by CI to separate "our engine is
// at fault" from "this machine or this mpv build cannot play the file".
// It never touches Qt widgets, the observer bridge or the property watchers
// unless asked to, so each level can be tested on its own.

#include <chrono>
#include <cstdio>
#include <string>
#include <thread>
#include <vector>

#include <mpv/client.h>

#include "mss/core/Log.h"
#include "mss/media/MpvLibrary.h"

namespace mss::app {
namespace {

void report(const std::string& line) {
    std::printf("MPVPROBE %s\n", line.c_str());
    std::fflush(stdout);
    logInfo("mpvprobe", line);
}

}  // namespace

// mode bits: 1 = request log messages, 2 = observe properties
int runMpvProbe(const std::string& file, int mode) {
    auto& lib = media::MpvLibrary::instance();
    if (!lib.load()) {
        report("load-failed " + lib.error());
        return 3;
    }
    report("library " + lib.path() + " version " + lib.version() +
           " api " + std::to_string(lib.clientApiVersion ? lib.clientApiVersion() : 0));

    mpv_handle* handle = lib.create();
    if (!handle) {
        report("create-failed");
        return 3;
    }
    lib.setOptionString(handle, "vo", "null");
    lib.setOptionString(handle, "ao", "null");
    lib.setOptionString(handle, "hwdec", "no");
    lib.setOptionString(handle, "idle", "yes");
    lib.setOptionString(handle, "terminal", "no");
    if (lib.initialize(handle) < 0) {
        report("initialize-failed");
        return 3;
    }
    report("initialized");
    if (mode & 1) {
        lib.requestLogMessages(handle, "warn");
        report("log-messages-requested");
    }
    if (mode & 2) {
        lib.observeProperty(handle, 1, "time-pos", MPV_FORMAT_DOUBLE);
        lib.observeProperty(handle, 2, "duration", MPV_FORMAT_DOUBLE);
        report("properties-observed");
    }

    const char* args[] = {"loadfile", file.c_str(), nullptr};
    const int rc = lib.command(handle, args);
    report("loadfile rc=" + std::to_string(rc));
    if (rc < 0) return 4;

    double position = 0.0;
    double duration = 0.0;
    for (int step = 0; step < 24; ++step) {
        std::this_thread::sleep_for(std::chrono::milliseconds(500));
        if (lib.getProperty(handle, "time-pos", MPV_FORMAT_DOUBLE, &position) >= 0) {
            // ignore failures: the property is absent before playback starts
        }
        lib.getProperty(handle, "duration", MPV_FORMAT_DOUBLE, &duration);
        // Drain events so mpv's queue never blocks, and report what arrives.
        while (auto* event = static_cast<mpv_event*>(lib.waitEvent(handle, 0.0))) {
            if (event->event_id == MPV_EVENT_LOG_MESSAGE && (mode & 1)) {
                const auto* message = static_cast<mpv_event_log_message*>(event->data);
                if (message && message->text) {
                    std::string text = message->text;
                    while (!text.empty() && (text.back() == '\n' || text.back() == '\r')) text.pop_back();
                    report(std::string("log[") + (message->level ? message->level : "?") + "] " + text);
                }
            } else if (event->event_id == MPV_EVENT_FILE_LOADED) {
                report("event file-loaded");
            } else if (event->event_id == MPV_EVENT_END_FILE) {
                const auto* end = static_cast<mpv_event_end_file*>(event->data);
                report("event end-file reason=" + std::to_string(end ? end->reason : -1));
            }
        }
        char buffer[96];
        std::snprintf(buffer, sizeof buffer, "t=%.1fs position=%.3f duration=%.3f", (step + 1) * 0.5, position,
                      duration);
        report(buffer);
        if (position > 2.0) {
            report("playback-advanced");
            lib.terminateDestroy(handle);
            return 0;
        }
    }
    report("playback-did-not-advance");
    lib.terminateDestroy(handle);
    return 5;
}

}  // namespace mss::app
