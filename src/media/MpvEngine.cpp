#include "mss/media/MpvEngine.h"

#include <mpv/client.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <mutex>
#include <thread>

#include "mss/core/Fs.h"
#include "mss/core/Log.h"
#include "mss/core/Str.h"
#include "mss/media/AudioChain.h"
#include "mss/media/HwDecPolicy.h"
#include "mss/media/MpvLibrary.h"

namespace mss::media {
namespace {

std::string nodeToString(const mpv_node& node) {
    switch (node.format) {
        case MPV_FORMAT_STRING: return node.u.string ? node.u.string : "";
        case MPV_FORMAT_INT64: return std::to_string(node.u.int64);
        case MPV_FORMAT_DOUBLE: return std::to_string(node.u.double_);
        case MPV_FORMAT_FLAG: return node.u.flag ? "yes" : "no";
        default: return {};
    }
}

double nodeToDouble(const mpv_node& node, double fallback = 0.0) {
    switch (node.format) {
        case MPV_FORMAT_DOUBLE: return node.u.double_;
        case MPV_FORMAT_INT64: return static_cast<double>(node.u.int64);
        case MPV_FORMAT_STRING: {
            double value = 0.0;
            return str::toDouble(node.u.string ? node.u.string : "", value) ? value : fallback;
        }
        default: return fallback;
    }
}

const mpv_node* mapValue(const mpv_node& map, const char* key) {
    if (map.format != MPV_FORMAT_NODE_MAP || !map.u.list || !map.u.list->keys) return nullptr;
    for (int i = 0; i < map.u.list->num; ++i) {
        if (map.u.list->keys[i] && std::strcmp(map.u.list->keys[i], key) == 0) return &map.u.list->values[i];
    }
    return nullptr;
}

double nowMs() {
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

// mpv_command_async replies carry this userdata back, so a command the engine
// does not care about can never be mistaken for a frame step's reply.
constexpr uint64_t kStepReplyBase = 0x6d73730000000000ull;
constexpr uint64_t kSubReplyBase = 0x6d73730001000000ull;
constexpr double kStepDeadlineMs = 700.0;

}  // namespace

struct MpvEngine::Impl {
    mpv_handle* mpv = nullptr;
    std::thread thread;
    std::atomic<bool> running{false};
    std::atomic<bool> initialized{false};
    Observer* observer = nullptr;
    mutable std::mutex mutex;
    PlayerSnapshot snapshot;
    std::vector<TrackInfo> tracks;
    std::vector<Chapter> chapters;
    EngineConfig config;
    HwDecState hwdec;
    double pendingStart = 0.0;
    bool fileLoaded = false;
    bool opening = false;
    double lastEmitMs = 0.0;
    std::string lastError;
    bool softwareFallbackApplied = false;

    // Frame stepping state. One step at a time, and every field below is atomic
    // because the UI thread asks for the step while the mpv thread settles it.
    // frame-back-step is a precise backward seek: mpv does not guarantee it
    // while the picture is running, and two of them aimed at the same frame is
    // exactly the state that froze the player. So a step is issued only when the
    // previous one has settled, and a tap that arrives while one is pending is
    // dropped instead of queued.
    std::atomic<bool> stepPending{false};
    std::atomic<double> stepFromPos{0.0};
    std::atomic<double> stepFps{0.0};
    std::atomic<double> stepIssuedMs{0.0};
    std::atomic<int> stepDirection{0};
    std::atomic<int> queuedStep{0};
    // What was last handed to mpv for the picture. A slider drag sends one value
    // per pixel moved, and every one of those used to re-send all sixteen
    // properties including the whole filter chain - which mpv answers by
    // rebuilding the chain. Only what changed goes out now, and the chain only
    // when the set of filters itself changed.
    std::string appliedTone;
    std::string appliedEq[5];
    std::string appliedChain;
    bool pictureApplied = false;
    int picturePropertySets = 0;
    // What the graphics driver said about the shader list, and how many times.
    std::atomic<int> shaderErrors{0};
    mutable std::mutex shaderErrorMutex;
    std::string lastShaderError;

    std::atomic<uint64_t> stepReply{0};
    std::atomic<uint64_t> subReply{0};
    std::vector<std::string> subtitleArgs;
    std::vector<std::string> subtitleVisArgs;
    // The argument array is kept alive until the next step replaces it: mpv
    // copies the strings it is handed, and this makes that irrelevant either way.
    std::vector<std::string> stepArgs;

    // Every read below goes through a pointer that is null when libmpv never
    // loaded: calling it is a jump to address 0, which is exactly how the app
    // died on a machine without mpv-2.dll. Nothing here may run unless the
    // handle and the library are both there.
    bool ready() const { return mpv != nullptr && MpvLibrary::instance().loaded(); }

    bool getDouble(const char* name, double& out) const {
        if (!ready()) return false;
        return MpvLibrary::instance().getProperty(mpv, name, MPV_FORMAT_DOUBLE, &out) >= 0;
    }
    bool getFlag(const char* name, bool& out) const {
        if (!ready()) return false;
        int flag = 0;
        if (MpvLibrary::instance().getProperty(mpv, name, MPV_FORMAT_FLAG, &flag) < 0) return false;
        out = flag != 0;
        return true;
    }
    bool getInt64(const char* name, int64_t& out) const {
        if (!ready()) return false;
        return MpvLibrary::instance().getProperty(mpv, name, MPV_FORMAT_INT64, &out) >= 0;
    }
    std::string getString(const char* name) const {
        if (!ready()) return {};
        char* value = MpvLibrary::instance().getPropertyString(mpv, name);
        if (!value) return {};
        std::string out(value);
        MpvLibrary::instance().free(value);
        return out;
    }

    bool command(const std::vector<std::string>& args) {
        if (mpv == nullptr || args.empty()) return false;
        std::vector<const char*> raw;
        raw.reserve(args.size() + 1);
        for (const auto& arg : args) raw.push_back(arg.c_str());
        raw.push_back(nullptr);
        const int rc = MpvLibrary::instance().command(mpv, raw.data());
        if (rc < 0) {
            logWarn("mpv", "command failed: " + args.front() + " (" +
                               MpvLibrary::instance().errorString(rc) + ")");
            return false;
        }
        return true;
    }

    // Asynchronous command: returns without waiting for mpv to run it. The UI
    // thread must never block inside mpv, because mpv can be waiting on the
    // thread that draws the frame it is about to show.
    bool commandAsync(const std::vector<std::string>& args, uint64_t replyUserdata) {
        auto& lib = MpvLibrary::instance();
        if (mpv == nullptr || args.empty() || lib.commandAsync == nullptr) return false;
        std::vector<const char*> raw;
        raw.reserve(args.size() + 1);
        for (const auto& arg : args) raw.push_back(arg.c_str());
        raw.push_back(nullptr);
        const int rc = lib.commandAsync(mpv, replyUserdata, raw.data());
        if (rc < 0) {
            logWarn("mpv", "async command failed: " + args.front() + " (" + lib.errorString(rc) + ")");
            return false;
        }
        return true;
    }

    void settleStep() {
        stepPending.store(false);
        stepDirection.store(0);
        refresh(true);
    }

    // frame-back-step is not always available: it needs the frame in the demuxer
    // cache, and on a short cache mpv refuses. One frame back by an exact seek is
    // the same thing measured in time, and it is what a player without the
    // command would have to do anyway.
    void fallbackBackStep() {
        const double fps = stepFps.load() > 0.5 ? stepFps.load() : 24.0;
        const double target = std::max(0.0, stepFromPos.load() - 1.0 / fps);
        char buffer[32];
        std::snprintf(buffer, sizeof buffer, "%.3f", target);
        logWarn("mpv", std::string("frame-back-step was refused; stepping back one frame with an exact seek to ") +
                            buffer);
        command({"seek", buffer, "absolute+exact"});
        settleStep();
    }

    // Used only when this libmpv has no mpv_command_async: the step runs here, on
    // the mpv thread, so the thread that draws the window still never blocks.
    void runQueuedStep() {
        const int direction = queuedStep.exchange(0);
        if (direction == 0) return;
        if (!command({direction < 0 ? "frame-back-step" : "frame-step"})) {
            if (direction < 0) fallbackBackStep();
            else settleStep();
            return;
        }
        settleStep();
    }

    void handleCommandReply(const mpv_event* event) {
        if (!event) return;
        if (event->reply_userdata >= kSubReplyBase) {
            if (event->reply_userdata != subReply.load()) return;
            // The subtitle is in mpv now, so the track list changed. Read it here,
            // on the mpv thread: the caller never waits for it.
            if (event->error < 0) {
                logWarn("mpv", "mpv refused the subtitle: " +
                                   std::string(MpvLibrary::instance().errorString ? MpvLibrary::instance().errorString(event->error) : "unknown"));
            } else {
                readTracks();
            }
            return;
        }
        if (event->reply_userdata < kStepReplyBase) return;
        if (event->reply_userdata != stepReply.load()) return;
        if (event->error < 0) {
            const char* why = MpvLibrary::instance().errorString ? MpvLibrary::instance().errorString(event->error)
                                                                 : "unknown";
            logWarn("mpv", std::string("frame step refused: ") + (why ? why : "unknown"));
            if (stepDirection.load() < 0) {
                fallbackBackStep();
                return;
            }
        }
        settleStep();
    }

    bool setString(const char* name, const std::string& value) {
        if (mpv == nullptr) return false;
        const int rc = MpvLibrary::instance().setPropertyString(mpv, name, value.c_str());
        if (rc < 0) {
            logDebug("mpv", std::string("set ") + name + " failed: " + MpvLibrary::instance().errorString(rc));
            return false;
        }
        return true;
    }

    std::string videoState() const {
        auto field = [this](const char* name) {
            const std::string value = getString(name);
            return value.empty() ? std::string("(unset)") : value;
        };
        std::string out = "video state: mpv=" + field("mpv-version");
        out += " vo=" + field("vo");
        out += " current-vo=" + field("current-vo");
        out += " vo-configured=" + field("vo-configured");
        out += " gpu-api=" + field("gpu-api");
        out += " hwdec=" + field("hwdec");
        out += " hwdec-current=" + field("hwdec-current");
        out += " video-format=" + field("video-format");
        out += " video-codec=" + field("video-codec");
        int64_t width = 0;
        int64_t height = 0;
        if (getInt64("width", width)) out += " width=" + std::to_string(width);
        if (getInt64("height", height)) out += " height=" + std::to_string(height);
        out += std::string(" render-api=") + (MpvLibrary::instance().hasRenderApi() ? "yes" : "no");
        return out;
    }

    void readTracks() {
        if (!ready()) return;
        std::vector<TrackInfo> parsed;
        mpv_node node{};
        if (MpvLibrary::instance().getProperty(mpv, "track-list", MPV_FORMAT_NODE, &node) >= 0) {
            if (node.format == MPV_FORMAT_NODE_ARRAY && node.u.list) {
                for (int i = 0; i < node.u.list->num; ++i) {
                    const mpv_node& item = node.u.list->values[i];
                    TrackInfo track;
                    if (const mpv_node* id = mapValue(item, "id")) track.id = static_cast<int>(nodeToDouble(*id, -1));
                    if (const mpv_node* type = mapValue(item, "type")) {
                        const std::string kind = nodeToString(*type);
                        track.type = kind == "video" ? TrackType::Video
                                     : kind == "audio" ? TrackType::Audio
                                     : kind == "sub"   ? TrackType::Subtitle
                                                       : TrackType::Unknown;
                    }
                    if (const mpv_node* title = mapValue(item, "title")) track.title = nodeToString(*title);
                    if (const mpv_node* lang = mapValue(item, "lang")) track.lang = nodeToString(*lang);
                    if (const mpv_node* codec = mapValue(item, "codec")) track.codec = nodeToString(*codec);
                    if (const mpv_node* channels = mapValue(item, "demux-channel-count")) {
                        track.channels = static_cast<int>(nodeToDouble(*channels, 0));
                    }
                    if (const mpv_node* selected = mapValue(item, "selected")) {
                        track.selected = nodeToString(*selected) == "yes" || nodeToDouble(*selected, 0) > 0;
                    }
                    if (const mpv_node* external = mapValue(item, "external")) {
                        track.external = nodeToString(*external) == "yes" || nodeToDouble(*external, 0) > 0;
                    }
                    if (const mpv_node* externalPath = mapValue(item, "external-filename")) {
                        track.externalPath = nodeToString(*externalPath);
                    }
                    if (const mpv_node* def = mapValue(item, "default")) {
                        track.isDefault = nodeToString(*def) == "yes" || nodeToDouble(*def, 0) > 0;
                    }
                    if (const mpv_node* forced = mapValue(item, "forced")) {
                        track.forced = nodeToString(*forced) == "yes" || nodeToDouble(*forced, 0) > 0;
                    }
                    if (track.type != TrackType::Unknown) parsed.push_back(track);
                }
            }
            if (MpvLibrary::instance().freeNodeContents) MpvLibrary::instance().freeNodeContents(&node);
        }
        {
            std::lock_guard<std::mutex> lock(mutex);
            tracks = parsed;
        }
        if (observer) observer->onTracksChanged(parsed);
    }

    void readChapters() {
        if (!ready()) return;
        std::vector<Chapter> parsed;
        mpv_node node{};
        if (MpvLibrary::instance().getProperty(mpv, "chapter-list", MPV_FORMAT_NODE, &node) >= 0) {
            if (node.format == MPV_FORMAT_NODE_ARRAY && node.u.list) {
                for (int i = 0; i < node.u.list->num; ++i) {
                    const mpv_node& item = node.u.list->values[i];
                    Chapter chapter;
                    if (const mpv_node* title = mapValue(item, "title")) chapter.title = nodeToString(*title);
                    if (const mpv_node* time = mapValue(item, "time")) chapter.startSec = nodeToDouble(*time);
                    parsed.push_back(chapter);
                }
            }
            if (MpvLibrary::instance().freeNodeContents) MpvLibrary::instance().freeNodeContents(&node);
        }
        std::lock_guard<std::mutex> lock(mutex);
        chapters = parsed;
    }

    void refresh(bool forceEmit) {
        PlayerSnapshot next;
        double value = 0.0;
        if (getDouble("time-pos", value)) next.positionSec = value;
        if (getDouble("duration", value)) next.durationSec = value;
        if (getDouble("demuxer-cache-time", value)) next.cachedSec = std::max(0.0, value - next.positionSec);
        if (getDouble("volume", value)) next.volume = value / 100.0;
        if (getDouble("speed", value)) next.speed = value;
        if (getDouble("estimated-vf-fps", value)) next.fps = value;
        bool flag = false;
        if (getFlag("pause", flag)) next.paused = flag;
        if (getFlag("mute", flag)) next.muted = flag;
        if (getFlag("seeking", flag)) next.seeking = flag;
        if (getFlag("eof-reached", flag)) next.eof = flag;
        int64_t drops = 0;
        if (getInt64("frame-drop-count", drops)) next.droppedFrames = static_cast<int>(drops);
        if (getInt64("decoder-frame-drop-count", drops)) next.decoderFrameDrops = drops;
        next.hwdecActive = getString("hwdec-current");
        next.hwdecRequested = getString("hwdec");
        next.videoFormat = getString("video-format");
        next.audioFormat = getString("audio-codec-name");
        next.mediaTitle = getString("media-title");
        next.path = getString("path");

        mpv_node params{};
        if (MpvLibrary::instance().getProperty(mpv, "video-params", MPV_FORMAT_NODE, &params) >= 0) {
            if (params.format == MPV_FORMAT_NODE_MAP) {
                if (const mpv_node* w = mapValue(params, "w")) next.width = static_cast<int>(nodeToDouble(*w));
                if (const mpv_node* h = mapValue(params, "h")) next.height = static_cast<int>(nodeToDouble(*h));
                if (const mpv_node* pixfmt = mapValue(params, "pixelformat")) next.videoFormat = nodeToString(*pixfmt);
            }
            if (MpvLibrary::instance().freeNodeContents) MpvLibrary::instance().freeNodeContents(&params);
        }

        if (!lastError.empty()) {
            next.state = PlaybackState::Failed;
            next.error = lastError;
        } else if (next.eof) {
            next.state = PlaybackState::Ended;
        } else if (opening) {
            next.state = PlaybackState::Opening;
        } else if (next.seeking || (next.cachedSec < 0.5 && next.durationSec > 0.0 && !next.paused && fileLoaded &&
                                    next.positionSec < 0.5)) {
            next.state = PlaybackState::Buffering;
        } else if (!fileLoaded) {
            next.state = PlaybackState::Idle;
        } else if (next.paused) {
            next.state = PlaybackState::Paused;
        } else {
            next.state = PlaybackState::Playing;
        }

        // A step is settled as soon as the playhead moves, or once it should have:
        // a button left disabled because mpv said nothing is worse than the
        // double tap this prevents.
        bool stepSettled = false;
        if (stepPending.load()) {
            const bool moved = std::fabs(next.positionSec - stepFromPos.load()) > 0.001;
            const bool late = nowMs() - stepIssuedMs.load() > kStepDeadlineMs;
            if (moved || late) {
                stepPending.store(false);
                stepDirection.store(0);
                stepSettled = true;
            }
        }

        bool changed = false;
        {
            std::lock_guard<std::mutex> lock(mutex);
            const PlayerSnapshot previous = snapshot;
            snapshot = next;
            changed = previous.state != next.state || previous.path != next.path ||
                      std::fabs(previous.positionSec - next.positionSec) > 0.05 ||
                      std::fabs(previous.durationSec - next.durationSec) > 0.05 || previous.paused != next.paused ||
                      previous.volume != next.volume || previous.muted != next.muted || previous.speed != next.speed ||
                      previous.hwdecActive != next.hwdecActive || previous.error != next.error;
        }
        if ((changed || forceEmit || stepSettled) && observer) observer->onSnapshot(next);
    }

    void handleEndFile(const mpv_event_end_file* end) {
        fileLoaded = false;
        opening = false;
        stepPending.store(false);
        EndReason reason = EndReason::Eof;
        if (end) {
            if (end->reason == MPV_END_FILE_REASON_ERROR) {
                reason = EndReason::Error;
                const char* message = MpvLibrary::instance().errorString(end->error);
                EngineError error;
                error.code = end->error;
                error.message = message ? message : "playback error";
                error.detail = snapshot.path;
                error.fatal = false;
                lastError = error.message;
                if (observer) observer->onError(error);
            } else if (end->reason == MPV_END_FILE_REASON_STOP || end->reason == MPV_END_FILE_REASON_QUIT) {
                reason = EndReason::Stopped;
            }
        }
        refresh(true);
        if (observer) observer->onEnded(reason);
    }

    void handleLogMessage(const mpv_event_log_message* message) {
        if (!message || !message->text) return;
        const std::string level = message->level ? message->level : "";
        const std::string text = str::trim(message->text);
        if (text.empty()) return;
        // Everything mpv says about the video chain has to reach the log file:
        // a black picture with working audio is only diagnosable from mpv's own
        // lines, and the person reading the log cannot turn verbosity on.
        if (level == "error" || level == "fatal") logError("mpv", text);
        else if (level == "warn") logWarn("mpv", text);
        else logInfo("mpv", text);
        // Only a complaint about a shader that would not build counts. mpv also
        // warns "Disabling HDR peak computation (... compute shaders=0 ...)" on
        // every file, which is not a failure and used to be read as one.
        const bool shaderFailure =
            (level == "error" || level == "fatal" || level == "warn") &&
            (text.find("[user shader]") != std::string::npos ||
             text.find("Failed to load shader") != std::string::npos ||
             text.find("Failed to compile shader") != std::string::npos ||
             text.find("Error parsing shader") != std::string::npos ||
             text.find("shader compilation") != std::string::npos ||
             text.find("GLSL") != std::string::npos);
        if (shaderFailure) {
            ++shaderErrors;
            std::lock_guard<std::mutex> lock(shaderErrorMutex);
            lastShaderError = text;
        }
        if (observer) observer->onLog(text);

        const HwDecAction action = HwDecPolicy::decideOnError(hwdec, text);
        if (action == HwDecAction::RetryAutoSafe) {
            ++hwdec.failures;
            logWarn("mpv", "hardware decoder failed, retrying with auto-safe");
            setString("hwdec", "auto-safe");
            hwdec.requested = HwDecMode::AutoSafe;
        } else if (action == HwDecAction::FallbackToSoftware && !softwareFallbackApplied) {
            softwareFallbackApplied = true;
            logWarn("mpv", "hardware decoding unavailable, continuing with software decoding");
            setString("hwdec", "no");
            EngineError error;
            error.message = "Hardware decoding unavailable - playing with software decoding";
            error.detail = text;
            error.fatal = false;
            error.notice = true;
            if (observer) observer->onError(error);
        }
    }

    void onFileLoaded() {
        fileLoaded = true;
        opening = false;
        lastError.clear();
        softwareFallbackApplied = false;
        if (pendingStart > 0.5) {
            char buffer[32];
            std::snprintf(buffer, sizeof buffer, "%.3f", pendingStart);
            command({"seek", buffer, "absolute+exact"});
        }
        pendingStart = 0.0;
        readTracks();
        readChapters();
        logInfo("video", videoState());

        // Verify what the hardware decoder actually produced.
        hwdec.active = getString("hwdec-current");
        hwdec.hardwareAttempted = config.hwdec != HwDecMode::Off;
        const HwDecAction action = HwDecPolicy::decide(hwdec);
        if (action == HwDecAction::RetryAutoSafe) {
            ++hwdec.failures;
            setString("hwdec", "auto-safe");
        } else if (action == HwDecAction::FallbackToSoftware) {
            softwareFallbackApplied = true;
            setString("hwdec", "no");
            logWarn("mpv", "decoder reported software decoding; keeping it (no crash, no retry loop)");
        }
        refresh(true);
    }

    void eventLoop() {
        auto& lib = MpvLibrary::instance();
        while (running.load()) {
            mpv_event* event = static_cast<mpv_event*>(lib.waitEvent(mpv, 0.05));
            if (!running.load()) break;
            if (!event) {
                runQueuedStep();
                continue;
            }
            switch (event->event_id) {
                case MPV_EVENT_NONE:
                    refresh(false);
                    break;
                case MPV_EVENT_PROPERTY_CHANGE:
                    refresh(true);
                    break;
                case MPV_EVENT_FILE_LOADED:
                    logInfo("mpv", "event: file loaded");
                    onFileLoaded();
                    break;
                case MPV_EVENT_END_FILE: {
                    const auto* end = static_cast<mpv_event_end_file*>(event->data);
                    logInfo("mpv", "event: end-file reason=" + std::to_string(end ? end->reason : -1) +
                                       " error=" + std::to_string(end ? end->error : 0));
                    handleEndFile(end);
                    break;
                }
                case MPV_EVENT_PLAYBACK_RESTART:
                    logInfo("mpv", "event: playback restart");
                    // A step that was waiting for the picture to settle has now
                    // had its answer: the button can come back.
                    if (stepPending.load()) settleStep();
                    break;
                case MPV_EVENT_COMMAND_REPLY:
                    handleCommandReply(event);
                    break;
                case MPV_EVENT_LOG_MESSAGE:
                    handleLogMessage(static_cast<mpv_event_log_message*>(event->data));
                    break;
                case MPV_EVENT_SHUTDOWN:
                    running.store(false);
                    break;
                default:
                    break;
            }
        }
    }

    void observe(const char* name, mpv_format format, uint64_t id) {
        if (!ready()) return;
        MpvLibrary::instance().observeProperty(mpv, id, name, format);
    }
};

MpvEngine::MpvEngine() : impl_(std::make_unique<Impl>()) {}

MpvEngine::~MpvEngine() { shutdown(); }

bool MpvEngine::isAvailable() const { return MpvLibrary::instance().loaded(); }

std::string MpvEngine::backendName() const {
    const auto& lib = MpvLibrary::instance();
    return lib.loaded() ? "libmpv " + lib.version() : std::string("libmpv (not loaded)");
}

std::string MpvEngine::describeVideoState() const { return impl_->videoState(); }

void* MpvEngine::nativeHandle() const { return impl_ ? impl_->mpv : nullptr; }

void MpvEngine::setObserver(Observer* observer) { impl_->observer = observer; }

bool MpvEngine::initialize(const EngineConfig& config, std::string& error) {
    if (impl_->initialized.load()) return true;
    auto& lib = MpvLibrary::instance();
    if (!lib.load()) {
        error = lib.error();
        return false;
    }

    impl_->config = config;
    impl_->mpv = lib.create();
    if (!impl_->mpv) {
        error = "mpv_create failed";
        return false;
    }

    lib.setOptionString(impl_->mpv, "vo", config.videoOutput.c_str());
    if (config.videoOutput == "null") {
        // No display and no audio device on a CI runner: decode both streams and
        // throw them away, the clock still runs.
        lib.setOptionString(impl_->mpv, "ao", "null");
        lib.setOptionString(impl_->mpv, "audio-display", "no");
    }
    lib.setOptionString(impl_->mpv, "idle", "yes");
    lib.setOptionString(impl_->mpv, "keep-open", "yes");
    lib.setOptionString(impl_->mpv, "osc", "no");
    lib.setOptionString(impl_->mpv, "input-default-bindings", "no");
    lib.setOptionString(impl_->mpv, "input-vo-keyboard", "no");
    lib.setOptionString(impl_->mpv, "sub-auto", "no");          // sidecars are managed by the app
    lib.setOptionString(impl_->mpv, "audio-file-auto", "fuzzy");
    // The drift proof needs a clock the player will not hand over as a property.
    // mpv writes its own status line - which carries the audio/video difference -
    // into this log when it is asked to, so the proof asks for the log instead.
    // Off unless the environment asks for it: a verbose mpv log is not something
    // to leave running on a user's machine.
    if (const char* mpvLog = std::getenv("MSS_MPV_LOG"); mpvLog != nullptr && *mpvLog != '\0') {
        lib.setOptionString(impl_->mpv, "log-file", mpvLog);
        lib.setOptionString(impl_->mpv, "msg-level", "all=v");
    }
    lib.setOptionString(impl_->mpv, "screenshot-format", "png");
    lib.setOptionString(impl_->mpv, "screenshot-sw", "no");
    lib.setOptionString(impl_->mpv, "hwdec", HwDecPolicy::mpvValue(config.hwdec).c_str());
    lib.setOptionString(impl_->mpv, "cache", "yes");
    const std::string maxBytes = std::to_string(config.demuxerMaxBytes);
    const std::string backBytes = std::to_string(config.demuxerMaxBackBytes);
    lib.setOptionString(impl_->mpv, "demuxer-max-bytes", maxBytes.c_str());
    lib.setOptionString(impl_->mpv, "demuxer-max-back-bytes", backBytes.c_str());
    lib.setOptionString(impl_->mpv, "demuxer-readahead-secs", "30");
    lib.setOptionString(impl_->mpv, "vd-lavc-dr", config.videoOutput == "null" ? "no" : "yes");
    lib.setOptionString(impl_->mpv, "gpu-api", "auto");
    lib.setOptionString(impl_->mpv, "osd-level", "0");
    lib.setOptionString(impl_->mpv, "audio-normalize-downmix", "yes");
    // 100% is unity gain; the slider may go to 150%, and mpv must not clamp it back.
    lib.setOptionString(impl_->mpv, "volume-max", "150");
    if (!config.audioDevice.empty()) lib.setOptionString(impl_->mpv, "audio-device", config.audioDevice.c_str());
    if (!config.audioNormalize) lib.setOptionString(impl_->mpv, "af", "");

    const int rc = lib.initialize(impl_->mpv);
    if (rc < 0) {
        error = std::string("mpv_initialize failed: ") + lib.errorString(rc);
        lib.terminateDestroy(impl_->mpv);
        impl_->mpv = nullptr;
        return false;
    }

    lib.requestLogMessages(impl_->mpv, config.logLevel.empty() ? "info" : config.logLevel.c_str());

    uint64_t id = 1;
    impl_->observe("time-pos", MPV_FORMAT_DOUBLE, id++);
    impl_->observe("duration", MPV_FORMAT_DOUBLE, id++);
    impl_->observe("pause", MPV_FORMAT_FLAG, id++);
    impl_->observe("volume", MPV_FORMAT_DOUBLE, id++);
    impl_->observe("mute", MPV_FORMAT_FLAG, id++);
    impl_->observe("speed", MPV_FORMAT_DOUBLE, id++);
    impl_->observe("hwdec-current", MPV_FORMAT_STRING, id++);
    impl_->observe("eof-reached", MPV_FORMAT_FLAG, id++);
    impl_->observe("seeking", MPV_FORMAT_FLAG, id++);
    impl_->observe("demuxer-cache-time", MPV_FORMAT_DOUBLE, id++);
    impl_->observe("video-params", MPV_FORMAT_NODE, id++);
    impl_->observe("track-list", MPV_FORMAT_NODE, id++);
    impl_->observe("chapter-list", MPV_FORMAT_NODE, id++);
    impl_->observe("media-title", MPV_FORMAT_STRING, id++);
    impl_->observe("path", MPV_FORMAT_STRING, id++);
    impl_->observe("frame-drop-count", MPV_FORMAT_INT64, id++);
    impl_->observe("decoder-frame-drop-count", MPV_FORMAT_INT64, id++);
    impl_->observe("estimated-vf-fps", MPV_FORMAT_DOUBLE, id);

    impl_->hwdec.requested = config.hwdec;
    impl_->hwdec.allowSoftwareFallback = true;
    impl_->running.store(true);
    impl_->thread = std::thread([this] { impl_->eventLoop(); });
    impl_->initialized.store(true);
    logInfo("mpv", "engine initialized (" + backendName() + ")");
    return true;
}

void MpvEngine::shutdown() {
    if (!impl_ || !impl_->initialized.load()) return;
    impl_->running.store(false);
    if (impl_->thread.joinable()) impl_->thread.join();
    auto& lib = MpvLibrary::instance();
    if (impl_->mpv) {
        lib.terminateDestroy(impl_->mpv);
        impl_->mpv = nullptr;
    }
    impl_->initialized.store(false);
    impl_->fileLoaded = false;
}

bool MpvEngine::open(const std::string& path, double startPositionSec, std::string& error) {
    if (!impl_->initialized.load() || !impl_->mpv) {
        error = "engine not initialized";
        return false;
    }
    if (!fs::isRegularFile(path)) {
        error = "file not found: " + path;
        return false;
    }
    impl_->pendingStart = std::max(0.0, startPositionSec);
    impl_->lastError.clear();
    impl_->opening = true;
    impl_->fileLoaded = false;
    impl_->stepPending.store(false);
    // A new file gets the whole picture again, whatever the last one ended with.
    impl_->pictureApplied = false;
    if (!impl_->command({"loadfile", path, "replace"})) {
        error = "mpv rejected the file";
        impl_->opening = false;
        return false;
    }
    return true;
}

void MpvEngine::play() { impl_->setString("pause", "no"); }
void MpvEngine::pause() { impl_->setString("pause", "yes"); }

void MpvEngine::togglePause() {
    bool paused = true;
    if (impl_->getFlag("pause", paused)) impl_->setString("pause", paused ? "no" : "yes");
    else impl_->setString("pause", "no");
}

void MpvEngine::stop() {
    impl_->fileLoaded = false;
    impl_->stepPending.store(false);
    impl_->command({"stop"});
}

void MpvEngine::seekTo(double seconds) {
    char buffer[32];
    std::snprintf(buffer, sizeof buffer, "%.3f", std::max(0.0, seconds));
    impl_->command({"seek", buffer, "absolute+exact"});
}

void MpvEngine::seekBy(double deltaSeconds) {
    char buffer[32];
    std::snprintf(buffer, sizeof buffer, "%.3f", deltaSeconds);
    impl_->command({"seek", buffer, "relative+exact"});
}

// mpv has two commands, not one with a sign: frame-step goes forward and
// frame-back-step goes back. This sent frame-step for both directions, so
// "previous frame" moved forward - a control that did the opposite of what it
// said, hidden behind a key he never presses.
//
// The second fault was worse: it froze the player. frame-back-step is a precise
// backward seek, mpv does not guarantee it while the picture is running, and it
// was asked for synchronously from the thread that draws the window, so mpv
// could end up waiting for that thread while the thread waited for mpv. Three
// taps in a row then stacked three of those seeks on one frame. Now: pause
// first, ask asynchronously, one step at a time, and let the button stay
// disabled until the step has landed.
void MpvEngine::stepFrame(int direction) {
    if (!impl_->ready() || direction == 0) return;
    const PlayerSnapshot snap = snapshot();
    // Nothing to step through: no file, no length, no path. A tap here used to
    // reach mpv anyway and ask it to step a frame of nothing.
    if (!impl_->fileLoaded || snap.durationSec <= 0.0 || snap.path.empty()) {
        logDebug("mpv", "frame step ignored: nothing is loaded to step through");
        return;
    }
    if (impl_->stepPending.load()) {
        logDebug("mpv", "frame step ignored: the previous step has not landed yet");
        return;
    }

    impl_->stepDirection.store(direction);
    impl_->stepFromPos.store(snap.positionSec);
    impl_->stepFps.store(snap.fps);
    impl_->stepIssuedMs.store(nowMs());
    impl_->stepPending.store(true);

    // Pause before stepping back. frame-step pauses on its own; frame-back-step
    // needs a still picture to seek in, and asking for it mid-playback is how
    // the player locked up.
    if (direction < 0 && !snap.paused) impl_->setString("pause", "yes");

    impl_->stepArgs = {direction < 0 ? "frame-back-step" : "frame-step"};
    const uint64_t reply = kStepReplyBase + static_cast<uint64_t>(nowMs());
    impl_->stepReply.store(reply);
    if (impl_->commandAsync(impl_->stepArgs, reply)) return;
    // No mpv_command_async in this libmpv: the mpv thread runs it instead, so the
    // UI thread still never blocks.
    impl_->queuedStep.store(direction);
}

bool MpvEngine::frameStepPending() const { return impl_->stepPending.load(); }

void MpvEngine::setVolume(double volume) {
    char buffer[32];
    std::snprintf(buffer, sizeof buffer, "%.2f", clampVolume(volume) * 100.0);
    impl_->setString("volume", buffer);
}

void MpvEngine::setMuted(bool muted) { impl_->setString("mute", muted ? "yes" : "no"); }

void MpvEngine::setSpeed(double speed) {
    char buffer[32];
    std::snprintf(buffer, sizeof buffer, "%.3f", std::min(4.0, std::max(0.1, speed)));
    impl_->setString("speed", buffer);
}

void MpvEngine::setAudioTrack(int trackId) {
    impl_->setString("aid", trackId > 0 ? std::to_string(trackId) : std::string("no"));
}

void MpvEngine::setSubtitleTrack(int trackId) {
    impl_->setString("sid", trackId > 0 ? std::to_string(trackId) : std::string("no"));
}

bool MpvEngine::addSubtitleFile(const std::string& path, const std::string& language, int& trackId,
                                std::string& error) {
    if (!fs::isRegularFile(path)) {
        error = "subtitle file not found";
        return false;
    }
    std::vector<std::string> args{"sub-add", path, "select"};
    if (!language.empty()) args.push_back(language);
    // Never synchronously from this thread: sub-add reconfigures the video output,
    // and the video output runs on this thread, so the two wait for each other and
    // the app hangs. That is what happened to a file with a sidecar beside it.
    impl_->subtitleArgs = args;
    const uint64_t reply = kSubReplyBase + static_cast<uint64_t>(nowMs());
    impl_->subReply.store(reply);
    if (!impl_->commandAsync(impl_->subtitleArgs, reply)) {
        if (!impl_->command(args)) {
            error = "mpv could not load the subtitle";
            return false;
        }
    }
    // mpv draws subtitles itself, and the player draws them too, from the cues it
    // parsed - so every subtitle appeared twice on screen, in two different
    // styles. Ours is the one that knows where the picture is and what style the
    // user chose, so mpv's is switched off; a screenshot that asks for subtitles
    // switches it back on for the length of the capture.
    //
    // Asynchronously, like the add: switching subtitle visibility makes the video
    // output reconfigure, and doing that from the drawing thread while a subtitle
    // is being added is what still hung the app after the add itself was fixed.
    impl_->subtitleVisArgs = {"set", "sub-visibility", "no"};
    if (!impl_->commandAsync(impl_->subtitleVisArgs, 0)) impl_->setString("sub-visibility", "no");
    // With the asynchronous path the track id is not known yet; it is read on the
    // mpv thread when the command comes back, and the panel updates from there.
    if (MpvLibrary::instance().commandAsync != nullptr) {
        trackId = -1;
        return true;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(60));
    for (const auto& track : tracks()) {
        if (track.type == TrackType::Subtitle && track.selected) {
            trackId = track.id;
            return true;
        }
    }
    trackId = -1;
    return true;
}

void MpvEngine::removeSubtitle(int trackId) {
    impl_->command({"sub-remove", std::to_string(trackId)});
}

void MpvEngine::setSubtitleDelay(double seconds) {
    char buffer[32];
    std::snprintf(buffer, sizeof buffer, "%.3f", seconds);
    impl_->setString("sub-delay", buffer);
}

void MpvEngine::setSecondarySubtitle(int trackId) {
    if (trackId <= 0) {
        impl_->setString("secondary-sub-visibility", "no");
        return;
    }
    impl_->setString("secondary-sid", std::to_string(trackId));
    impl_->setString("secondary-sub-visibility", "yes");
}

namespace {
}  // namespace

void MpvEngine::setPicture(const PictureSettings& picture) {
    logDebug("mpv", "setPicture begin");
    auto format = [](double value) {
        char buffer[32];
        std::snprintf(buffer, sizeof buffer, "%.3f", value);
        return std::string(buffer);
    };
    // One property write, counted, so a proof can say what a drag costs in mpv
    // calls rather than in a stopwatch on a machine that is not his.
    const auto send = [this](const char* name, const std::string& value) {
        ++impl_->picturePropertySets;
        impl_->setString(name, value);
    };

    const std::string tone = picture.toneMapping.empty() ? std::string("auto") : picture.toneMapping;
    if (!impl_->pictureApplied || tone != impl_->appliedTone) {
        send("tone-mapping", tone);
        send("hdr-compute-peak", "yes");
        impl_->appliedTone = tone;
    }
    const std::string eq[5] = {format(picture.brightness.enabled ? picture.brightness.value : 0.0),
                               format(picture.contrast.enabled ? picture.contrast.value : 0.0),
                               format(picture.saturation.enabled ? picture.saturation.value : 0.0),
                               format(picture.gamma.enabled ? picture.gamma.value : 0.0),
                               format(picture.hue.enabled ? picture.hue.value : 0.0)};
    const char* eqNames[5] = {"brightness", "contrast", "saturation", "gamma", "hue"};
    for (int i = 0; i < 5; ++i) {
        if (impl_->pictureApplied && eq[i] == impl_->appliedEq[i]) continue;
        send(eqNames[i], eq[i]);
        impl_->appliedEq[i] = eq[i];
    }

    std::vector<std::string> filters;
    if (picture.sharpen.enabled && picture.sharpen.value > 0.0) {
        filters.push_back("unsharp=5:5:" + format(picture.sharpen.value / 50.0));
    }
    if (picture.edge.enabled && picture.edge.value > 0.0) {
        filters.push_back("unsharp=3:3:" + format(picture.edge.value / 40.0));
    }
    if (picture.denoise.enabled && picture.denoise.value > 0.0) {
        const std::string strength = format(picture.denoise.value / 25.0);
        filters.push_back("hqdn3d=" + strength + ":" + strength + ":" + strength + ":" + strength);
    }
    if (picture.deband.enabled && picture.deband.value > 0.0) {
        filters.push_back("gradfun=strength=" + format(1.0 + picture.deband.value / 25.0));
    }
    // unsharp, hqdn3d and gradfun are libavfilter filters. mpv's own vf list
    // knows none of them, so "unsharp=..." is rejected - quietly, at warn level -
    // and the picture never changed. libavfilter filters have to go in through
    // the lavfi wrapper, as one graph.
    std::string chain;
    if (!filters.empty()) {
        std::string graph;
        for (const auto& filter : filters) {
            if (!graph.empty()) graph.push_back(',');
            graph += filter;
        }
        chain = "lavfi=[" + graph + "]";
    }
    const bool chainChanged = !impl_->pictureApplied || chain != impl_->appliedChain;
    if (chainChanged) {
        send("vf", chain);
        impl_->appliedChain = chain;
        // Read it back: a filter that was refused and a filter that is running look
        // the same on screen, and this is the only way to tell them apart in a log.
        const std::string applied = impl_->getString("vf");
        // mpv rewrites the value into its own node form, so comparing the strings
        // reports a refusal for a filter that was accepted. What matters is whether
        // the filter names survived into what mpv kept.
        bool refused = false;
        for (const auto& filter : filters) {
            const std::string name = filter.substr(0, filter.find('='));
            if (applied.find(name) == std::string::npos) refused = true;
        }
        logInfo("picture", "vf requested '" + chain + "' applied '" + applied + "'" +
                               (refused ? " (mpv kept its own list: a filter was refused)" : ""));

        // A 360p source shown on a 1080p screen is mostly the scaler's work, and the
        // default bilinear-ish path is the cheapest one. When the enhancement is on,
        // ask for a proper scaler; mpv applies these when the next file opens.
        if (!filters.empty()) {
            // ewa_lanczossharp is mpv's own sharpest scaler: a real step up from plain
            // lanczos, no files beside the exe, and it cannot invent detail that is
            // not in the frame. Read back what mpv kept - a scaler name this build
            // does not know would be refused and the picture would look untouched,
            // which is the exact failure this feature started as.
            send("scale", "ewa_lanczossharp");
            send("cscale", "lanczos");
            send("dscale", "mitchell");
            send("correct-downscaling", "yes");
            send("linear-downscaling", "yes");
            send("scale-antiring", "0.7");
            const std::string scaleBack = impl_->getString("scale");
            logInfo("picture", "scaler requested 'ewa_lanczossharp' applied '" +
                                   (scaleBack.empty() ? std::string("(no read-back)") : scaleBack) + "'");
        }
        logInfo("picture", "eq brightness " + eq[0] + " contrast " + eq[1] + " saturation " + eq[2] + " gamma " +
                               eq[3]);
    }
    impl_->pictureApplied = true;
    logDebug("mpv", "setPicture end");
}

int MpvEngine::picturePropertySetCount() const { return impl_->picturePropertySets; }

int MpvEngine::shaderErrorCount() const { return impl_->shaderErrors.load(); }

std::string MpvEngine::lastShaderError() const {
    std::lock_guard<std::mutex> lock(impl_->shaderErrorMutex);
    return impl_->lastShaderError;
}

void MpvEngine::setAudioSettings(const AudioSettings& audio) {
    logDebug("mpv", "setAudioSettings begin");
    // Passthrough is decided per file by mpv, so the option is set before the
    // file is opened and left in place for the next one.
    if (audio.passthrough) {
        impl_->setString("audio-spdif", "ac3,eac3,dts,dts-hd,truehd");
        impl_->setString("audio-exclusive", "yes");
    } else {
        impl_->setString("audio-spdif", "");
        impl_->setString("audio-exclusive", "no");
    }
    setVolume(audio.volume);
    setMuted(audio.muted);
    setSpeed(audio.speed);
    char buffer[32];
    std::snprintf(buffer, sizeof buffer, "%.3f", audio.audioDelaySec);
    impl_->setString("audio-delay", buffer);

    AudioChainInput chainInput;
    chainInput.eq = audio.eq;
    chainInput.bassDb = audio.bassDb;
    chainInput.trebleDb = audio.trebleDb;
    chainInput.dialogueBoost = audio.dialogueBoost;
    chainInput.normalize = audio.normalize;
    chainInput.boostQuiet = audio.boostQuiet;
    chainInput.nightMode = audio.nightMode;
    chainInput.volume = audio.volume;
    impl_->setString("af", buildAudioFilterChain(chainInput));
}

void MpvEngine::setHwDec(HwDecMode mode) {
    impl_->hwdec.requested = mode;
    impl_->hwdec.failures = 0;
    impl_->softwareFallbackApplied = false;
    impl_->setString("hwdec", HwDecPolicy::mpvValue(mode));
}

void MpvEngine::setFitMode(FitMode fit, double zoom) {
    impl_->setString("keepaspect", fit == FitMode::Stretch ? "no" : "yes");
    impl_->setString("panscan", fit == FitMode::Cover ? "1.0" : "0.0");
    // mpv's video-zoom is a power of two, not a factor: 1.0 there means twice the
    // size. Sending the factor straight through made every "1.00x" a 2x zoom and
    // every "1.30x" a 2.46x one, which is the picture blown up until the edges
    // fall off the screen - and in fullscreen, where the fit is applied for the
    // first time, it is exactly what he saw.
    const double factor = std::max(0.1, zoom);
    char buffer[32];
    std::snprintf(buffer, sizeof buffer, "%.3f", std::log2(factor));
    impl_->setString("video-zoom", buffer);
}

void MpvEngine::setVideoPan(double x, double y) {
    // mpv's pan is -1 to 1 across the picture; zoom without it is useless on a
    // letterboxed file because the part he wants is off the edge.
    char bufferX[32];
    char bufferY[32];
    std::snprintf(bufferX, sizeof bufferX, "%.3f", std::max(-1.0, std::min(1.0, x)));
    std::snprintf(bufferY, sizeof bufferY, "%.3f", std::max(-1.0, std::min(1.0, y)));
    impl_->setString("video-pan-x", bufferX);
    impl_->setString("video-pan-y", bufferY);
}

void MpvEngine::setLoopRange(double a, double b) {
    char bufferA[32];
    char bufferB[32];
    std::snprintf(bufferA, sizeof bufferA, "%.3f", a);
    std::snprintf(bufferB, sizeof bufferB, "%.3f", b);
    impl_->setString("ab-loop-a", bufferA);
    impl_->setString("ab-loop-b", bufferB);
}

void MpvEngine::clearLoopRange() {
    impl_->setString("ab-loop-a", "no");
    impl_->setString("ab-loop-b", "no");
}

void MpvEngine::setOption(const std::string& name, const std::string& value) {
    MpvLibrary::instance().setOptionString(impl_->mpv, name.c_str(), value.c_str());
}

bool MpvEngine::setProperty(const std::string& name, const std::string& value, std::string& error) {
    if (!impl_->mpv) {
        error = "engine not initialized";
        return false;
    }
    const int rc = MpvLibrary::instance().setPropertyString(impl_->mpv, name.c_str(), value.c_str());
    if (rc < 0) {
        error = MpvLibrary::instance().errorString(rc);
        return false;
    }
    return true;
}

PlayerSnapshot MpvEngine::snapshot() const {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    return impl_->snapshot;
}

std::vector<TrackInfo> MpvEngine::tracks() const {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    return impl_->tracks;
}

std::vector<Chapter> MpvEngine::chapters() const {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    return impl_->chapters;
}

bool MpvEngine::captureScreenshot(const std::string& path, bool includeSubtitles, std::string& error) {
    if (!impl_->mpv) {
        error = "engine not initialized";
        return false;
    }
    fs::ensureDirectory(fs::parentDir(path));
    const char* mode = includeSubtitles ? "subtitles" : "video";
    // Subtitles are drawn by the player, not by mpv, so mpv's own are off. A
    // capture that wants them in the picture turns them on for the command and
    // off again, rather than leaving the screen showing two copies.
    if (includeSubtitles) impl_->setString("sub-visibility", "yes");
    const bool ok = impl_->command({"screenshot-to-file", path, mode});
    if (includeSubtitles) impl_->setString("sub-visibility", "no");
    if (!ok) {
        error = "screenshot command failed";
        return false;
    }
    return true;
}

bool MpvEngine::isHwDecActive() const { return HwDecPolicy::isHardware(impl_->snapshot.hwdecActive); }

bool MpvEngine::setShaders(const std::string& list, std::string& applied) {
    applied.clear();
    if (!impl_->mpv) return false;
    impl_->setString("glsl-shaders", list);
    applied = impl_->getString("glsl-shaders");
    logInfo("picture", "glsl-shaders requested '" + list + "' applied '" + applied + "'");
    if (list.empty()) return true;                       // clearing is always fine
    return !applied.empty();
}

std::string MpvEngine::readProperty(const std::string& name) const {
    if (!impl_->mpv) return {};
    auto& lib = MpvLibrary::instance();
    if (!lib.getPropertyString) return {};
    char* raw = lib.getPropertyString(impl_->mpv, name.c_str());
    if (!raw) return {};                       // unavailable, or no file loaded
    std::string value(raw);
    if (lib.free) lib.free(raw);
    return value;
}

double MpvEngine::readNumber(const std::string& name) const {
    // Typed first. Several of the properties the drift proof needs - avsync,
    // mistimed-frame-count, vo-drop-frame-count, display-fps - do not come back
    // through the string accessor at all: they read as empty, which looks exactly
    // like a stable clock with no dropped frames. Asking for a double is what
    // makes the measurement real.
    double value = 0.0;
    if (impl_->getDouble(name.c_str(), value)) return value;
    int64_t integer = 0;
    if (impl_->getInt64(name.c_str(), integer)) return static_cast<double>(integer);
    const std::string text = readProperty(name);
    if (text.empty() || text == "no") return std::numeric_limits<double>::quiet_NaN();
    try {
        size_t used = 0;
        const double value = std::stod(text, &used);
        if (used == 0) return std::numeric_limits<double>::quiet_NaN();
        return value;
    } catch (const std::exception&) {
        return std::numeric_limits<double>::quiet_NaN();
    }
}

}  // namespace mss::media
