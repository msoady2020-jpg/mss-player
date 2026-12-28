#pragma once

#include <memory>
#include <string>
#include <vector>

#include "mss/media/IPlayerEngine.h"

namespace mss::media {

// libmpv implementation of IPlayerEngine. The library is loaded at runtime and
// all mpv calls happen on a dedicated event thread, so a decoder problem can
// never take the UI thread down with it.
class MpvEngine final : public IPlayerEngine {
public:
    MpvEngine();
    ~MpvEngine() override;

    MpvEngine(const MpvEngine&) = delete;
    MpvEngine& operator=(const MpvEngine&) = delete;

    bool initialize(const EngineConfig& config, std::string& error) override;
    void shutdown() override;
    void setObserver(Observer* observer) override;
    [[nodiscard]] bool isAvailable() const override;
    [[nodiscard]] std::string backendName() const override;

    bool open(const std::string& path, double startPositionSec, std::string& error) override;
    void play() override;
    void pause() override;
    void togglePause() override;
    void stop() override;
    void seekTo(double seconds) override;
    void seekBy(double deltaSeconds) override;
    void stepFrame(int direction) override;
    // True while a frame step has been asked for and has not landed yet. The
    // button that asks for it stays disabled until this clears, so three taps in
    // a row cannot put three backward seeks on the same frame - which is what
    // froze the player.
    [[nodiscard]] bool frameStepPending() const;
    // How many property writes the picture has cost since the app started. A drag
    // used to cost sixteen per slider step; a proof reads this to prove the fix.
    [[nodiscard]] int picturePropertySetCount() const;
    // mpv keeps a shader list it cannot compile: the property reads back as the
    // list that was set, the picture never changes, and nothing says so. These
    // two carry the driver's own complaint so the player can admit it.
    [[nodiscard]] int shaderErrorCount() const;
    [[nodiscard]] std::string lastShaderError() const;

    void setVolume(double volume) override;
    void setMuted(bool muted) override;
    void setSpeed(double speed) override;

    void setAudioTrack(int trackId) override;
    void setSubtitleTrack(int trackId) override;
    bool addSubtitleFile(const std::string& path, const std::string& language, int& trackId,
                         std::string& error) override;
    void removeSubtitle(int trackId) override;
    void setSubtitleDelay(double seconds) override;
    void setSecondarySubtitle(int trackId) override;

    void setPicture(const PictureSettings& picture) override;
    void setAudioSettings(const AudioSettings& audio) override;
    void setHwDec(HwDecMode mode) override;
    void setFitMode(FitMode fit, double zoom) override;
    void setVideoPan(double x, double y) override;
    void setLoopRange(double a, double b) override;
    void clearLoopRange() override;
    void setOption(const std::string& name, const std::string& value) override;
    bool setProperty(const std::string& name, const std::string& value, std::string& error) override;

    [[nodiscard]] PlayerSnapshot snapshot() const override;
    [[nodiscard]] std::vector<TrackInfo> tracks() const override;
    [[nodiscard]] std::vector<Chapter> chapters() const override;

    bool captureScreenshot(const std::string& path, bool includeSubtitles, std::string& error) override;
    bool isHwDecActive() const override;

    // One line describing the video chain as mpv sees it: vo, whether it
    // configured, the decoder in use, and the frame size. Logged on every file
    // open so a blank picture can be diagnosed from the log alone.
    [[nodiscard]] std::string describeVideoState() const;

    // Raw mpv property reads. The A/V sync proof needs avsync, video-sync,
    // mistimed-frame-count and decoder-frame-drop-count straight from mpv, not
    // the app's own snapshot: a number that came from us proves nothing about
    // the clock the picture is actually being shown against. Empty or NaN when
    // the engine is not initialized or mpv does not know the property.
    [[nodiscard]] std::string readProperty(const std::string& name) const;
    // Point mpv at a list of GLSL shader files (or clear it with an empty list).
    // Returns true only when mpv kept something for a non-empty request: a shader
    // list that was refused must not look like one that is running.
    bool setShaders(const std::string& list, std::string& applied);
    [[nodiscard]] double readNumber(const std::string& name) const;

    // Raw mpv handle for the render-API video widget. Null when not initialized.
    [[nodiscard]] void* nativeHandle() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace mss::media
