#pragma once

#include <string>
#include <vector>

#include "mss/core/Types.h"

namespace mss::media {

// Playback engine boundary. The Qt layer talks to this interface only, so the
// UI can be replaced (or tested with a fake engine) without touching libmpv.
class IPlayerEngine {
public:
    struct Observer {
        virtual ~Observer() = default;
        virtual void onSnapshot(const PlayerSnapshot& snapshot) { (void)snapshot; }
        virtual void onTracksChanged(const std::vector<TrackInfo>& tracks) { (void)tracks; }
        virtual void onError(const EngineError& error) { (void)error; }
        virtual void onEnded(EndReason reason) { (void)reason; }
        virtual void onLog(const std::string& line) { (void)line; }
    };

    virtual ~IPlayerEngine() = default;

    virtual bool initialize(const EngineConfig& config, std::string& error) = 0;
    virtual void shutdown() = 0;
    virtual void setObserver(Observer* observer) = 0;
    [[nodiscard]] virtual bool isAvailable() const = 0;
    [[nodiscard]] virtual std::string backendName() const = 0;

    virtual bool open(const std::string& path, double startPositionSec, std::string& error) = 0;
    virtual void play() = 0;
    virtual void pause() = 0;
    virtual void togglePause() = 0;
    virtual void stop() = 0;
    virtual void seekTo(double seconds) = 0;
    virtual void seekBy(double deltaSeconds) = 0;
    virtual void stepFrame(int direction) = 0;

    virtual void setVolume(double volume) = 0;
    virtual void setMuted(bool muted) = 0;
    virtual void setSpeed(double speed) = 0;

    virtual void setAudioTrack(int trackId) = 0;
    virtual void setSubtitleTrack(int trackId) = 0;
    virtual bool addSubtitleFile(const std::string& path, const std::string& language, int& trackId,
                                 std::string& error) = 0;
    virtual void removeSubtitle(int trackId) = 0;
    virtual void setSubtitleDelay(double seconds) = 0;
    virtual void setSecondarySubtitle(int trackId) = 0;

    virtual void setPicture(const PictureSettings& picture) = 0;
    virtual void setAudioSettings(const AudioSettings& audio) = 0;
    virtual void setHwDec(HwDecMode mode) = 0;
    virtual void setFitMode(FitMode fit, double zoom) = 0;
    // Panning only means anything when zoomed in. A default no-op keeps every
    // existing implementation and test double compiling.
    virtual void setVideoPan(double x, double y) { (void)x; (void)y; }
    virtual void setLoopRange(double a, double b) = 0;
    virtual void clearLoopRange() = 0;
    virtual void setOption(const std::string& name, const std::string& value) = 0;
    virtual bool setProperty(const std::string& name, const std::string& value, std::string& error) = 0;

    [[nodiscard]] virtual PlayerSnapshot snapshot() const = 0;
    [[nodiscard]] virtual std::vector<TrackInfo> tracks() const = 0;
    [[nodiscard]] virtual std::vector<Chapter> chapters() const = 0;

    virtual bool captureScreenshot(const std::string& path, bool includeSubtitles, std::string& error) = 0;
    virtual bool isHwDecActive() const = 0;
};

}  // namespace mss::media
