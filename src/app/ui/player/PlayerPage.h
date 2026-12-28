#pragma once

#include <QAbstractButton>
#include <QStringList>
#include <QWidget>

#include <vector>

#include "mss/core/Types.h"
#include "mss/media/IPlayerEngine.h"
#include "mss/media/PictureAuto.h"
#include "mss/library/Bookmarks.h"
#include "mss/media/RescueMode.h"
#include "mss/media/SleepTimer.h"

class QComboBox;
class QListWidget;
class QLabel;
class QPushButton;
class QSlider;
class QTimer;
class QWheelEvent;
class QStackedWidget;
class QVBoxLayout;

namespace mss::app {
class Application;
}

namespace mss::media {
class SpectrumAnalyzer;
}

namespace mss::ui {

class MpvVideoWidget;
class SeekBar;
class SubtitleOverlay;

// Qt-side observer adapter: libmpv events arrive on the engine thread and are
// bounced onto the GUI thread before any widget is touched.
class EngineBridge : public QObject, public media::IPlayerEngine::Observer {
    Q_OBJECT
public:
    explicit EngineBridge(QObject* parent = nullptr) : QObject(parent) {}
    void onSnapshot(const PlayerSnapshot& snapshot) override;
    void onTracksChanged(const std::vector<TrackInfo>& tracks) override;
    void onError(const EngineError& error) override;
    void onEnded(EndReason reason) override;

signals:
    void snapshotReady(PlayerSnapshot snapshot);
    void tracksChanged();
    void engineError(QString message, bool fatal, bool notice, QString path);
    void playbackEnded(int reason);
};

class PlayerPage : public QWidget {
    Q_OBJECT
public:
    explicit PlayerPage(app::Application& app, QWidget* parent = nullptr);
    ~PlayerPage() override;

    void playPath(const QString& path, double startPosition);
    // What the error overlay says, and whether it is on screen: the proof for
    // "a file it cannot play explains itself" needs to read both.
    QString errorText() const;
    bool errorVisible() const;
    // What the enhancement control says, and whether the chain is actually
    // running: the proof for "it says so when it is not running" reads both.
    QString enhancementStateForProof() const;
    bool shaderRunningForProof() const;
    // The two numbers the size gate compares, so a proof record can say which
    // side of it the run was on instead of leaving it to be guessed.
    int pictureWidthForProof() const { return snapshot_.width; }
    int pictureHeightForProof() const { return snapshot_.height; }
    int hostWidthForProof() const;
    // Applies a mode without the ten-second countdown, for a proof.
    void setEnhancementModeForProof(const std::string& mode);
    void togglePlayPause();
    void seekBy(double deltaSeconds);
    void seekTo(double seconds);
    void stepFrame(int direction);
    // Subtitle sync, on a key, with the number on screen: for a viewer with
    // burned-in or badly timed Arabic subtitles this is the control that gets
    // used most, and a slider in a panel is not reachable mid-episode.
    void nudgeSubtitleDelay(double delta);
    // Chapters: the engine has always read them and the bar has always been
    // able to draw them; nothing connected the two.
    void skipChapter(int direction);
    // Zoom and pan, on the picture, because that is where he adjusts things
    // while watching. Every one of these has a way back to normal.
    void setZoom(double factor);
    void nudgeZoom(double delta);
    void cycleFit();
    void panBy(double dx, double dy);
    void resetView();
    void takeIntroSkip();
    void toggleQuickPanel();
    void setFitFromPanel(FitMode mode);
    void updateZoomControls();
    // Intro skip that learns: a chapter when the file has one that reads like
    // an opening, his own remembered skip otherwise, and nothing at all when
    // neither exists - a fixed ninety seconds would fire on films too.
    [[nodiscard]] bool introWindow(double& start, double& end) const;
    void maybeOfferIntroSkip();
    [[nodiscard]] std::string seriesKey() const;
    [[nodiscard]] std::string storedIntroWindow(const std::string& series) const;
    void rememberIntroWindow(const std::string& series, double start, double end);
    [[nodiscard]] int introEntryState(const std::string& entry) const;
    void setIntroEntryState(const std::string& series, int state);
    void setVolume(double volume);
    void toggleMute();
    void toggleSubtitles();
    void cycleAudioTrack();
    void cycleSubtitleTrack();
    void takeScreenshot();
    void toggleAbLoop();
    void startCompare();
    // The comparison writes its own verdict file. The proof waits for this flag
    // instead of guessing how long two widget grabs take on a loaded runner.
    [[nodiscard]] bool compareProofFinished() const { return compareFinished_; }
    // Read by the controls proof: the loop state the button is showing, and
    // whether the frame row is on screen.
    [[nodiscard]] int abState() const { return abState_; }
    [[nodiscard]] bool frameRowVisible() const { return frameRow_ && frameRow_->isVisible(); }
    [[nodiscard]] bool frameBackEnabled() const { return frameBack_ && frameBack_->isEnabled(); }
    // How many times the picture settings have actually been handed to the engine.
    // A proof counts it across a drag: one per slider step is the fault, one per
    // drag is the fix.
    [[nodiscard]] int pictureApplyCount() const { return pictureApplies_; }
    // One picture apply, synchronously, so a proof can cost the old behaviour
    // (one apply per slider step) against the new one (one per drag).
    void pictureApplyForProof() { applyPictureNow(); }
    // The same path the subtitle panel's "load" button takes, callable from a
    // proof: a proof that cannot load a subtitle cannot prove where it goes.
    bool loadSubtitleForProof(const QString& path);
    // What the picture has cost mpv in property writes so far.
    [[nodiscard]] int picturePropertySets() const;
    // The rectangle the picture actually occupies inside the video host: the whole
    // host when the fit crops or stretches, the letterboxed frame when it fits
    // inside. Subtitles are placed in this rectangle, not in the host, so they sit
    // on the picture instead of in the black bar beside it.
    [[nodiscard]] QRect pictureRect() const;
    [[nodiscard]] QRect videoHostRect() const { return videoHost_ ? videoHost_->rect() : QRect(); }
    [[nodiscard]] FitMode appliedFit() const { return appliedFit_; }
    // The first knob on the picture panel, for the proof that counts how many
    // times one drag reaches the engine.
    [[nodiscard]] QSlider* pictureKnobForProof() const;
    void jumpBy(double seconds);
    void updateAbButton();
    void updateFrameRow();
    // The quality modes by name, on the picture, one tap each.
    void setEnhancementMode(const std::string& mode);
    void updateQualityRow();
    // The two frame buttons are held so they can go dead while a step is in
    // flight: the second tap of a double tap used to stack a second backward
    // seek on the same frame, and that is what froze the player.
    void updateFrameButtons();
    void showInfoPanel();
    void showSleepPanel();
    void showShortcutsPanel();
    void nudgeSpeed(double delta);
    void showPassport();
    void showVaultPanel();
    void detectBlackBars();
    void toggleCinema();
    void setCinema(bool enabled);
    void setCompact(bool compact);
    void stopPlayback();
    // True while the window is fullscreen: the picture covers the screen instead
    // of fitting inside it.
    void setFillScreen(bool fill);
    // Used by the proof run: turn the enhancement stages on or off and apply
    // them through the same path the controls use.
    // The Anime4K chain, embedded in the exe: written to a temp folder on demand
    // and handed to mpv. Off unless the user turns the switch on.
    QStringList materializeShaders(const std::string& mode);
    void applyShaders(const std::string& modeOverride = std::string());
    void startShaderFpsWatch();
    // The live switch: pressed in the player, it changes the chain under the
    // playing picture after a countdown, so the same scene can be compared
    // before and after without leaving the video.
    void cycleEnhancement();
    void pressEnhancementForProof() { cycleEnhancement(); }
    // The proof opens the same panel a tap opens, so the capture shows the row
    // the thumb would press rather than a panel chosen by the harness.
    void showPanelForProof(int index) { showPanel(index); }
    [[nodiscard]] bool enhancementCountdownVisible() const;

    QStringList shaderPaths_;
    std::string shaderPathsMode_;
    std::string shaderActiveMode_;
    bool shaderActive_ = false;
    bool shaderCleared_ = false;
    bool shaderGated_ = false;

    // The chain is waiting for the picture before it is applied; see applyShaders.
    bool shaderApplyPending_ = false;

    // Empty when the chain is running; otherwise why it is not. Shown on screen.
    std::string shaderNotRunning_;
    int shaderGateOutput_ = 0;
    int shaderGateSource_ = 0;
    QTimer* shaderFpsTimer_ = nullptr;
    QTimer* shaderWatch_ = nullptr;
    // The mode the setting had when we last looked, so a change made on the
    // settings page is noticed exactly once.
    std::string shaderSeenMode_;
    QPushButton* enhanceButton_ = nullptr;
    QLabel* enhanceCountdown_ = nullptr;
    QTimer* enhanceCountdownTimer_ = nullptr;
    void maybeOfferNextEpisode(const PlayerSnapshot& snapshot);
    void cancelNextEpisodePrompt();
    QLabel* nextPrompt_ = nullptr;
    QTimer* nextPromptTimer_ = nullptr;
    int nextPromptLeft_ = 0;
    bool nextOffered_ = false;
    QLabel* introPrompt_ = nullptr;
    double introStart_ = 0.0;
    double introEnd_ = 0.0;
    bool introDismissed_ = false;
    bool introFromChapter_ = false;
    bool compareFinished_ = false;
    // The seek row's own controls: the loop, the four jumps and the chapter
    // steps. He does not use keys, so every one of them is a button.
    QPushButton* abButton_ = nullptr;
    int abState_ = 0;   // 0 off, 1 A set, 2 A-B set
    double loopB_ = 0.0;
    FitMode appliedFit_ = FitMode::Contain;
    QWidget* picturePanel_ = nullptr;
    std::vector<QAbstractButton*> modeButtons_;
    int pictureApplies_ = 0;
    QWidget* frameRow_ = nullptr;
    QAbstractButton* frameBack_ = nullptr;
    QAbstractButton* frameFwd_ = nullptr;
    double panX_ = 0.0;
    double panY_ = 0.0;
    QLabel* zoomLabel_ = nullptr;
    QLabel* zoomReadout_ = nullptr;
    QLabel* infoFile_ = nullptr;
    QLabel* infoRes_ = nullptr;
    QLabel* infoFps_ = nullptr;
    QLabel* infoDur_ = nullptr;
    QWidget* panRow_ = nullptr;
    int enhanceCountdownLeft_ = 0;
    std::string enhancePendingMode_;
    void startEnhancementCountdown(const std::string& mode);
    void startEnhancementSelfCheck(const std::string& previousMode);
    void updateEnhancementButton();
    void positionCountdown();
    [[nodiscard]] QString enhancementModeLabel(const std::string& mode) const;
    int shaderFpsTicks_ = 0;
    double shaderFpsSum_ = 0.0;
    int shaderFpsSamples_ = 0;
    void setProofStages(int stages);
    void setEnhancementForProof(bool on);
    // The proof runs need a picture with nothing applied at all, which the
    // automatic decision would otherwise put back on a low-resolution file.
    bool proofOverride_ = false;
    // Decided once at construction from the hardware probe, never during playback.
    media::MachineBudget budget_;
    // The proof run's "one mouse move over the picture": the same event the
    // event filter listens for, sent to the surface, so the bar has to appear.
    void simulateMouseMove();

    // Whether the top and bottom bars are on screen, so a proof run can say what
    // the capture actually contains instead of guessing from a picture.
    [[nodiscard]] bool hudVisible() const { return hudVisible_; }
    [[nodiscard]] bool isPlaying() const;
    [[nodiscard]] bool cinema() const { return cinema_; }
    [[nodiscard]] QString currentTitle() const { return title_; }
    [[nodiscard]] QString currentPath() const { return currentPath_; }
    [[nodiscard]] double positionSeconds() const { return snapshot_.positionSec; }
    [[nodiscard]] double durationSeconds() const { return snapshot_.durationSec; }
    [[nodiscard]] bool subtitlesVisible() const;
    [[nodiscard]] int playbackStateCode() const { return static_cast<int>(snapshot_.state); }
    [[nodiscard]] QString hwdecActive() const { return QString::fromStdString(snapshot_.hwdecActive); }
    [[nodiscard]] double currentVolume() const;

signals:
    // The bar's gear button asks the window for the settings page.
    void settingsRequested();
    void exitRequested();
    void miniRequested();
    void fullscreenRequested();
    void cinemaChanged(bool enabled);
    void titleChanged(const QString& title);
    void toastRequested(const QString& title, const QString& body, bool warning);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    void enterEvent(QEnterEvent* event) override;
    void leaveEvent(QEvent* event) override;

private:
    void buildUi();
    QWidget* buildQuickPanel();
    QWidget* buildPicturePanel();
    QWidget* buildSubtitlePanel();
    QWidget* buildAudioPanel();
    QWidget* buildInfoPanel();
    void applySnapshot(const PlayerSnapshot& snapshot);
    void refreshTracks();
    void loadSidecarSubtitles(const QString& mediaPath);
    void showPanel(int index);
    void hidePanel();
    void pokeHud();
    void applyPicture();
    // Same thing, but once the hand has stopped moving the slider.
    void applyPictureSoon();
    void applyPictureNow();
    // One place that tells the engine how to fit the picture, so the app always
    // knows which fit is on screen instead of reading it back from the settings.
    void applyFit(FitMode mode, double zoom);
    // Reads the file's resolution and decides whether to upscale or sharpen it.
    void refreshAutoPicture(const QString& path);
    void updatePictureLabel();
    // Sleep timer: counts down once a second and stops playback (or the machine).
    QWidget* buildSleepPanel();
    QWidget* buildShortcutsPanel();
    QWidget* buildVaultPanel();
    void refreshVault();
    void addBookmarkHere();
    void exportVault();
    // Rescue Mode: retry a file that mpv refused with lighter settings.
    bool tryRescue(const QString& path, double startPosition, std::string& firstError);
    void startSleepTimer(int minutes);
    void cancelSleepTimer();
    void updateSleepLabel();
    // Per-file volume/speed: restored on open, saved with a short debounce.
    void applyPerFileState(const QString& path);
    void queuePerFileSave();
    void applySubtitleStyle();
    void updateContentRect();
    // The video surface is created on demand: a QOpenGLWidget forces a graphics
    // context, and doing that while the window is first painted is what breaks
    // on machines with a broken or missing OpenGL driver.
    MpvVideoWidget* ensureVideoWidget();
    [[nodiscard]] QString formatTime(double seconds) const;

    app::Application& app_;
    EngineBridge* bridge_ = nullptr;
    MpvVideoWidget* video_ = nullptr;
    QWidget* videoHost_ = nullptr;
    QWidget* spectrumWidget_ = nullptr;
    QWidget* compareOverlay_ = nullptr;
    media::SpectrumAnalyzer* spectrum_ = nullptr;
    QTimer* spectrumTimer_ = nullptr;
    QLabel* videoHint_ = nullptr;
    SubtitleOverlay* overlay_ = nullptr;
    SeekBar* seekBar_ = nullptr;
    QWidget* hudTop_ = nullptr;
    QWidget* hudBottom_ = nullptr;
    QWidget* centerPlay_ = nullptr;
    QWidget* panel_ = nullptr;
    QWidget* errorOverlay_ = nullptr;
    QStackedWidget* panelStack_ = nullptr;
    QLabel* titleLabel_ = nullptr;
    QLabel* metaLabel_ = nullptr;
    QLabel* pictureLabel_ = nullptr;
    media::PictureDecision autoPicture_;
    media::SleepTimer sleepTimer_;
    QLabel* sleepLabel_ = nullptr;
    QLabel* volumeWarn_ = nullptr;
    QLabel* sleepPanelStatus_ = nullptr;
    QListWidget* vaultList_ = nullptr;
    library::BookmarkList vault_;
    QStringList vaultLabels_;
    bool seriesAudioApplied_ = false;
    QTimer* sleepTick_ = nullptr;
    QTimer* perFileSaveTimer_ = nullptr;
    QComboBox* sleepActionBox_ = nullptr;
    QLabel* timeLabel_ = nullptr;
    QLabel* durationLabel_ = nullptr;
    QLabel* errorLabel_ = nullptr;
    QPushButton* playButton_ = nullptr;
    QSlider* volumeSlider_ = nullptr;
    QTimer* hudTimer_ = nullptr;

    PlayerSnapshot snapshot_;
    std::vector<TrackInfo> tracks_;
    std::vector<SubtitleCue> primaryCues_;
    std::vector<SubtitleCue> secondaryCues_;
    std::vector<Chapter> chapters_;
    double subtitleDelay_ = 0.0;
    double lastSavedPosition_ = -1.0;
    int64_t currentMediaId_ = 0;
    QString currentPath_;
    QString title_;
    bool cinema_ = false;
    bool compact_ = false;
    // Which picture the play button is showing, so a snapshot does not redraw it.
    int playIconState_ = -1;

    // The software-decoding notice is a once-per-session line, not a per-file one.
    bool decodeNoticeShown_ = false;

    QTimer* pictureCoalesce_ = nullptr;
    bool hudVisible_ = true;
    bool sidecarsLoaded_ = false;
    bool sidecarLoadPending_ = false;
    bool loopAActive_ = false;
    bool subtitlesVisible_ = true;
    double loopA_ = 0.0;
};

}  // namespace mss::ui
