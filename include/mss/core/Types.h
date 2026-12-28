#pragma once

// Shared value types for the MSS Player core. This header is intentionally free
// of Qt, mpv and platform headers so the engine, library and adaptive layers can
// be built and unit-tested on any toolchain.

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace mss {

enum class MediaKind { Unknown = 0, Video, Audio };

enum class TrackType { Unknown = 0, Video, Audio, Subtitle };

enum class FitMode { Contain = 0, Cover, Stretch, Original };

enum class PlaybackState { Idle = 0, Opening, Playing, Paused, Buffering, Ended, Failed };

enum class RepeatMode { Off = 0, One, All };

// Requested hardware decoding path. `AutoSafe` lets libmpv try the platform
// decoders and silently fall back; the engine reports what it actually got.
enum class HwDecMode { AutoSafe = 0, Auto, D3D11, DXVA2, NvDec, Vulkan, Off };

enum class EndReason { Eof = 0, Stopped, Error };

// Experience profiles: how much of the control surface is exposed.
enum class UiMode { Simple = 0, Advanced, Studio };

// Performance profile chosen by the adaptive engine.
enum class PerfMode { Low = 0, Balanced, Quality, Performance };

enum class SubtitleFormat { Unknown = 0, Srt, Vtt, Ass, Ssa, SubViewer };

enum class SubtitleSource { None = 0, Embedded, External };

struct TrackInfo {
    int id = 0;                 // mpv track id, -1 when unknown
    TrackType type = TrackType::Unknown;
    std::string title;
    std::string lang;           // ISO 639-1/2 as reported by the container
    std::string codec;
    std::string externalPath;   // set for side-loaded subtitle files
    int channels = 0;
    int64_t bitrate = 0;
    bool selected = false;
    bool external = false;
    bool isDefault = false;
    bool forced = false;
    bool hearingImpaired = false;
};

struct MediaInfo {
    std::string path;
    std::string container;
    std::string title;
    std::string videoCodec;
    std::string audioCodec;
    double durationSec = 0.0;
    int width = 0;
    int height = 0;
    double fps = 0.0;
    int64_t bitrate = 0;
    int64_t sizeBytes = 0;
    int audioChannels = 0;
    int bitDepth = 8;
    int rotation = 0;
    bool hasVideo = false;
    bool hasAudio = false;
    bool hdr10 = false;
    bool hlg = false;
    bool dolbyVision = false;
    std::string colorPrimaries;
    std::string colorTransfer;
    std::string colorSpace;
    std::string pixelFormat;
    std::string audioSampleRate;
    std::vector<TrackInfo> tracks;

    [[nodiscard]] bool is4K() const { return width >= 3000 || height >= 1700; }
    [[nodiscard]] double pixelsPerSecond() const {
        return static_cast<double>(width) * static_cast<double>(height) * (fps > 0 ? fps : 24.0);
    }
};

struct PlayerSnapshot {
    PlaybackState state = PlaybackState::Idle;
    double positionSec = 0.0;
    double durationSec = 0.0;
    double cachedSec = 0.0;
    double volume = 1.0;
    double speed = 1.0;
    bool muted = false;
    bool seeking = false;
    bool paused = true;
    int width = 0;
    int height = 0;
    double fps = 0.0;
    int droppedFrames = 0;
    int64_t decoderFrameDrops = 0;
    std::string hwdecRequested;
    std::string hwdecActive;    // e.g. "d3d11va", "no", "auto-safe"
    std::string videoFormat;
    std::string audioFormat;
    std::string mediaTitle;
    std::string path;
    std::string error;
    bool eof = false;
};

struct EngineError {
    int code = 0;
    std::string message;
    std::string detail;
    bool fatal = false;
    // Something the viewer should be told, not something that went wrong: the
    // picture is fine. "Playing with software decoding" is the one that matters -
    // shown as a failure it puts a red PLAYBACK FAILED panel over a working film,
    // which is what every machine without a hardware decoder used to get.
    bool notice = false;
};

struct EngineConfig {
    HwDecMode hwdec = HwDecMode::AutoSafe;
    int64_t demuxerMaxBytes = 512LL * 1024 * 1024;  // 512 MiB read-ahead cap
    int64_t demuxerMaxBackBytes = 64LL * 1024 * 1024;
    bool audioNormalize = false;
    std::string audioDevice;
    std::string logLevel = "warn";
    bool preferHwdecForLowRes = false;   // let the adaptive engine decide
    bool osdSubtitles = false;           // subtitles are drawn by the UI layer
    // "libmpv" renders into the Qt widget; "null" decodes without a surface,
    // which is what a machine with no usable GPU needs for a playback check.
    std::string videoOutput = "libmpv";
};

// Picture processing. Every field is optional and independently switchable, so
// the adaptive engine can disable one stage without touching the others.
struct PictureKnob {
    bool enabled = false;
    double value = 0.0;
};

struct PictureSettings {
    PictureKnob sharpen;      // 0..100  (mpv: sharpen / unsharp)
    PictureKnob edge;         // 0..100
    PictureKnob denoise;      // 0..100
    PictureKnob deband;       // 0..100
    PictureKnob brightness;   // -100..100
    PictureKnob contrast;     // -100..100
    PictureKnob saturation;   // -100..100
    PictureKnob gamma;        // -100..100
    PictureKnob hue;          // -180..180
    FitMode fit = FitMode::Contain;
    double zoom = 1.0;
    std::string preset = "natural";
    // mpv tone-mapping curve for HDR sources (auto, bt.2390, mobius, reinhard, clip).
    std::string toneMapping = "auto";
};

struct AudioSettings {
    double volume = 1.0;
    bool muted = false;
    double speed = 1.0;
    double audioDelaySec = 0.0;
    double bassDb = 0.0;      // -12..12
    double trebleDb = 0.0;    // -12..12
    bool normalize = false;
    bool dialogueBoost = false;
    // Lift quiet files with dynamic normalization, and keep the signal from
    // clipping above 100% with a limiter.
    bool boostQuiet = false;
    // One switch for watching at night: lift dialogue, cut the low end, tame peaks.
    bool nightMode = false;
    // Bitstream the encoded track to the receiver instead of decoding it.
    bool passthrough = false;
    std::array<double, 10> eq{0, 0, 0, 0, 0, 0, 0, 0, 0, 0};  // -12..12 dB per band
    std::string eqPreset = "flat";
};

struct SubtitleStyle {
    int size = 42;             // px at 1080p reference height
    std::string color = "#ffffff";
    int outline = 2;
    bool shadow = true;
    double backgroundOpacity = 0.35;
    int offset = 64;           // px from the bottom at 1080p
    double delaySec = 0.0;     // user offset applied on top of the file timing
    std::string direction = "auto";  // auto | rtl | ltr
    bool bold = false;
    bool uppercase = false;
};

struct SubtitleCueStyle {
    std::string color;         // #rrggbb or empty
    int size = 0;              // 0 = inherit
    bool bold = false;
    bool italic = false;
    std::string align;         // left | center | right
};

struct SubtitleCue {
    double startSec = 0.0;
    double endSec = 0.0;
    std::string text;          // UTF-8, may contain '\n'
    SubtitleCueStyle style;
};

struct SubtitleTrackData {
    std::string path;
    SubtitleFormat format = SubtitleFormat::Unknown;
    SubtitleSource source = SubtitleSource::None;
    std::string language;
    std::string title;
    std::vector<SubtitleCue> cues;
    std::string error;
    [[nodiscard]] bool ok() const { return error.empty() && !cues.empty(); }
};

// A-B loop marker, both ends optional until the user sets them.
struct LoopRange {
    std::optional<double> a;
    std::optional<double> b;
    [[nodiscard]] bool active() const { return a.has_value() && b.has_value() && *b > *a; }
};

struct Chapter {
    std::string title;
    double startSec = 0.0;
};

struct AppPaths {
    std::string dataDir;       // SQLite database, thumbnails, logs
    std::string cacheDir;      // thumbnail cache
    std::string configDir;     // settings.json
    std::string screenshotsDir;
    std::string logDir;
    std::string ffmpegDir;     // directory holding ffmpeg/ffprobe
    bool portable = false;
};

}  // namespace mss
