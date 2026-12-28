#include "ui/player/PlayerPage.h"

#include <QComboBox>
#include <memory>
#include <vector>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QLineEdit>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QProcess>
#include <QCoreApplication>
#include <QCursor>
#include <QFile>
#include <cctype>
#include <cmath>
#include <QDir>

#include "mss/media/MpvLibrary.h"
#include <QFileDialog>
#include <QFileInfo>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QRect>
#include <QScreen>
#include <QStandardPaths>
#include <QSlider>
#include <QStackedWidget>
#include <QTimer>
#include <QWheelEvent>
#include <QVBoxLayout>

#include "Application.h"
#include "Diagnostics.h"
#include "mss/adaptive/AdaptiveEngine.h"
#include "mss/core/Fs.h"
#include "mss/core/Str.h"
#include <filesystem>

#include "mss/media/AudioChain.h"
#include "mss/media/FrameFit.h"
#include "mss/media/RescueMode.h"
#include "mss/media/QualityPassport.h"
#include "mss/media/HwDecPolicy.h"
#include "mss/settings/PerFileState.h"
#include "mss/settings/Settings.h"
#include "mss/core/Process.h"
#include "mss/media/SpectrumAnalyzer.h"
#include "mss/subtitle/SubtitleParser.h"
#include "ui/Icons.h"
#include "ui/Theme.h"
#include "ui/Widgets.h"
#include "ui/player/MpvVideoWidget.h"
#include "ui/player/SeekBar.h"
#include "ui/player/SubtitleOverlay.h"

namespace mss::ui {
namespace {
constexpr int kHudTimeoutMs = 2000;

// Before/after wipe: the same frame with and without the picture effects.
class CompareOverlay : public QWidget {
public:
    explicit CompareOverlay(QWidget* parent) : QWidget(parent) {
        setCursor(Qt::SplitHCursor);
        hide();
    }

    void setImages(const QPixmap& before, const QPixmap& after) {
        before_ = before;
        after_ = after;
        split_ = 0.5;
        show();
        raise();
        update();
    }

protected:
    void paintEvent(QPaintEvent*) override {
        if (before_.isNull() || after_.isNull()) return;
        QPainter painter(this);
        const QRect area = rect();
        painter.fillRect(area, Qt::black);
        painter.drawPixmap(area, after_, after_.rect());
        const int splitX = static_cast<int>(area.width() * split_);
        painter.save();
        painter.setClipRect(QRect(area.x(), area.y(), splitX, area.height()));
        painter.drawPixmap(area, before_, before_.rect());
        painter.restore();
        const QColor amber(224, 163, 62);
        painter.setPen(QPen(amber, 2));
        painter.drawLine(splitX, 0, splitX, area.height());
        painter.setPen(QColor(240, 240, 240));
        // Below the title band: at the top edge they collided with the window title
        // and both became unreadable ("BEFOREswap-360p").
        painter.drawText(QRect(10, 44, 140, 20), Qt::AlignLeft, QStringLiteral("BEFORE"));
        painter.drawText(QRect(area.width() - 150, 44, 140, 20), Qt::AlignRight, QStringLiteral("AFTER"));
    }

    void mousePressEvent(QMouseEvent* event) override {
        dragging_ = true;
        moveSplit(event->position().x());
    }
    void mouseMoveEvent(QMouseEvent* event) override {
        if (dragging_) moveSplit(event->position().x());
    }
    void mouseReleaseEvent(QMouseEvent*) override { dragging_ = false; }

private:
    void moveSplit(double x) {
        split_ = std::clamp(x / std::max(1, width()), 0.0, 1.0);
        update();
    }

    QPixmap before_;
    QPixmap after_;
    double split_ = 0.5;
    bool dragging_ = false;
};

// Draws the bands the analyzer produced for the position being played.
class SpectrumWidget : public QWidget {
public:
    explicit SpectrumWidget(QWidget* parent = nullptr) : QWidget(parent) {
        setMinimumHeight(90);
        setAttribute(Qt::WA_OpaquePaintEvent, false);
    }

    void setBands(const float* bands, int count, float level) {
        count_ = std::min(count, static_cast<int>(media::SpectrumAnalyzer::kBands));
        for (int i = 0; i < count_; ++i) bands_[i] = bands[i];
        level_ = level;
        update();
    }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, true);
        const QColor amber(Theme::instance().colors().amber);
        const QColor dim = Theme::instance().colors().line;
        const int count = std::max(1, count_);
        const double gap = 3.0;
        const double barWidth = (width() - gap * (count - 1)) / count;
        for (int i = 0; i < count; ++i) {
            const double value = std::clamp(static_cast<double>(bands_[i]), 0.0, 1.0);
            const double h = 4.0 + value * (height() - 8.0);
            QRectF bar(i * (barWidth + gap), height() - h, std::max(1.0, barWidth), h);
            painter.fillRect(bar, QColor(amber.red(), amber.green(), amber.blue(),
                                         static_cast<int>(90 + 165 * value)));
            if (value < 0.02) painter.fillRect(bar, dim);
        }
        if (level_ > 0.001f) {
            painter.fillRect(QRectF(0, 0, width() * std::clamp(static_cast<double>(level_) * 3.0, 0.0, 1.0), 2),
                             amber);
        }
    }

private:
    float bands_[media::SpectrumAnalyzer::kBands] = {};
    int count_ = 0;
    float level_ = 0.0f;
};

}  // namespace

// ------------------------------------------------------------------- bridge
void EngineBridge::onSnapshot(const PlayerSnapshot& snapshot) {
    QMetaObject::invokeMethod(this, [this, snapshot] { emit snapshotReady(snapshot); }, Qt::QueuedConnection);
}

void EngineBridge::onTracksChanged(const std::vector<TrackInfo>&) {
    QMetaObject::invokeMethod(this, [this] { emit tracksChanged(); }, Qt::QueuedConnection);
}

void EngineBridge::onError(const EngineError& error) {
    const QString message = QString::fromStdString(error.message);
    const bool fatal = error.fatal;
    const bool notice = error.notice;
    const QString path = QString::fromStdString(error.detail);
    QMetaObject::invokeMethod(this,
                               [this, message, fatal, notice, path] { emit engineError(message, fatal, notice, path); },
                               Qt::QueuedConnection);
}

void EngineBridge::onEnded(EndReason reason) {
    const int value = static_cast<int>(reason);
    QMetaObject::invokeMethod(this, [this, value] { emit playbackEnded(value); }, Qt::QueuedConnection);
}

// --------------------------------------------------------------- PlayerPage
PlayerPage::PlayerPage(app::Application& app, QWidget* parent) : QWidget(parent), app_(app) {
    // Sized to the machine once, here, from what the hardware probe already
    // knows: strong enough to be obvious on a soft source, cheap enough that it
    // never has to give way while the video plays.
    const auto& hardware = app_.hardware();
    budget_ = media::budgetFor(hardware.gpu.tier, hardware.logicalCores, hardware.ramMb);
    mss::diag::note("picture: machine budget sharpen<=" + std::to_string(budget_.sharpenCeiling) +
                    " extra=" + (budget_.extraStages ? "1" : "0"));
    setObjectName(QStringLiteral("PlayerPage"));
    // What the engine was told to do with the picture, before anything tells it
    // otherwise: the settings carry the last choice, and the subtitle rectangle
    // is computed from this.
    appliedFit_ = app_.settings().fit;
    setAutoFillBackground(true);
    setMouseTracking(true);
    setFocusPolicy(Qt::StrongFocus);

    // The settings switch is in another page, so nothing tells the player that it
    // changed. Poll the one setting that has to take effect immediately: a switch
    // that only works after the next file opens is the silent-nothing failure in
    // a different costume.
    shaderSeenMode_ = app_.settings().shaderMode;
    shaderWatch_ = new QTimer(this);
    shaderWatch_->setInterval(1500);
    connect(shaderWatch_, &QTimer::timeout, this, [this] {
        if (currentPath_.isEmpty()) return;
        const std::string want = app_.settings().shaderMode;
        if (want == shaderSeenMode_) return;
        shaderSeenMode_ = want;
        // From the settings page the picture is hidden, so there is nothing to
        // watch and nothing to count down to: apply at once. In the player the
        // countdown exists so the change lands on a scene he is looking at.
        if (!isVisible() || !isPlaying()) {
            updateEnhancementButton();
            applyShaders(want);
            return;
        }
        startEnhancementCountdown(want);
    });
    shaderWatch_->start();

    bridge_ = new EngineBridge(this);
    app_.engine().setObserver(bridge_);

    spectrum_ = new media::SpectrumAnalyzer();
    spectrum_->setFfmpegPath(findExecutable("ffmpeg", fs::executableDir()));
    spectrumTimer_ = new QTimer(this);
    spectrumTimer_->setInterval(40);
    connect(spectrumTimer_, &QTimer::timeout, this, [this] {
        if (!spectrumWidget_ || !spectrum_) return;
        if (snapshot_.state != PlaybackState::Playing) return;
        // The analyzer lives on the Audio panel. It used to be asked for a window
        // every 40 ms of every video, whether or not that panel was on screen -
        // background work and a repaint nobody was looking at, for the whole film.
        if (!spectrumWidget_->isVisible()) return;
        spectrum_->requestWindow(snapshot_.positionSec);
        float bands[media::SpectrumAnalyzer::kBands] = {};
        float level = 0.0f;
        if (spectrum_->frameAt(snapshot_.positionSec, bands, media::SpectrumAnalyzer::kBands, level)) {
            static_cast<SpectrumWidget*>(spectrumWidget_)->setBands(bands, media::SpectrumAnalyzer::kBands, level);
        }
    });
    spectrumTimer_->start();

    buildUi();

    connect(bridge_, &EngineBridge::snapshotReady, this, &PlayerPage::applySnapshot);
    connect(bridge_, &EngineBridge::tracksChanged, this, &PlayerPage::refreshTracks);
    connect(bridge_, &EngineBridge::engineError, this,
            [this](const QString& message, bool fatal, bool notice, const QString& path) {
        // An error about a file that is no longer the one on screen: mpv ends the
        // old file with "video output initialization failed" while the new one is
        // being set up, and that used to put PLAYBACK FAILED over the new episode.
        if (!path.isEmpty() && !currentPath_.isEmpty() && path != currentPath_) {
            mss::diag::note("error ignored, it is about " + path.toStdString() + ": " + message.toStdString());
            return;
        }
        if (notice) {
            // Told, not failed: the picture is playing. A red panel over a working
            // film is how "hardware decoding unavailable" used to arrive. Once per
            // session, not once per file: the header already says "software (CPU)".
            if (!decodeNoticeShown_) {
                decodeNoticeShown_ = true;
                emit toastRequested(QString(), message, false);
            }
            return;
        }
        // "Loading failed." on its own says nothing a person can act on. The file
        // that failed goes first, then mpv's sentence, so a first attempt at a
        // file the player cannot read explains itself instead of looking like a
        // crash.
        const QString name = currentPath_.isEmpty() ? QString() : QFileInfo(currentPath_).fileName();
        const QString body = name.isEmpty() ? message : QStringLiteral("%1\n\n%2").arg(name, message);
        if (errorLabel_) {
            errorLabel_->setText(body);
            errorOverlay_->setVisible(true);
        }
        emit toastRequested(app_.text("failed"), name.isEmpty() ? message : name + QStringLiteral(" - ") + message, fatal);
    });
    connect(bridge_, &EngineBridge::playbackEnded, this, [this](int reason) {
        // Auto-advance through the queue according to the repeat rules.
        const EndAction action = app_.playback().onEnded();
        if (action == EndAction::RepeatCurrent) {
            playPath(currentPath_, 0.0);
        } else if (action == EndAction::Advance || action == EndAction::LoopQueue) {
            if (app_.playback().advance(true)) {
                const PlaybackEntry* next = app_.playback().current();
                if (next) playPath(QString::fromStdString(next->path), 0.0);
            }
        } else if (reason == static_cast<int>(EndReason::Eof)) {
            emit exitRequested();
        }
    });

    sleepTick_ = new QTimer(this);
    sleepTick_->setInterval(1000);
    connect(sleepTick_, &QTimer::timeout, this, [this] {
        if (!sleepTimer_.active()) return;
        sleepTimer_.tick(1.0);
        updateSleepLabel();
        if (!sleepTimer_.due()) return;
        const auto action = sleepTimer_.action();
        sleepTimer_.cancel();
        sleepTick_->stop();
        updateSleepLabel();
        if (action == media::SleepAction::ShutDown) {
            emit toastRequested(app_.text("sleepDone"), app_.text("sleepShuttingDown"), false);
            app_.shutDownComputer();
        } else if (action == media::SleepAction::SleepComputer) {
            emit toastRequested(app_.text("sleepDone"), app_.text("sleepSuspending"), false);
            app_.sleepComputer();
        } else {
            app_.engine().pause();
            emit toastRequested(app_.text("sleepDone"), app_.text("sleepStopped"), false);
        }
    });
    sleepTick_->start();

    perFileSaveTimer_ = new QTimer(this);
    perFileSaveTimer_->setSingleShot(true);
    perFileSaveTimer_->setInterval(1200);
    connect(perFileSaveTimer_, &QTimer::timeout, this, [this] { app_.saveSettings(); });

    hudTimer_ = new QTimer(this);
    hudTimer_->setSingleShot(true);
    hudTimer_->setInterval(kHudTimeoutMs);
    connect(hudTimer_, &QTimer::timeout, this, [this] {
        if (snapshot_.state == PlaybackState::Playing && !compact_) {
            hudVisible_ = false;
            if (hudTop_) hudTop_->setVisible(false);
            if (hudBottom_) hudBottom_->setVisible(false);
            if (centerPlay_) centerPlay_->setVisible(false);
        }
    });
}

PlayerPage::~PlayerPage() {
    delete spectrum_;
    spectrum_ = nullptr;
}

QString PlayerPage::formatTime(double seconds) const {
    return QString::fromStdString(str::formatClock(seconds, snapshot_.durationSec >= 3600.0));
}

void PlayerPage::buildUi() {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    auto* stage = new QWidget(this);
    stage->setObjectName(QStringLiteral("PlayerStage"));
    stage->setStyleSheet(QStringLiteral("QWidget#PlayerStage { background: #000000; }"));
    auto* stageLayout = new QVBoxLayout(stage);
    stageLayout->setContentsMargins(0, 0, 0, 0);

    videoHost_ = new QWidget(stage);
    videoHost_->setObjectName(QStringLiteral("PlayerStage"));
    videoHost_->setStyleSheet(QStringLiteral("QWidget#PlayerStage { background: #000000; }"));
    auto* videoLayout = new QVBoxLayout(videoHost_);
    videoLayout->setContentsMargins(0, 0, 0, 0);
    stageLayout->addWidget(videoHost_);
    videoHint_ = new QLabel(app_.text("noVideoSub"), videoHost_);
    videoHint_->setAlignment(Qt::AlignCenter);
    videoHint_->setWordWrap(true);
    videoHint_->setStyleSheet(QStringLiteral("color: #6b7280; font-size: 12px;"));
    if (!app_.engine().isAvailable()) {
        // A toast is gone in twenty seconds; the player itself has to keep
        // saying why it cannot play, right where the picture would be.
        const QString reason = QString::fromStdString(media::MpvLibrary::instance().error()).trimmed();
        videoHint_->setText(app_.text("engineMissing") + QStringLiteral("\n") +
                            app_.text("engineMissingBody").arg(reason));
        videoHint_->setStyleSheet(QStringLiteral("color: #e0a33e; font-size: 14px; padding: 24px;"));
    }
    videoLayout->addWidget(videoHint_);

    overlay_ = new SubtitleOverlay(stage);
    overlay_->setStyle(app_.settings().subtitle);
    overlay_->raise();

    // ---- top bar -------------------------------------------------------
    hudTop_ = new QWidget(stage);
    hudTop_->installEventFilter(this);
    hudTop_->setObjectName(QStringLiteral("HudTop"));
    hudTop_->setStyleSheet(QStringLiteral("QWidget#HudTop { background: transparent; }"));
    auto* topLayout = new QHBoxLayout(hudTop_);
    topLayout->setContentsMargins(12, 8, 12, 8);
    topLayout->setSpacing(10);

    auto* back = new IconBtn(QStringLiteral("chevL"), app_.text("back"), 18, hudTop_);
    connect(back, &QToolButton::clicked, this, &PlayerPage::exitRequested);
    topLayout->addWidget(back);

    auto* titleBox = new QVBoxLayout();
    titleBox->setSpacing(1);
    titleLabel_ = new QLabel(hudTop_);
    titleLabel_->setFont(Theme::instance().uiFont(13, QFont::DemiBold));
    titleLabel_->setStyleSheet(QStringLiteral("color:%1;").arg(Theme::hex(Theme::instance().colors().txt)));
    metaLabel_ = new QLabel(hudTop_);
    metaLabel_->setFont(Theme::instance().monoFont(9));
    metaLabel_->setStyleSheet(QStringLiteral("color:%1;").arg(Theme::hex(Theme::instance().colors().mut2)));
    titleBox->addWidget(titleLabel_);
    titleBox->addWidget(metaLabel_);
    pictureLabel_ = new QLabel(hudTop_);
    pictureLabel_->setFont(Theme::instance().monoFont(9));
    pictureLabel_->setStyleSheet(QStringLiteral("color:%1;").arg(Theme::hex(Theme::instance().colors().amber)));
    pictureLabel_->hide();
    titleBox->addWidget(pictureLabel_);
    sleepLabel_ = new QLabel(hudTop_);
    sleepLabel_->setFont(Theme::instance().monoFont(9));
    sleepLabel_->setStyleSheet(QStringLiteral("color:%1;").arg(Theme::hex(Theme::instance().colors().amber2)));
    sleepLabel_->hide();
    titleBox->addWidget(sleepLabel_);
    topLayout->addLayout(titleBox, 1);

    auto* offline = new QLabel(app_.text("offline"), hudTop_);
    offline->setFont(Theme::instance().monoFont(9));
    offline->setStyleSheet(QStringLiteral("color:%1;").arg(Theme::hex(Theme::instance().colors().amber)));
    // The short badge here and the full one in the title bar say the same thing,
    // and both carry the two network exceptions in the tooltip.
    offline->setToolTip(app_.text("offlineHint"));
    topLayout->addWidget(offline);

    auto* miniBtn = new IconBtn(QStringLiteral("mini"), app_.text("mini"), 15, hudTop_);
    connect(miniBtn, &QToolButton::clicked, this, &PlayerPage::miniRequested);
    topLayout->addWidget(miniBtn);
    auto* fullBtn = new IconBtn(QStringLiteral("expand"), app_.text("fullscreen"), 15, hudTop_);
    connect(fullBtn, &QToolButton::clicked, this, &PlayerPage::fullscreenRequested);
    topLayout->addWidget(fullBtn);

    // ---- center play ---------------------------------------------------
    centerPlay_ = new QWidget(stage);
    auto* centerLayout = new QHBoxLayout(centerPlay_);
    centerLayout->setContentsMargins(0, 0, 0, 0);
    centerLayout->addStretch(1);
    auto* bigPlay = new QPushButton(centerPlay_);
    bigPlay->setFixedSize(74, 74);
    bigPlay->setCursor(Qt::PointingHandCursor);
    bigPlay->setIcon(Icon::icon(QStringLiteral("play"), 28, Theme::instance().colors().amber));
    bigPlay->setIconSize(QSize(28, 28));
    bigPlay->setStyleSheet(QStringLiteral(
                               "QPushButton { background: rgba(0,0,0,0.55); border: 1px solid %1; }"
                               "QPushButton:hover { background: %1; }")
                               .arg(Theme::hex(Theme::instance().colors().amber)));
    connect(bigPlay, &QPushButton::clicked, this, &PlayerPage::togglePlayPause);
    centerLayout->addWidget(bigPlay, 0, Qt::AlignCenter);
    centerLayout->addStretch(1);

    // ---- bottom HUD ----------------------------------------------------
    hudBottom_ = new QWidget(stage);
    hudBottom_->installEventFilter(this);
    auto* bottomLayout = new QVBoxLayout(hudBottom_);
    bottomLayout->setContentsMargins(14, 10, 14, 8);
    bottomLayout->setSpacing(4);

    seekBar_ = new SeekBar(hudBottom_);
    seekBar_->setPreviewProvider([this](double time) -> QPixmap {
        if (currentPath_.isEmpty()) return {};
        const std::string path = app_.thumbnails().thumbnail(currentPath_.toStdString(), time, 240);
        return path.empty() ? QPixmap() : QPixmap(QString::fromStdString(path));
    });
    connect(seekBar_, &SeekBar::seekRequested, this, &PlayerPage::seekTo);
    connect(seekBar_, &SeekBar::scrubStarted, this, [this] { hudTimer_->stop(); });
    connect(seekBar_, &SeekBar::scrubFinished, this, [this] { pokeHud(); });
    // The timeline row. Everything on it is a control he uses while watching -
    // the loop, the four jumps, the chapter steps - so it sits next to the seek
    // bar and not in Settings, and every one of them is a tap. The bar below is
    // already full at a thousand pixels wide; this row had the room.
    auto* seekRow = new QHBoxLayout();
    seekRow->setSpacing(6);
    const QString chipStyle =
        QStringLiteral("QPushButton { background: rgba(0,0,0,0.35); color: %1; border: 1px solid %2;"
                       " border-radius: 4px; padding: 1px 7px; } QPushButton:hover { border-color: %1; }")
            .arg(Theme::hex(Theme::instance().colors().mut), Theme::hex(Theme::instance().colors().mut2));

    abButton_ = new QPushButton(QStringLiteral("A/B"), hudBottom_);
    abButton_->setObjectName(QStringLiteral("abButton"));
    abButton_->setCursor(Qt::PointingHandCursor);
    abButton_->setFont(Theme::instance().monoFont(9));
    abButton_->setToolTip(app_.text("abLoop"));
    connect(abButton_, &QPushButton::clicked, this, &PlayerPage::toggleAbLoop);
    seekRow->addWidget(abButton_);
    updateAbButton();

    const auto addJump = [&](const char* name, const QString& label, const char* tipKey, double seconds) {
        auto* button = new QPushButton(label, hudBottom_);
        button->setObjectName(QString::fromLatin1(name));
        button->setCursor(Qt::PointingHandCursor);
        button->setFont(Theme::instance().monoFont(9));
        button->setToolTip(app_.text(tipKey));
        button->setStyleSheet(chipStyle);
        connect(button, &QPushButton::clicked, this, [this, seconds] { jumpBy(seconds); });
        seekRow->addWidget(button);
    };
    addJump("jumpBack5", QStringLiteral("−5m"), "jumpBack5", -300.0);
    addJump("jumpBack1", QStringLiteral("−1m"), "jumpBack1", -60.0);
    addJump("jumpFwd1", QStringLiteral("+1m"), "jumpFwd1", 60.0);
    addJump("jumpFwd5", QStringLiteral("+5m"), "jumpFwd5", 300.0);

    auto* chapterPrev = new IconBtn(QStringLiteral("chevL"), app_.text("prevChapter"), 14, hudBottom_);
    chapterPrev->setObjectName(QStringLiteral("chapterPrev"));
    connect(chapterPrev, &QToolButton::clicked, this, [this] { skipChapter(-1); });
    seekRow->addWidget(chapterPrev);
    seekRow->addWidget(seekBar_, 1);
    auto* chapterNext = new IconBtn(QStringLiteral("chevR"), app_.text("nextChapter"), 14, hudBottom_);
    chapterNext->setObjectName(QStringLiteral("chapterNext"));
    connect(chapterNext, &QToolButton::clicked, this, [this] { skipChapter(1); });
    seekRow->addWidget(chapterNext);
    bottomLayout->addLayout(seekRow);

    auto* controls = new QHBoxLayout();
    controls->setSpacing(6);
    auto* prev = new IconBtn(QStringLiteral("prev"), app_.text("prev"), 16, hudBottom_);
    connect(prev, &QToolButton::clicked, this, [this] {
        if (app_.playback().back(true)) {
            const PlaybackEntry* entry = app_.playback().current();
            if (entry) playPath(QString::fromStdString(entry->path), 0.0);
        }
    });
    controls->addWidget(prev);

    auto* rew = new IconBtn(QStringLiteral("rew"), app_.text("seekBack"), 16, hudBottom_);
    connect(rew, &QToolButton::clicked, this, [this] { seekBy(-10.0); });
    controls->addWidget(rew);

    playButton_ = new QPushButton(hudBottom_);
    playButton_->setFixedSize(36, 36);
    playButton_->setCursor(Qt::PointingHandCursor);
    playButton_->setIcon(Icon::icon(QStringLiteral("play"), 16, Theme::instance().colors().ink));
    playButton_->setStyleSheet(QStringLiteral("QPushButton { background: %1; border: none; } QPushButton:hover { background: %2; }")
                                   .arg(Theme::hex(Theme::instance().colors().amber),
                                        Theme::hex(Theme::instance().colors().amber2)));
    connect(playButton_, &QPushButton::clicked, this, &PlayerPage::togglePlayPause);
    controls->addWidget(playButton_);

    auto* stopButton = new IconBtn(QStringLiteral("stop"), app_.text("stop"), 15, hudBottom_);
    stopButton->setObjectName(QStringLiteral("stopButton"));
    connect(stopButton, &QToolButton::clicked, this, &PlayerPage::stopPlayback);
    controls->addWidget(stopButton);
    auto* fwd = new IconBtn(QStringLiteral("fwd"), app_.text("seekFwd"), 16, hudBottom_);
    connect(fwd, &QToolButton::clicked, this, [this] { seekBy(10.0); });
    controls->addWidget(fwd);

    auto* next = new IconBtn(QStringLiteral("next"), app_.text("next"), 16, hudBottom_);
    connect(next, &QToolButton::clicked, this, [this] {
        if (app_.playback().advance(true)) {
            const PlaybackEntry* entry = app_.playback().current();
            if (entry) playPath(QString::fromStdString(entry->path), 0.0);
        }
    });
    controls->addWidget(next);

    timeLabel_ = new QLabel(QStringLiteral("0:00"), hudBottom_);
    timeLabel_->setFont(Theme::instance().monoFont(11));
    timeLabel_->setStyleSheet(QStringLiteral("color:%1;").arg(Theme::hex(Theme::instance().colors().amber)));
    durationLabel_ = new QLabel(QStringLiteral("/ 0:00"), hudBottom_);
    durationLabel_->setFont(Theme::instance().monoFont(11));
    durationLabel_->setStyleSheet(QStringLiteral("color:%1;").arg(Theme::hex(Theme::instance().colors().mut)));
    controls->addSpacing(8);
    controls->addWidget(timeLabel_);
    controls->addWidget(durationLabel_);
    // The zoom readout lives next to the timecodes, where there is room. In the
    // right-hand group the enhancement button overlapped it and cut the number in
    // half, which reads as a broken control rather than a zoom value.
    zoomReadout_ = new QLabel(hudBottom_);
    zoomReadout_->setFont(Theme::instance().monoFont(10));
    zoomReadout_->setStyleSheet(QStringLiteral("color:%1;").arg(Theme::hex(Theme::instance().colors().amber)));
    zoomReadout_->setMinimumWidth(56);
    zoomReadout_->hide();
    controls->addWidget(zoomReadout_);
    controls->addStretch(1);

    auto* muteBtn = new IconBtn(QStringLiteral("volume"), app_.text("mute"), 16, hudBottom_);
    connect(muteBtn, &QToolButton::clicked, this, &PlayerPage::toggleMute);
    controls->addWidget(muteBtn);
    volumeSlider_ = new QSlider(Qt::Horizontal, hudBottom_);
    volumeSlider_->setRange(0, 150);   // 100% is unity gain, 150% is a boost
    volumeSlider_->setValue(media::volumePercent(app_.settings().volume));
    volumeSlider_->setFixedWidth(96);
    volumeSlider_->setToolTip(app_.text("volumeTooltip"));
    connect(volumeSlider_, &QSlider::valueChanged, this, [this](int value) { setVolume(value / 100.0); });
    controls->addWidget(volumeSlider_);
    volumeWarn_ = new QLabel(app_.text("volumeWarnShort"), hudBottom_);
    volumeWarn_->setFont(Theme::instance().monoFont(9));
    volumeWarn_->setStyleSheet(QStringLiteral("color:%1;").arg(Theme::hex(Theme::instance().colors().amber)));
    volumeWarn_->setVisible(media::clippingRisk(app_.settings().volume));
    controls->addWidget(volumeWarn_);

    auto* speedBtn = new QPushButton(QStringLiteral("1.0×"), hudBottom_);
    speedBtn->setProperty("kind", "bare");
    speedBtn->setFont(Theme::instance().monoFont(10));
    auto* speedMenu = new QMenu(speedBtn);
    for (const double rate : {0.5, 0.75, 1.0, 1.25, 1.5, 2.0}) {
        auto* action = speedMenu->addAction(QStringLiteral("%1×").arg(rate));
        connect(action, &QAction::triggered, this, [this, rate, speedBtn] {
            app_.engine().setSpeed(rate);
            app_.settings().speed = rate;
            speedBtn->setText(QStringLiteral("%1×").arg(rate));
            queuePerFileSave();
        });
    }
    speedBtn->setMenu(speedMenu);
    controls->addWidget(speedBtn);

    auto* subsBtn = new IconBtn(QStringLiteral("subs"), app_.text("subtitles"), 16, hudBottom_);
    connect(subsBtn, &QToolButton::clicked, this, [this] { showPanel(1); });
    controls->addWidget(subsBtn);
    auto* audioBtn = new IconBtn(QStringLiteral("volume"), app_.text("audio"), 16, hudBottom_);
    connect(audioBtn, &QToolButton::clicked, this, [this] { showPanel(2); });
    controls->addWidget(audioBtn);
    auto* pictureBtn = new IconBtn(QStringLiteral("gauge"), app_.text("picture"), 16, hudBottom_);
    connect(pictureBtn, &QToolButton::clicked, this, [this] { showPanel(0); });
    controls->addWidget(pictureBtn);
    // The enhancement choice lives here, not only in Settings: the change has to
    // land on a picture he is watching, and Settings hides the picture. The label
    // says which mode is on, so a second press is never needed to find out.
    enhanceButton_ = new QPushButton(hudBottom_);
    enhanceButton_->setCursor(Qt::PointingHandCursor);
    enhanceButton_->setFont(Theme::instance().uiFont(10));
    enhanceButton_->setStyleSheet(
        QStringLiteral("QPushButton { background: rgba(0,0,0,0.35); color: %1; border: 1px solid %2;"
                       " border-radius: 4px; padding: 3px 8px; } QPushButton:hover { border-color: %1; }")
            .arg(Theme::hex(Theme::instance().colors().ink), Theme::hex(Theme::instance().colors().mut)));
    connect(enhanceButton_, &QPushButton::clicked, this, &PlayerPage::cycleEnhancement);
    controls->addWidget(enhanceButton_);
    updateEnhancementButton();
    auto* infoBtn = new IconBtn(QStringLiteral("info"), app_.text("info"), 16, hudBottom_);
    connect(infoBtn, &QToolButton::clicked, this, [this] { showPanel(3); });
    controls->addWidget(infoBtn);
    auto* vaultBtn = new IconBtn(QStringLiteral("star"), app_.text("vault"), 16, hudBottom_);
    connect(vaultBtn, &QToolButton::clicked, this, &PlayerPage::showVaultPanel);
    controls->addWidget(vaultBtn);
    auto* sleepBtn = new IconBtn(QStringLiteral("clock"), app_.text("sleepTimer"), 16, hudBottom_);
    connect(sleepBtn, &QToolButton::clicked, this, [this] { showPanel(4); });
    controls->addWidget(sleepBtn);
    auto* settingsBtn = new IconBtn(QStringLiteral("gear"), app_.text("settings"), 16, hudBottom_);
    connect(settingsBtn, &QToolButton::clicked, this, [this] { emit settingsRequested(); });
    controls->addWidget(settingsBtn);

    auto* keysBtn = new IconBtn(QStringLiteral("keyboard"), app_.text("shortcutsTitle"), 16, hudBottom_);
    connect(keysBtn, &QToolButton::clicked, this, [this] { showPanel(5); });
    controls->addWidget(keysBtn);
    auto* compareBtn = new IconBtn(QStringLiteral("columns"), app_.text("compare"), 16, hudBottom_);
    connect(compareBtn, &QToolButton::clicked, this, &PlayerPage::startCompare);
    controls->addWidget(compareBtn);

    auto* shotBtn = new IconBtn(QStringLiteral("camera"), app_.text("screenshot"), 16, hudBottom_);
    connect(shotBtn, &QToolButton::clicked, this, &PlayerPage::takeScreenshot);
    controls->addWidget(shotBtn);
    auto* cinemaBtn = new IconBtn(QStringLiteral("theatre"), app_.text("theatre"), 16, hudBottom_);
    connect(cinemaBtn, &QToolButton::clicked, this, &PlayerPage::toggleCinema);
    controls->addWidget(cinemaBtn);

    bottomLayout->addLayout(controls);

    // ---- quick settings panel -----------------------------------------
    panel_ = buildQuickPanel();
    panel_->setParent(stage);
    panel_->hide();

    // ---- enhancement countdown ----------------------------------------
    // Ten seconds over the picture he is watching, then the chain changes under
    // it. Without the wait the change lands on a moment he has already lost.
    enhanceCountdown_ = new QLabel(stage);
    enhanceCountdown_->setAlignment(Qt::AlignCenter);
    enhanceCountdown_->setFont(Theme::instance().displayFont(13, QFont::DemiBold));
    enhanceCountdown_->setStyleSheet(
        QStringLiteral("QLabel { background: rgba(0,0,0,0.78); color: %1; border: 1px solid %2;"
                       " border-radius: 10px; padding: 12px 22px; }")
            .arg(Theme::hex(Theme::instance().colors().ink), Theme::hex(Theme::instance().colors().amber)));
    enhanceCountdown_->setMinimumWidth(260);
    enhanceCountdown_->setMinimumHeight(96);
    enhanceCountdown_->hide();

    // ---- error overlay -------------------------------------------------
    errorOverlay_ = new QWidget(stage);
    errorOverlay_->setStyleSheet(QStringLiteral("background: rgba(0,0,0,0.86);"));
    auto* errorLayout = new QVBoxLayout(errorOverlay_);
    errorLayout->addStretch(1);
    auto* errorTitle = new QLabel(app_.text("failed"), errorOverlay_);
    errorTitle->setAlignment(Qt::AlignCenter);
    errorTitle->setFont(Theme::instance().displayFont(15, QFont::DemiBold));
    errorTitle->setStyleSheet(QStringLiteral("color:%1;").arg(Theme::hex(Theme::instance().colors().danger)));
    errorLabel_ = new QLabel(errorOverlay_);
    errorLabel_->setAlignment(Qt::AlignCenter);
    errorLabel_->setWordWrap(true);
    errorLabel_->setFont(Theme::instance().uiFont(12));
    errorLabel_->setStyleSheet(QStringLiteral("color:%1;").arg(Theme::hex(Theme::instance().colors().mut)));
    auto* dismiss = new Btn(app_.text("dismiss"), Btn::Default, errorOverlay_);
    connect(dismiss, &QPushButton::clicked, this, [this] { errorOverlay_->hide(); });
    auto* errorButtons = new QHBoxLayout();
    errorButtons->addStretch(1);
    errorButtons->addWidget(dismiss);
    errorButtons->addStretch(1);
    errorLayout->addWidget(errorTitle);
    errorLayout->addWidget(errorLabel_);
    errorLayout->addSpacing(12);
    errorLayout->addLayout(errorButtons);
    errorLayout->addStretch(1);
    errorOverlay_->hide();

    // hudTop_ floats over the picture and is positioned in resizeEvent. It used
    // to sit in the stage layout, and once the video widget was allowed to grow
    // the layout pushed the top bar to the bottom edge, on top of the controls.
    hudTop_->raise();
    hudBottom_->raise();
    centerPlay_->raise();
    errorOverlay_->raise();

    root->addWidget(stage, 1);

    connect(&app_, &app::Application::libraryChanged, this, [this] {
        if (currentPath_.isEmpty()) return;
        const auto record = app_.repository().findByPath(currentPath_.toStdString());
        if (record) currentMediaId_ = record->id;
    });
}

QWidget* PlayerPage::buildQuickPanel() {
    auto* panel = new QFrame(this);
    panel->setObjectName(QStringLiteral("Card"));
    panel->setFixedWidth(330);
    auto* layout = new QVBoxLayout(panel);
    layout->setContentsMargins(14, 12, 14, 12);
    layout->setSpacing(8);

    auto* header = new QHBoxLayout();
    auto* title = new QLabel(app_.text("settings"), panel);
    title->setFont(Theme::instance().monoFont(9));
    title->setStyleSheet(QStringLiteral("color:%1; letter-spacing:1.4px;").arg(Theme::hex(Theme::instance().colors().mut2)));
    header->addWidget(title);
    header->addStretch(1);
    auto* close = new IconBtn(QStringLiteral("x"), app_.text("close"), 13, panel);
    connect(close, &QToolButton::clicked, this, [this] { hidePanel(); });
    header->addWidget(close);
    layout->addLayout(header);

    panelStack_ = new QStackedWidget(panel);
    panelStack_->addWidget(buildPicturePanel());
    panelStack_->addWidget(buildSubtitlePanel());
    panelStack_->addWidget(buildAudioPanel());
    panelStack_->addWidget(buildInfoPanel());
    panelStack_->addWidget(buildSleepPanel());
    panelStack_->addWidget(buildShortcutsPanel());
    panelStack_->addWidget(buildVaultPanel());
    layout->addWidget(panelStack_, 1);
    return panel;
}

QWidget* PlayerPage::buildPicturePanel() {
    auto* page = new QWidget(this);
    picturePanel_ = page;
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(6);
    layout->addWidget(new SectionHead(app_.text("picture"), app_.text("enhancements")));

    // The three quality modes, by name and one tap each. They existed only as a
    // cycling button whose label was cut off to "hance: O" in a narrow window,
    // which is why he said they were not in the app at all: a control he cannot
    // read is not a control. The row says which one is on.
    auto* qualityRow = new QHBoxLayout();
    auto* qualityTitle = new QLabel(app_.text("shaderMode"), page);
    qualityTitle->setFont(Theme::instance().uiFont(11));
    qualityRow->addWidget(qualityTitle);
    qualityRow->addStretch(1);
    struct ModeChoice {
        const char* key;
        const char* object;
        const char* text;
    };
    for (const ModeChoice& choice : {ModeChoice{"off", "modeOff", "shaderShortOff"},
                                     ModeChoice{"light", "modeLight", "shaderShortLight"},
                                     ModeChoice{"anime", "modeAnime", "shaderShortAnime"},
                                     ModeChoice{"live", "modeLive", "shaderShortLive"}}) {
        auto* button = new Btn(app_.text(choice.text), Btn::Bare, page);
        button->setObjectName(QString::fromLatin1(choice.object));
        button->setCursor(Qt::PointingHandCursor);
        const std::string mode = choice.key;
        connect(button, &QPushButton::clicked, this, [this, mode] { setEnhancementMode(mode); });
        modeButtons_.push_back(button);
        qualityRow->addWidget(button);
    }
    layout->addLayout(qualityRow);
    updateQualityRow();

    auto addKnob = [&](const QString& label, double min, double max, double value, bool on,
                       std::function<void(double, bool)> apply) {
        auto* row = new KnobRow(label, min, max, value, {}, page);
        row->setEnabledKnob(on);
        connect(row, &KnobRow::valueChanged, this, [apply, row](double v) { apply(v, row->knobEnabled()); });
        connect(row, &KnobRow::toggled, this, [this, apply, row](bool enabled) {
            apply(row->value(), enabled);
            // A toggle is one tap, not a drag: it lands now instead of on the timer.
            if (pictureCoalesce_ && pictureCoalesce_->isActive()) {
                pictureCoalesce_->stop();
                applyPictureNow();
            }
        });
        layout->addWidget(row);
    };

    const auto& effects = app_.settings().effects;
    addKnob(app_.text("sharpen"), 0, 100, effects.sharpen.value, effects.sharpen.enabled,
            [this](double v, bool on) { app_.settings().effects.sharpen = {on, v}; applyPictureSoon(); });
    addKnob(app_.text("denoise"), 0, 100, effects.denoise.value, effects.denoise.enabled,
            [this](double v, bool on) { app_.settings().effects.denoise = {on, v}; applyPictureSoon(); });
    addKnob(app_.text("deband"), 0, 100, effects.deband.value, effects.deband.enabled,
            [this](double v, bool on) { app_.settings().effects.deband = {on, v}; applyPictureSoon(); });
    addKnob(app_.text("brightness"), -100, 100, effects.brightness.value, effects.brightness.enabled,
            [this](double v, bool on) { app_.settings().effects.brightness = {on, v}; applyPictureSoon(); });
    addKnob(app_.text("contrast"), -100, 100, effects.contrast.value, effects.contrast.enabled,
            [this](double v, bool on) { app_.settings().effects.contrast = {on, v}; applyPictureSoon(); });
    addKnob(app_.text("saturation"), -100, 100, effects.saturation.value, effects.saturation.enabled,
            [this](double v, bool on) { app_.settings().effects.saturation = {on, v}; applyPictureSoon(); });
    addKnob(app_.text("gamma"), -100, 100, effects.gamma.value, effects.gamma.enabled,
            [this](double v, bool on) { app_.settings().effects.gamma = {on, v}; applyPictureSoon(); });

    // Zoom with a tap, not only with chords: the factor sits here with a minus
    // and a plus, the fit cycle is four words rather than a letter, and the pan
    // arrows only exist while the picture is zoomed in.
    auto* zoomRow = new QHBoxLayout();
    auto* zoomTitle = new QLabel(app_.text("zoom"), page);
    zoomTitle->setFont(Theme::instance().uiFont(11));
    zoomRow->addWidget(zoomTitle);
    zoomRow->addStretch(1);
    auto* zoomOut = new Btn(QStringLiteral("−"), Btn::Bare, page);
    zoomOut->setObjectName(QStringLiteral("zoomOut"));
    zoomOut->setFixedWidth(38);
    connect(zoomOut, &QPushButton::clicked, this, [this] { nudgeZoom(-0.1); });
    zoomRow->addWidget(zoomOut);
    zoomLabel_ = new QLabel(page);
    zoomLabel_->setFont(Theme::instance().monoFont(11));
    zoomLabel_->setAlignment(Qt::AlignCenter);
    zoomLabel_->setFixedWidth(64);
    zoomRow->addWidget(zoomLabel_);
    auto* zoomIn = new Btn(QStringLiteral("+"), Btn::Bare, page);
    zoomIn->setObjectName(QStringLiteral("zoomIn"));
    zoomIn->setFixedWidth(38);
    connect(zoomIn, &QPushButton::clicked, this, [this] { nudgeZoom(0.1); });
    zoomRow->addWidget(zoomIn);
    layout->addLayout(zoomRow);

    // Frame stepping lives on the picture and only while it is paused: stepping
    // a frame during playback is meaningless, and a button that does nothing
    // reads as broken. Two taps, no key.
    frameRow_ = new QWidget(page);
    auto* frameLayout = new QHBoxLayout(frameRow_);
    frameLayout->setContentsMargins(0, 0, 0, 0);
    frameLayout->setSpacing(4);
    auto* frameTitle = new QLabel(app_.text("frameStep"), frameRow_);
    frameTitle->setFont(Theme::instance().uiFont(11));
    frameLayout->addWidget(frameTitle);
    frameLayout->addStretch(1);
    auto* frameBack = new Btn(QStringLiteral("−1"), Btn::Bare, frameRow_);
    frameBack_ = frameBack;
    frameBack->setObjectName(QStringLiteral("frameBack"));
    frameBack->setFixedWidth(46);
    frameBack->setToolTip(app_.text("frameBack"));
    connect(frameBack, &QPushButton::clicked, this, [this] { stepFrame(-1); });
    frameLayout->addWidget(frameBack);
    auto* frameFwd = new Btn(QStringLiteral("+1"), Btn::Bare, frameRow_);
    frameFwd_ = frameFwd;
    frameFwd->setObjectName(QStringLiteral("frameFwd"));
    frameFwd->setFixedWidth(46);
    frameFwd->setToolTip(app_.text("frameFwd"));
    connect(frameFwd, &QPushButton::clicked, this, [this] { stepFrame(1); });
    frameLayout->addWidget(frameFwd);
    layout->addWidget(frameRow_);
    frameRow_->hide();

    auto* fitRow = new QHBoxLayout();
    fitRow->setSpacing(4);
    struct FitChoice {
        const char* key;
        FitMode mode;
    };
    for (const FitChoice& entry : {FitChoice{"fitScreen", FitMode::Contain}, FitChoice{"fillScreen", FitMode::Cover},
                                   FitChoice{"stretch", FitMode::Stretch}, FitChoice{"original", FitMode::Original}}) {
        auto* button = new Btn(app_.text(entry.key), Btn::Bare, page);
        const FitMode mode = entry.mode;
        connect(button, &QPushButton::clicked, this, [this, mode] { setFitFromPanel(mode); });
        fitRow->addWidget(button);
    }
    layout->addLayout(fitRow);

    panRow_ = new QWidget(page);
    auto* panLayout = new QHBoxLayout(panRow_);
    panLayout->setContentsMargins(0, 0, 0, 0);
    panLayout->setSpacing(4);
    for (const auto& entry : {std::make_pair(QStringLiteral("←"), QPointF(-0.1, 0.0)),
                              std::make_pair(QStringLiteral("→"), QPointF(0.1, 0.0)),
                              std::make_pair(QStringLiteral("↑"), QPointF(0.0, 0.1)),
                              std::make_pair(QStringLiteral("↓"), QPointF(0.0, -0.1))}) {
        auto* button = new Btn(entry.first, Btn::Bare, panRow_);
        const QPointF step = entry.second;
        connect(button, &QPushButton::clicked, this, [this, step] { panBy(step.x(), step.y()); });
        panLayout->addWidget(button);
    }
    layout->addWidget(panRow_);

    layout->addStretch(1);
    auto* adaptive = new QLabel(page);
    adaptive->setWordWrap(true);
    adaptive->setFont(Theme::instance().uiFont(11));
    adaptive->setStyleSheet(QStringLiteral("color:%1;").arg(Theme::hex(Theme::instance().colors().mut2)));
    adaptive->setText(app_.text("autoPictureNote"));
    layout->addWidget(adaptive);
    updateZoomControls();
    return page;
}

QWidget* PlayerPage::buildSubtitlePanel() {
    auto* page = new QWidget(this);
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(6);
    layout->addWidget(new SectionHead(app_.text("subtitles"), app_.text("subDelay")));

    auto* load = new Btn(app_.text("loadSub"), Btn::Default, page);
    connect(load, &QPushButton::clicked, this, [this] {
        const QString path = QFileDialog::getOpenFileName(this, app_.text("loadSub"), {},
                                                          QStringLiteral("Subtitles (*.srt *.ass *.ssa *.vtt)"));
        if (path.isEmpty()) return;
        int trackId = -1;
        std::string error;
        if (app_.engine().addSubtitleFile(path.toStdString(), {}, trackId, error)) {
            auto parsed = sub::parseFile(path.toStdString());
            if (parsed) {
                primaryCues_ = parsed.value().cues;
                overlay_->setPrimaryTrack(primaryCues_, subtitleDelay_);
                emit toastRequested(app_.text("subFound"), QFileInfo(path).fileName(), false);
            }
        } else {
            emit toastRequested(app_.text("failed"), QString::fromStdString(error), true);
        }
    });
    layout->addWidget(load);

    auto addKnob = [&](const QString& label, double min, double max, double value,
                       std::function<void(double)> apply) {
        auto* row = new KnobRow(label, min, max, value, {}, page);
        connect(row, &KnobRow::valueChanged, this, [apply](double v) { apply(v); });
        layout->addWidget(row);
    };
    addKnob(app_.text("subSize"), 12, 120, app_.settings().subtitle.size, [this](double v) {
        app_.settings().subtitle.size = static_cast<int>(v);
        applySubtitleStyle();
    });
    addKnob(app_.text("subOutline"), 0, 8, app_.settings().subtitle.outline, [this](double v) {
        app_.settings().subtitle.outline = static_cast<int>(v);
        applySubtitleStyle();
    });
    addKnob(app_.text("subDelay"), -20, 20, app_.settings().subtitle.delaySec, [this](double v) {
        subtitleDelay_ = v;
        app_.settings().subtitle.delaySec = v;
        app_.engine().setSubtitleDelay(v);
        overlay_->setPrimaryTrack(primaryCues_, subtitleDelay_);
        overlay_->setSecondaryTrack(secondaryCues_, subtitleDelay_);
    });
    addKnob(app_.text("subPosition"), 0, 300, app_.settings().subtitle.offset, [this](double v) {
        app_.settings().subtitle.offset = static_cast<int>(v);
        applySubtitleStyle();
    });

    auto* dirRow = new QHBoxLayout();
    dirRow->addWidget(new QLabel(app_.text("subDir"), page));
    auto* autoBtn = new Chip(QStringLiteral("Auto"), page);
    auto* rtlBtn = new Chip(QStringLiteral("RTL"), page);
    auto* ltrBtn = new Chip(QStringLiteral("LTR"), page);
    autoBtn->setChecked(app_.settings().subtitle.direction == "auto");
    rtlBtn->setChecked(app_.settings().subtitle.direction == "rtl");
    ltrBtn->setChecked(app_.settings().subtitle.direction == "ltr");
    for (auto* chip : {autoBtn, rtlBtn, ltrBtn}) {
        dirRow->addWidget(chip);
        connect(chip, &QPushButton::clicked, this, [this, chip, autoBtn, rtlBtn, ltrBtn] {
            autoBtn->setChecked(chip == autoBtn);
            rtlBtn->setChecked(chip == rtlBtn);
            ltrBtn->setChecked(chip == ltrBtn);
            app_.settings().subtitle.direction = chip == autoBtn ? "auto" : chip == rtlBtn ? "rtl" : "ltr";
            applySubtitleStyle();
        });
    }
    dirRow->addStretch(1);
    layout->addLayout(dirRow);

    auto* secondary = new Btn(app_.text("secondSubtitle"), Btn::Default, page);
    secondary->setToolTip(QStringLiteral("Show a second subtitle track under the first"));
    connect(secondary, &QPushButton::clicked, this, [this] {
        const auto subtitleTracks = tracks_;
        int count = 0;
        for (const auto& track : subtitleTracks) {
            if (track.type != TrackType::Subtitle) continue;
            ++count;
        }
        if (count < 2) {
            emit toastRequested(app_.text("subNone"), app_.text("loadSub"), true);
            return;
        }
        // Pick the first subtitle track that is not the active one.
        int activeId = -1;
        for (const auto& track : subtitleTracks) {
            if (track.type == TrackType::Subtitle && track.selected) activeId = track.id;
        }
        for (const auto& track : subtitleTracks) {
            if (track.type == TrackType::Subtitle && track.id != activeId) {
                app_.engine().setSecondarySubtitle(track.id);
                emit toastRequested(app_.text("subtitles"), QStringLiteral("%1 + %2").arg(track.lang.c_str(), track.title.c_str()), false);
                break;
            }
        }
    });
    layout->addWidget(secondary);
    layout->addStretch(1);
    return page;
}

QWidget* PlayerPage::buildAudioPanel() {
    auto* page = new QWidget(this);
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(6);
    layout->addWidget(new SectionHead(app_.text("audio"), app_.text("analyzer")));
    spectrumWidget_ = new SpectrumWidget(page);
    layout->addWidget(spectrumWidget_);
    layout->addWidget(new SectionHead(app_.text("audio"), app_.text("audioTrack")));

    auto* trackList = new QVBoxLayout();
    for (const auto& track : tracks_) {
        if (track.type != TrackType::Audio) continue;
        auto* button = new Btn(QStringLiteral("%1 · %2").arg(QString::fromStdString(track.lang),
                                                             QString::fromStdString(track.title)),
                               track.selected ? Btn::Primary : Btn::Default, page);
        connect(button, &QPushButton::clicked, this, [this, track] { app_.engine().setAudioTrack(track.id); });
        trackList->addWidget(button);
    }
    layout->addLayout(trackList);

    auto* delay = new KnobRow(app_.text("audioDelay"), -5, 5, app_.settings().audioDelaySec, "s", page);
    connect(delay, &KnobRow::valueChanged, this, [this](double v) {
        app_.settings().audioDelaySec = v;
        AudioSettings audio;
        audio.volume = app_.settings().volume;
        audio.muted = app_.settings().muted;
        audio.speed = app_.settings().speed;
        audio.audioDelaySec = v;
        audio.eq = app_.settings().eq;
        audio.bassDb = app_.settings().bassDb;
        audio.trebleDb = app_.settings().trebleDb;
        audio.normalize = app_.settings().normalize;
        audio.dialogueBoost = app_.settings().dialogueBoost;
        app_.engine().setAudioSettings(audio);
    });
    layout->addWidget(delay);

    auto* passRow = new QWidget(page);
    auto* passLayout = new QHBoxLayout(passRow);
    passLayout->setContentsMargins(0, 6, 0, 6);
    auto* passLabel = new QLabel(app_.text("passthrough"), passRow);
    passLabel->setFont(Theme::instance().uiFont(11));
    passLabel->setWordWrap(true);
    auto* passToggle = new Toggle(app_.settings().audioPassthrough, passRow);
    connect(passToggle, &QPushButton::toggled, this, [this](bool on) {
        app_.settings().audioPassthrough = on;
        app_.saveSettings();
        app_.applyAudioSettings();
    });
    passLayout->addWidget(passLabel, 1);
    passLayout->addWidget(passToggle);
    layout->addWidget(passRow);

    layout->addStretch(1);
    return page;
}

QWidget* PlayerPage::buildInfoPanel() {
    auto* page = new QWidget(this);
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(4);
    layout->addWidget(new SectionHead(app_.text("info"), app_.text("measured")));

    auto* grid = new QGridLayout();
    grid->setHorizontalSpacing(10);
    grid->setVerticalSpacing(3);
    int row = 0;
    auto add = [&](const QString& key, const QString& value) {
        auto* k = new QLabel(key, page);
        k->setFont(Theme::instance().uiFont(11));
        k->setStyleSheet(QStringLiteral("color:%1;").arg(Theme::hex(Theme::instance().colors().mut)));
        auto* v = new QLabel(value, page);
        v->setFont(Theme::instance().monoFont(11));
        v->setStyleSheet(QStringLiteral("color:%1;").arg(Theme::hex(Theme::instance().colors().txt)));
        grid->addWidget(k, row, 0);
        grid->addWidget(v, row, 1);
        ++row;
    };
    // These are kept and updated from the snapshot: built once in the constructor
    // they said 0x0 and 0:00 forever, telling him there was no file while he was
    // watching one.
    add(app_.text("file"), QFileInfo(currentPath_).fileName());
    infoFile_ = qobject_cast<QLabel*>(grid->itemAtPosition(row - 1, 1)->widget());
    add(app_.text("resolution"), QStringLiteral("%1×%2").arg(snapshot_.width).arg(snapshot_.height));
    infoRes_ = qobject_cast<QLabel*>(grid->itemAtPosition(row - 1, 1)->widget());
    add(app_.text("fps"), QString::number(snapshot_.fps, 'f', 3));
    infoFps_ = qobject_cast<QLabel*>(grid->itemAtPosition(row - 1, 1)->widget());
    add(app_.text("duration"), formatTime(snapshot_.durationSec));
    infoDur_ = qobject_cast<QLabel*>(grid->itemAtPosition(row - 1, 1)->widget());
    add(app_.text("decoder"), QString::fromStdString(media::HwDecPolicy::describe(snapshot_.hwdecActive)));
    add(app_.text("dropped"), QString::number(snapshot_.droppedFrames));
    add(app_.text("engine"), QString::fromStdString(app_.engine().backendName()));
    layout->addLayout(grid);
    auto* passportButton = new Btn(app_.text("passport"), Btn::Default, page);
    connect(passportButton, &QPushButton::clicked, this, &PlayerPage::showPassport);
    layout->addWidget(passportButton);
    auto* barsButton = new Btn(app_.text("detectBars"), Btn::Bare, page);
    connect(barsButton, &QPushButton::clicked, this, &PlayerPage::detectBlackBars);
    layout->addWidget(barsButton);
    auto* barsToggle = new Toggle(app_.settings().autoCropBars, page);
    connect(barsToggle, &QPushButton::toggled, this, [this](bool on) {
        app_.settings().autoCropBars = on;
        app_.saveSettings();
    });
    auto* barsRow = new QWidget(page);
    auto* barsLayout = new QHBoxLayout(barsRow);
    barsLayout->setContentsMargins(0, 4, 0, 4);
    auto* barsLabel = new QLabel(app_.text("barsOnOpen"), barsRow);
    barsLabel->setFont(Theme::instance().uiFont(11));
    barsLabel->setWordWrap(true);
    barsLayout->addWidget(barsLabel, 1);
    barsLayout->addWidget(barsToggle);
    layout->addWidget(barsRow);
    layout->addStretch(1);
    return page;
}

void PlayerPage::showPanel(int index) {
    if (!panel_) return;
    panelStack_->setCurrentIndex(index);
    panel_->show();
    panel_->raise();
    // The panel stops above the seek row. It used to reach down over the top of
    // the HUD, and once the seek row carried the loop, the jumps and the chapter
    // steps, an open panel covered the right-hand end of it - the next-chapter
    // button was behind the panel while the panel was open.
    panel_->setGeometry(width() - 344, 54, 330, height() - 200);
}

void PlayerPage::hidePanel() {
    if (panel_) panel_->hide();
}

QWidget* PlayerPage::buildVaultPanel() {
    auto* page = new QWidget(this);
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(6);
    layout->addWidget(new SectionHead(app_.text("vault"), app_.text("vaultHint")));

    vaultList_ = new QListWidget(page);
    vaultList_->setFixedHeight(190);
    connect(vaultList_, &QListWidget::itemActivated, this, [this](QListWidgetItem* item) {
        if (!item) return;
        const int row = vaultList_->row(item);
        if (row >= 0 && row < static_cast<int>(vault_.items().size())) {
            seekTo(vault_.items()[static_cast<size_t>(row)].positionSec);
            hidePanel();
        }
    });
    layout->addWidget(vaultList_);

    auto* add = new Btn(app_.text("vaultAdd"), Btn::Primary, page);
    connect(add, &QPushButton::clicked, this, &PlayerPage::addBookmarkHere);
    layout->addWidget(add);

    auto* remove = new Btn(app_.text("vaultRemove"), Btn::Bare, page);
    connect(remove, &QPushButton::clicked, this, [this] {
        QListWidgetItem* item = vaultList_ ? vaultList_->currentItem() : nullptr;
        if (!item) return;
        const int row = vaultList_->row(item);
        if (row < 0 || row >= static_cast<int>(vault_.items().size())) return;
        const int64_t id = vault_.items()[static_cast<size_t>(row)].id;
        app_.repository().removeBookmark(id);
        vault_.remove(id);
        refreshVault();
    });
    layout->addWidget(remove);

    auto* exportButton = new Btn(app_.text("vaultExport"), Btn::Bare, page);
    connect(exportButton, &QPushButton::clicked, this, &PlayerPage::exportVault);
    layout->addWidget(exportButton);

    auto* note = new QLabel(app_.text("vaultNote"), page);
    note->setWordWrap(true);
    note->setFont(Theme::instance().uiFont(10));
    note->setStyleSheet(QStringLiteral("color:%1;").arg(Theme::hex(Theme::instance().colors().mut)));
    layout->addWidget(note);
    layout->addStretch(1);
    return page;
}

void PlayerPage::refreshVault() {
    if (!vaultList_) return;
    vaultList_->clear();
    vaultLabels_.clear();
    for (const auto& bookmark : vault_.items()) {
        const int total = static_cast<int>(bookmark.positionSec);
        const QString stamp = QStringLiteral("%1:%2").arg(total / 60).arg(total % 60, 2, 10, QLatin1Char('0'));
        vaultList_->addItem(QStringLiteral("%1  %2").arg(stamp, QString::fromStdString(bookmark.note)));
    }
}

void PlayerPage::addBookmarkHere() {
    if (currentPath_.isEmpty() || currentMediaId_ == 0) {
        emit toastRequested(app_.text("vault"), app_.text("vaultNeedFile"), true);
        return;
    }
    const double position = snapshot_.positionSec;
    QString note;
    QDialog dialog(this);
    dialog.setWindowTitle(app_.text("vaultAdd"));
    auto* layout = new QVBoxLayout(&dialog);
    auto* label = new QLabel(app_.text("vaultNoteLabel"), &dialog);
    layout->addWidget(label);
    auto* edit = new QLineEdit(&dialog);
    layout->addWidget(edit);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    layout->addWidget(buttons);
    if (dialog.exec() != QDialog::Accepted) return;
    note = edit->text().trimmed();
    if (note.isEmpty()) note = app_.text("vaultDefaultNote");

    const std::string thumb = app_.thumbnails().thumbnail(currentPath_.toStdString(), position, 240);
    const int64_t id = app_.repository().addBookmark(currentMediaId_, currentPath_.toStdString(), position,
                                                     note.toStdString(), thumb);
    if (id == 0) {
        emit toastRequested(app_.text("vault"), app_.text("failed"), true);
        return;
    }
    library::Bookmark bookmark;
    bookmark.id = id;
    bookmark.mediaId = currentMediaId_;
    bookmark.path = currentPath_.toStdString();
    bookmark.positionSec = position;
    bookmark.note = note.toStdString();
    bookmark.thumbPath = thumb;
    vault_.add(bookmark);
    refreshVault();
    emit toastRequested(app_.text("vault"), note, false);
}

void PlayerPage::exportVault() {
    if (vault_.size() == 0) {
        emit toastRequested(app_.text("vault"), app_.text("vaultEmpty"), true);
        return;
    }
    const QString target = QFileDialog::getSaveFileName(this, app_.text("vaultExport"), title_ + QStringLiteral("-vault.txt"));
    if (target.isEmpty()) return;
    const std::string text = library::exportBookmarks(vault_.items(), title_.toStdString());
    std::string error;
    if (!fs::writeFileAtomic(target.toStdString(), text)) {
        emit toastRequested(app_.text("vault"), app_.text("failed"), true);
        return;
    }
    emit toastRequested(app_.text("vaultExport"), target, false);
}

void PlayerPage::showVaultPanel() {
    vault_.set(app_.repository().bookmarks(currentMediaId_));
    refreshVault();
    showPanel(6);
}

void PlayerPage::showPassport() {
    if (currentPath_.isEmpty()) {
        emit toastRequested(app_.text("passport"), app_.text("noVideo"), true);
        return;
    }
    MediaInfo info;
    if (const auto probed = app_.probe().probe(currentPath_.toStdString()); probed.ok) {
        info = probed.info;
    } else if (const auto record = app_.repository().findByPath(currentPath_.toStdString())) {
        info.width = record->width;
        info.height = record->height;
        info.fps = record->fps;
        info.durationSec = record->duration;
        info.videoCodec = record->videoCodec;
        info.audioCodec = record->audioCodec;
        info.container = record->container;
        info.sizeBytes = record->size;
    }
    media::PassportContext context;
    if (auto* display = screen()) context.displayHeight = display->geometry().height();
    context.hardwareDecode = snapshot_.hwdecActive != "no" && !snapshot_.hwdecActive.empty();
    context.softwareRendering = QCoreApplication::testAttribute(Qt::AA_UseSoftwareOpenGL);
    const auto passport = media::buildPassport(info, context);

    const std::string folder = app_.paths().dataDir + "/passports";
    std::error_code error;
    std::filesystem::create_directories(folder, error);
    const std::string file = folder + "/" + std::to_string(currentMediaId_) + ".txt";
    fs::writeFileAtomic(file, passport.toText());

    QDialog dialog(this);
    dialog.setWindowTitle(app_.text("passport"));
    dialog.resize(560, 480);
    auto* layout = new QVBoxLayout(&dialog);
    auto* text = new QPlainTextEdit(&dialog);
    text->setReadOnly(true);
    text->setFont(Theme::instance().monoFont(10));
    text->setPlainText(QString::fromStdString(passport.toText()));
    layout->addWidget(text);
    auto* saved = new QLabel(app_.text("passportSaved").arg(QString::fromStdString(file)), &dialog);
    saved->setFont(Theme::instance().uiFont(10));
    saved->setStyleSheet(QStringLiteral("color:%1;").arg(Theme::hex(Theme::instance().colors().mut)));
    saved->setWordWrap(true);
    layout->addWidget(saved);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close, &dialog);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    layout->addWidget(buttons);
    dialog.exec();
}

void PlayerPage::detectBlackBars() {
    if (currentPath_.isEmpty()) return;
    const QString ffmpeg = QString::fromStdString(findExecutable("ffmpeg", fs::executableDir()));
    if (ffmpeg.isEmpty()) return;
    QProcess process(this);
    process.setProcessChannelMode(QProcess::MergedChannels);
    process.start(ffmpeg, {QStringLiteral("-hide_banner"), QStringLiteral("-ss"), QStringLiteral("60"),
                           QStringLiteral("-t"), QStringLiteral("20"), QStringLiteral("-i"), currentPath_,
                           QStringLiteral("-vf"), QStringLiteral("cropdetect=24:2:0"), QStringLiteral("-f"),
                           QStringLiteral("null"), QStringLiteral("-")});
    if (!process.waitForFinished(30000)) {
        process.kill();
        emit toastRequested(app_.text("detectBars"), app_.text("failed"), true);
        return;
    }
    const auto crop = media::parseCropdetect(QString::fromUtf8(process.readAllStandardOutput()).toStdString());
    if (!crop.valid()) {
        emit toastRequested(app_.text("detectBars"), app_.text("barsNone"), false);
        return;
    }
    if (!media::barsWorthCropping(crop, snapshot_.height > 0 ? snapshot_.height : crop.height)) {
        emit toastRequested(app_.text("detectBars"), app_.text("barsNone"), false);
        return;
    }
    const QString spec = QStringLiteral("%1x%2+%3+%4")
                             .arg(crop.width)
                             .arg(crop.height)
                             .arg(crop.x)
                             .arg(crop.y);
    std::string propertyError;
    if (!app_.engine().setProperty("video-crop", spec.toStdString(), propertyError)) {
        emit toastRequested(app_.text("detectBars"), QString::fromStdString(propertyError), true);
        return;
    }
    emit toastRequested(app_.text("detectBars"), spec, false);
}

QWidget* PlayerPage::buildSleepPanel() {
    auto* page = new QWidget(this);
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(6);
    layout->addWidget(new SectionHead(app_.text("sleepTimer"), app_.text("sleepHint")));

    auto* status = new QLabel(page);
    status->setFont(Theme::instance().monoFont(10));
    status->setStyleSheet(QStringLiteral("color:%1;").arg(Theme::hex(Theme::instance().colors().amber)));
    status->setWordWrap(true);
    layout->addWidget(status);

    auto* grid = new QGridLayout();
    grid->setHorizontalSpacing(6);
    grid->setVerticalSpacing(6);
    int index = 0;
    for (const int minutes : {15, 30, 45, 60, 90, 120}) {
        auto* button = new Btn(QStringLiteral("%1 %2").arg(minutes).arg(app_.text("minutes")), Btn::Bare, page);
        connect(button, &QPushButton::clicked, this, [this, minutes] { startSleepTimer(minutes); });
        grid->addWidget(button, index / 3, index % 3);
        ++index;
    }
    layout->addLayout(grid);

    auto* actionLabel = new QLabel(app_.text("sleepAction"), page);
    actionLabel->setFont(Theme::instance().uiFont(11));
    layout->addWidget(actionLabel);
    sleepActionBox_ = new QComboBox(page);
    sleepActionBox_->addItem(app_.text("sleepStop"), static_cast<int>(media::SleepAction::StopPlayback));
    sleepActionBox_->addItem(app_.text("sleepSleep"), static_cast<int>(media::SleepAction::SleepComputer));
    sleepActionBox_->addItem(app_.text("sleepShutdown"), static_cast<int>(media::SleepAction::ShutDown));
    const auto stored = app_.settings().sleepAction;
    const auto storedAction = stored == "sleep" ? media::SleepAction::SleepComputer
                              : stored == "shutdown" ? media::SleepAction::ShutDown
                                                     : media::SleepAction::StopPlayback;
    sleepActionBox_->setCurrentIndex(std::max(0, sleepActionBox_->findData(static_cast<int>(storedAction))));
    connect(sleepActionBox_, &QComboBox::currentIndexChanged, this, [this] {
        const auto action = static_cast<media::SleepAction>(sleepActionBox_->currentData().toInt());
        app_.settings().sleepAction = action == media::SleepAction::SleepComputer ? "sleep"
                                       : action == media::SleepAction::ShutDown ? "shutdown"
                                                                                : "stop";
        app_.saveSettings();
    });
    layout->addWidget(sleepActionBox_);

    auto* cancel = new Btn(app_.text("sleepCancel"), Btn::Bare, page);
    connect(cancel, &QPushButton::clicked, this, [this] { cancelSleepTimer(); });
    layout->addWidget(cancel);

    auto* note = new QLabel(app_.text("sleepNote"), page);
    note->setWordWrap(true);
    note->setFont(Theme::instance().uiFont(10));
    note->setStyleSheet(QStringLiteral("color:%1;").arg(Theme::hex(Theme::instance().colors().mut)));
    layout->addWidget(note);
    layout->addStretch(1);

    sleepPanelStatus_ = status;
    updateSleepLabel();
    return page;
}

QWidget* PlayerPage::buildShortcutsPanel() {
    auto* page = new QWidget(this);
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(4);
    layout->addWidget(new SectionHead(app_.text("shortcutsTitle"), app_.text("shortcutsHint2")));

    auto* grid = new QGridLayout();
    grid->setHorizontalSpacing(10);
    grid->setVerticalSpacing(3);
    int row = 0;
    const auto addRow = [&](const QString& label, const QString& keys) {
        auto* name = new QLabel(label, page);
        name->setFont(Theme::instance().uiFont(11));
        name->setStyleSheet(QStringLiteral("color:%1;").arg(Theme::hex(Theme::instance().colors().txt)));
        auto* value = new QLabel(keys, page);
        value->setFont(Theme::instance().monoFont(10));
        value->setStyleSheet(QStringLiteral("color:%1;").arg(Theme::hex(Theme::instance().colors().amber)));
        grid->addWidget(name, row, 0);
        grid->addWidget(value, row, 1);
        ++row;
    };
    const auto addHeading = [&](const QString& title) {
        auto* head = new QLabel(title, page);
        head->setFont(Theme::instance().monoFont(9));
        head->setStyleSheet(QStringLiteral("color:%1; letter-spacing:1.2px;").arg(Theme::hex(Theme::instance().colors().mut2)));
        grid->addWidget(head, row, 0, 1, 2);
        ++row;
    };
    // Grouped, because he will read this once: thirty lines in the order they
    // were written is a wall, and a wall is closed before it is read.
    const std::vector<std::pair<QString, std::vector<std::string>>> groups = {
        {app_.text("playback"),
         {"playPause", "stop", "speedUp", "speedDown", "mini", "fullscreen", "theatre", "cinema"}},
        {app_.text("search"),
         {"seekBack", "seekFwd", "prev", "next", "frameBack", "frameFwd", "ab"}},
        {app_.text("subtitles"), {"subs", "cycleSubs", "loadSub"}},
        {app_.text("audio"), {"volUp", "volDown", "mute", "cycleAudio", "nightMode"}},
        {app_.text("picture"),
         {"compare", "info", "screenshot", "alwaysOnTop", "sleep", "open", "shortcuts"}},
    };
    for (const auto& group : groups) {
        bool heading = false;
        for (const auto& action : group.second) {
            const std::string keys = app_.settings().shortcutFor(action);
            if (keys.empty()) continue;
            if (!heading) {
                addHeading(group.first);
                heading = true;
            }
            addRow(app_.text(("key_" + action).c_str()), QString::fromStdString(keys));
        }
    }
    // The keys that are not remappable, which is most of the new ones: they are
    // listed here so they can be found, even though they are fixed.
    addHeading(app_.text("enhancements"));
    addRow(app_.text("enhanceShort"), QStringLiteral("E"));
    addRow(app_.text("zoom"), QStringLiteral("Ctrl + = / -  ·  Ctrl + wheel"));
    addRow(app_.text("zoom"), QStringLiteral("Ctrl + 0  ") + app_.text("reset"));
    addRow(app_.text("scaling"), QStringLiteral("X"));
    addRow(app_.text("chapters"), QStringLiteral("PgUp / PgDn"));
    addRow(app_.text("subDelay"), QStringLiteral("H / G"));
    addRow(app_.text("skipIntro"), QStringLiteral("O"));
    addRow(app_.text("picture"), QStringLiteral("Q"));
    addRow(app_.text("seekFwd"), QStringLiteral("Shift + arrows (1 min)  ·  Ctrl + arrows (5 min)"));
    addRow(app_.text("volume"), QStringLiteral("wheel  ·  Shift + wheel = seek"));
    layout->addLayout(grid);
    auto* note = new QLabel(app_.text("shortcutsHint"), page);
    note->setWordWrap(true);
    note->setFont(Theme::instance().uiFont(10));
    note->setStyleSheet(QStringLiteral("color:%1;").arg(Theme::hex(Theme::instance().colors().mut)));
    layout->addWidget(note);
    layout->addStretch(1);
    return page;
}

void PlayerPage::startSleepTimer(int minutes) {
    const auto action = static_cast<media::SleepAction>(
        sleepActionBox_ ? sleepActionBox_->currentData().toInt() : static_cast<int>(media::SleepAction::StopPlayback));
    sleepTimer_.start(minutes, action);
    app_.settings().sleepTimerMinutes = media::SleepTimer::clampMinutes(minutes);
    app_.saveSettings();
    if (sleepTick_ && !sleepTick_->isActive()) sleepTick_->start();
    updateSleepLabel();
    emit toastRequested(app_.text("sleepTimer"), QString::fromStdString(sleepTimer_.countdown()), false);
}

void PlayerPage::cancelSleepTimer() {
    sleepTimer_.cancel();
    app_.settings().sleepTimerMinutes = 0;
    app_.saveSettings();
    updateSleepLabel();
}

void PlayerPage::updateSleepLabel() {
    const bool active = sleepTimer_.active();
    if (sleepLabel_) {
        sleepLabel_->setText(active ? app_.text("sleepLeft").arg(QString::fromStdString(sleepTimer_.countdown()))
                                    : QString());
        sleepLabel_->setVisible(active);
    }
    if (sleepPanelStatus_) {
        sleepPanelStatus_->setText(active ? app_.text("sleepLeft").arg(QString::fromStdString(sleepTimer_.countdown()))
                                          : app_.text("sleepOff"));
    }
}

void PlayerPage::applyPerFileState(const QString& path) {
    if (!app_.settings().rememberPerFile) return;
    const auto stored = app_.settings().perFile.get(path.toStdString());
    if (!stored) return;
    if (stored->hasVolume) {
        app_.settings().volume = media::clampVolume(stored->volume);
        app_.engine().setVolume(app_.settings().volume);
        if (volumeSlider_) volumeSlider_->setValue(media::volumePercent(app_.settings().volume));
        if (volumeWarn_) volumeWarn_->setVisible(media::clippingRisk(app_.settings().volume));
    }
    if (stored->hasSpeed) {
        app_.settings().speed = stored->speed;
        app_.engine().setSpeed(stored->speed);
    }
}

void PlayerPage::queuePerFileSave() {
    if (!app_.settings().rememberPerFile || currentPath_.isEmpty()) return;
    FilePlaybackState state;
    state.volume = app_.settings().volume;
    state.speed = app_.settings().speed;
    state.hasVolume = true;
    state.hasSpeed = true;
    app_.settings().perFile.set(currentPath_.toStdString(), state);
    if (perFileSaveTimer_) perFileSaveTimer_->start();
}

void PlayerPage::refreshAutoPicture(const QString& path) {
    const auto mode = app_.settings().autoUpscale;
    autoPicture_ = media::PictureDecision{};
    if (mode == media::AutoUpscaleMode::Off) {
        autoPicture_.reason = "off";
    } else {
        int width = 0;
        int height = 0;
        if (const auto record = app_.repository().findByPath(path.toStdString())) {
            width = record->width;
            height = record->height;
        }
        if (height <= 0 && app_.probe().available()) {
            const auto probed = app_.probe().probe(path.toStdString());
            if (probed.ok) {
                width = probed.info.width;
                height = probed.info.height;
            }
        }
        int screenWidth = 0;
        int screenHeight = 0;
        if (auto* display = screen()) {
            const QRect area = display->geometry();
            screenWidth = area.width();
            screenHeight = area.height();
        }
        autoPicture_ = media::decidePicture(width, height, screenWidth, screenHeight, mode, budget_);
    }
    mss::diag::note("picture: auto decision " + autoPicture_.reason);
    updatePictureLabel();
    mss::diag::note("picture: applying");
    applyPicture();
    mss::diag::note("picture: applied");
}

void PlayerPage::updatePictureLabel() {
    if (!pictureLabel_) return;
    const QString reason = QString::fromStdString(autoPicture_.reason);
    QString text;
    if (reason == QStringLiteral("off")) {
        text = app_.text("picAutoOff");
    } else if (reason == QStringLiteral("unknown")) {
        text = app_.text("picAutoUnknown");
    } else if (reason == QStringLiteral("hd")) {
        text = app_.text("picAutoHd");
    } else if (reason == QStringLiteral("forced")) {
        text = app_.text("picAutoForced").arg(autoPicture_.sharpenAmount);
    } else if (autoPicture_.sharpen) {
        text = app_.text("picAutoSharp").arg(autoPicture_.sharpenAmount);
    } else {
        text = app_.text("picAutoHd");
    }
    pictureLabel_->setText(text);
    pictureLabel_->setVisible(!currentPath_.isEmpty() && reason != QStringLiteral("unknown"));
}

QSlider* PlayerPage::pictureKnobForProof() const {
    return picturePanel_ ? picturePanel_->findChild<QSlider*>() : nullptr;
}

void PlayerPage::applyPicture() {
    // Deliberately still synchronous, and the reason is written down here because
    // the obvious improvement is a trap: deferring this into a timer made the app
    // deadlock on the first painted frame. mpv_set_property for the filter chain
    // makes the core wait for the video output to reconfigure, and the video
    // output is this same thread. The fix is to hand the picture to the engine on
    // the mpv thread, which is the next change - not to move it to a timer.
    applyPictureNow();
}

// A slider sends one value per pixel it moves. Each of those used to rebuild the
// whole filter chain on the thread that draws the picture - measured at 1542 ms
// of interface work for a forty-step drag, which is exactly "the mouse feels
// heavy". The value is stored on every step so the settings and the number on
// screen are always right, and the engine is told once the hand stops moving.
void PlayerPage::applyPictureSoon() {
    if (!pictureCoalesce_) {
        pictureCoalesce_ = new QTimer(this);
        pictureCoalesce_->setSingleShot(true);
        pictureCoalesce_->setInterval(180);
        connect(pictureCoalesce_, &QTimer::timeout, this, [this] { applyPictureNow(); });
    }
    pictureCoalesce_->start();
}

int PlayerPage::picturePropertySets() const { return app_.engine().picturePropertySetCount(); }

bool PlayerPage::loadSubtitleForProof(const QString& path) {
    int trackId = -1;
    std::string error;
    if (!app_.engine().addSubtitleFile(path.toStdString(), {}, trackId, error)) return false;
    const auto parsed = sub::parseFile(path.toStdString());
    if (!parsed) return false;
    primaryCues_ = parsed.value().cues;
    overlay_->setPrimaryTrack(primaryCues_, subtitleDelay_);
    overlay_->setEnabled(true);
    return true;
}

void PlayerPage::applyPictureNow() {
    ++pictureApplies_;
    PictureSettings picture;
    const auto& effects = app_.settings().effects;
    // The automatic decision only fills in what the user has not set himself:
    // an explicit sharpen knob or shader toggle always wins.
    EffectKnob sharpen = effects.sharpen;
    if (autoPicture_.sharpen && !sharpen.enabled && !proofOverride_) {
        sharpen = {true, static_cast<double>(autoPicture_.sharpenAmount)};
    }
    picture.sharpen = {sharpen.enabled, sharpen.value};
    picture.edge = {effects.edge.enabled, effects.edge.value};
    picture.denoise = {effects.denoise.enabled, effects.denoise.value};
    picture.deband = {effects.deband.enabled, effects.deband.value};
    // The machine's own budget fills in the stages the user has not set himself.
    if (!proofOverride_) {
        if (autoPicture_.denoise && !picture.denoise.enabled) {
            picture.denoise = {true, static_cast<double>(autoPicture_.denoiseAmount)};
        }
        if (autoPicture_.deband && !picture.deband.enabled) {
            picture.deband = {true, static_cast<double>(autoPicture_.debandAmount)};
        }
    }
    picture.brightness = {effects.brightness.enabled, effects.brightness.value};
    picture.contrast = {effects.contrast.enabled, effects.contrast.value};
    picture.saturation = {effects.saturation.enabled, effects.saturation.value};
    picture.gamma = {effects.gamma.enabled, effects.gamma.value};
    picture.fit = app_.settings().fit;
    picture.zoom = app_.settings().zoom;
    // Deband ahead of the upscale: gradients and banding are what make a compressed
    // episode look cheap, and this pass runs before the shaders, so it costs almost
    // nothing and stops the chain sharpening the bands into patterns.
    if (shaderActive_ && !picture.deband.enabled) picture.deband = {true, 30.0};
    picture.toneMapping = app_.settings().toneMapping;
    app_.engine().setPicture(picture);
    applyShaders();
}

QStringList PlayerPage::materializeShaders(const std::string& mode) {
    // The shaders live inside the exe, so a bare executable has the feature with
    // nothing to install beside it - the folder-next-to-the-exe trap is the reason
    // this was removed once already. The bytes are copied unchanged: a shader that
    // needs its exact source keeps it.
    if (mode == shaderPathsMode_ && !shaderPaths_.isEmpty()) return shaderPaths_;
    QStringList names;
    if (mode == "anime") {
        names = {QStringLiteral("Anime4K_Clamp_Highlights.glsl"), QStringLiteral("Anime4K_Restore_CNN_M.glsl"),
                 QStringLiteral("Anime4K_Upscale_CNN_x2_M.glsl")};
    } else if (mode == "live") {
        names = {QStringLiteral("FSRCNNX_x2_8-0-4-1.glsl")};
    } else if (mode == "light") {
        // One CNN pass instead of two. The restore pass is the expensive half, so
        // this is the choice for a machine that cannot hold the full chains.
        names = {QStringLiteral("Anime4K_Upscale_CNN_x2_M.glsl")};
    } else {
        return {};
    }
    const QString dir =
        QStandardPaths::writableLocation(QStandardPaths::TempLocation) + QStringLiteral("/mss-shaders-") +
        QString::fromStdString(mode);
    QDir().mkpath(dir);
    QStringList paths;
    for (const QString& name : names) {
        const QString target = dir + "/" + name;
        QFile out(target);
        if (!out.exists()) {
            QFile in(":/shaders/" + name);
            if (!in.open(QIODevice::ReadOnly)) {
                mss::diag::note("shaders: embedded file missing " + name.toStdString());
                return {};
            }
            const QByteArray bytes = in.readAll();
            if (!out.open(QIODevice::WriteOnly) || out.write(bytes) != bytes.size()) {
                mss::diag::note("shaders: could not write " + target.toStdString());
                return {};
            }
            out.close();
        }
        paths << target;
    }
    shaderPaths_ = paths;
    shaderPathsMode_ = mode;
    return paths;
}

void PlayerPage::applyShaders(const std::string& modeOverride) {
    const std::string mode = modeOverride.empty() ? app_.settings().shaderMode : modeOverride;
    const bool wanted = mode == "anime" || mode == "live" || mode == "light";
    // applyPicture() runs on every picture change; do not re-send the shader list
    // (and re-log it) when nothing about it has changed.
    if (!wanted && shaderCleared_) return;
    if (wanted && shaderActive_ && mode == shaderActiveMode_) return;
    if (!wanted) {
        std::string applied;
        app_.engine().setShaders(std::string(), applied);
        shaderActive_ = false;
        shaderActiveMode_.clear();
        shaderCleared_ = true;
        shaderNotRunning_.clear();
        return;
    }
    // Never apply the chain from the pass that opens the file. Two things go
    // wrong there: mpv reconfigures the video output for a new shader list and
    // waits for the thread that asked - the thread drawing the picture, which is
    // what hung the player on a 720p file in CI - and there is no snapshot yet,
    // so the source size below is zero and the size gate cannot work at all.
    // Four hundred milliseconds later the picture is up and both are right.
    if (currentPath_.isEmpty()) return;
    if (snapshot_.width <= 0 || snapshot_.state == PlaybackState::Idle) {
        if (!shaderApplyPending_) {
            shaderApplyPending_ = true;
            const std::string later = mode;
            // Ask again every quarter second until the picture is up, for at most
            // three seconds. A fixed delay guessed at how long a file takes to
            // open, and a file that took longer got the chain applied into a video
            // output that was still being configured.
            auto* wait = new QTimer(this);
            auto tries = std::make_shared<int>(0);
            wait->setInterval(250);
            connect(wait, &QTimer::timeout, this, [this, wait, tries, later] {
                *tries += 1;
                const bool ready = snapshot_.width > 0 && snapshot_.state != PlaybackState::Idle;
                if (!ready && *tries < 12) return;
                wait->stop();
                wait->deleteLater();
                shaderApplyPending_ = false;
                mss::diag::note("shaders: applying after " + std::to_string(*tries * 250) + " ms, picture " +
                                std::to_string(snapshot_.width) + " wide, state " +
                                std::to_string(static_cast<int>(snapshot_.state)));
                applyShaders(later);
            });
            wait->start();
        }
        return;
    }

    // Only upscale when the picture is actually drawn bigger than the file. At the
    // same size the chain invents pixels that are then thrown away: it costs
    // frames and adds artefacts, which is the opposite of what it is for.
    const int outputWidth = videoHost_ ? videoHost_->width() : 0;
    const int sourceWidth = snapshot_.width;
    if (outputWidth > 0 && sourceWidth > 0 && outputWidth <= static_cast<int>(sourceWidth * 1.05)) {
        if (!shaderGated_) {
            std::string applied;
            app_.engine().setShaders(std::string(), applied);
            shaderActive_ = false;
            shaderActiveMode_.clear();
            shaderCleared_ = true;
            shaderGated_ = true;
            shaderGateOutput_ = outputWidth;
            shaderGateSource_ = sourceWidth;
            shaderNotRunning_ = "gated";
            mss::diag::note("shaders: held off, output " + std::to_string(outputWidth) +
                            " is not bigger than source " + std::to_string(sourceWidth));
            // The log is not where he looks. A mode that says "Anime" while the
            // chain is not running is a claim he cannot check, and the honest
            // reason is a sentence he can act on: make the window bigger.
            emit toastRequested(app_.text("animeShaders"),
                                app_.text("enhanceGated").arg(outputWidth).arg(sourceWidth), true);
            updateEnhancementButton();
            updateQualityRow();
        }
        return;
    }
    shaderGated_ = false;
    const QStringList paths = materializeShaders(mode);
    if (paths.isEmpty()) {
        shaderActive_ = false;
        shaderNotRunning_ = "files";
        emit toastRequested(app_.text("animeShaders"), app_.text("animeShadersFailed"), true);
        updateEnhancementButton();
        updateQualityRow();
        return;
    }
    const QString joined = paths.join(';');
    std::string applied;
    bool kept = app_.engine().setShaders(joined.toStdString(), applied);
    if (!kept) {
        // Some builds accept the property and only rebuild the video chain on the
        // next frame configure. A seek to where the playhead already is forces
        // that, is invisible, and is far better than asking him to reopen the
        // file - which is the whole point of the live switch.
        app_.engine().seekTo(positionSeconds());
        kept = app_.engine().setShaders(joined.toStdString(), applied);
    }
    shaderActive_ = kept;
    shaderActiveMode_ = kept ? mode : std::string();
    if (!kept) {
        // The switch has to say what it did: a shader list mpv refused looks
        // exactly like a shader that is running and doing nothing.
        mss::diag::note("shaders: refused, applied '" + applied + "'");
        shaderNotRunning_ = "refused";
        emit toastRequested(app_.text("animeShaders"), app_.text("animeShadersRefused"), true);
        updateEnhancementButton();
        updateQualityRow();
        return;
    }
    mss::diag::note("shaders: active, applied '" + applied + "'");
    // mpv reads a shader list back as the list that was set even when the driver
    // would not compile it, so the read-back above cannot tell "running" from
    // "accepted and dead". The driver's own complaint arrives on mpv's log a
    // frame or two later; that is the only honest signal, and it goes on screen.
    const int shaderErrorsBefore = app_.engine().shaderErrorCount();
    QTimer::singleShot(2500, this, [this, shaderErrorsBefore] {
        if (!shaderActive_) return;
        if (app_.engine().shaderErrorCount() <= shaderErrorsBefore) return;
        const QString complaint = QString::fromStdString(app_.engine().lastShaderError());
        shaderNotRunning_ = "compile";
        mss::diag::note("shaders: driver refused the chain: " + complaint.toStdString());
        emit toastRequested(app_.text("animeShaders"),
                            app_.text("enhanceCompileFailed").arg(complaint), true);
        updateEnhancementButton();
        updateQualityRow();
    });
    if (!shaderNotRunning_.empty()) {
        shaderNotRunning_.clear();
        updateEnhancementButton();
        updateQualityRow();
    }
    shaderCleared_ = false;
    startShaderFpsWatch();
    // What the swap cost, in frames the player itself counted. His machine is the
    // only one that can say whether the driver compile stutters, so the number
    // goes in the log instead of being guessed at here.
    const double mistimedBefore = app_.engine().readNumber("mistimed-frame-count");
    const double droppedBefore = app_.engine().readNumber("vo-drop-frame-count");
    QTimer::singleShot(2000, this, [this, mode, mistimedBefore, droppedBefore] {
        const auto delta = [](double after, double before) {
            if (std::isnan(after) || std::isnan(before)) return std::string("unreadable");
            return std::to_string(static_cast<long long>(after - before));
        };
        mss::diag::note("shaders: swap cost '" + mode + "' mistimed=" +
                        delta(app_.engine().readNumber("mistimed-frame-count"), mistimedBefore) + " dropped=" +
                        delta(app_.engine().readNumber("vo-drop-frame-count"), droppedBefore));
    });
}

QString PlayerPage::enhancementModeLabel(const std::string& mode) const {
    if (mode == "anime") return app_.text("shaderShortAnime");
    if (mode == "live") return app_.text("shaderShortLive");
    if (mode == "light") return app_.text("shaderShortLight");
    return app_.text("shaderShortOff");
}

void PlayerPage::startEnhancementSelfCheck(const std::string& previousMode) {
    // He should never have to watch a stuttering episode to learn his machine
    // cannot hold a chain. Five seconds after the swap the app compares the frame
    // rate it is actually producing with the file's own rate, and if it is losing,
    // it says so with both numbers and goes back to what was keeping up.
    if (!shaderActive_) return;
    auto* timer = new QTimer(this);
    auto samples = std::make_shared<std::vector<double>>();
    timer->setInterval(1000);
    connect(timer, &QTimer::timeout, this, [this, timer, samples, previousMode] {
        const double fps = app_.engine().readNumber("estimated-vf-fps");
        if (!std::isnan(fps) && fps > 0.0) samples->push_back(fps);
        if (samples->size() < 5) return;
        timer->stop();
        timer->deleteLater();
        double sum = 0.0;
        for (const double value : *samples) sum += value;
        const double average = sum / static_cast<double>(samples->size());
        const double source = app_.engine().readNumber("container-fps");
        mss::diag::note("shaders: self-check '" + app_.settings().shaderMode + "' average " +
                        std::to_string(average) + " source " + std::to_string(source));
        if (std::isnan(source) || source < 1.0) return;  // no number: no verdict
        if (average >= source * 0.9) return;             // it is keeping up
        app_.settings().shaderMode = previousMode;
        app_.saveSettings();
        updateEnhancementButton();
        applyShaders(previousMode);
        emit toastRequested(app_.text("animeShaders"),
                            app_.text("enhanceTooSlow")
                                .arg(enhancementModeLabel(app_.settings().shaderMode))
                                .arg(QString::number(average, 'f', 1))
                                .arg(QString::number(source, 'f', 1))
                                .arg(enhancementModeLabel(previousMode)),
                            true);
    });
    timer->start();
}

bool PlayerPage::enhancementCountdownVisible() const {
    return enhanceCountdown_ && enhanceCountdown_->isVisible();
}

void PlayerPage::updateEnhancementButton() {
    if (!enhanceButton_) return;
    const std::string mode = app_.settings().shaderMode;
    // The button carries the setting, so it has to carry the truth about it as
    // well: a chain that is held off or refused reads as the mode he picked and
    // looks like a feature that does nothing.
    QString label = QStringLiteral("%1: %2").arg(app_.text("enhanceShort"), enhancementModeLabel(mode));
    QString reason;
    if (!shaderNotRunning_.empty() && mode != "off") {
        label += QStringLiteral(" (%1)").arg(app_.text("enhanceNotRunning"));
        if (shaderNotRunning_ == "gated") {
            reason = app_.text("enhanceGated").arg(shaderGateOutput_).arg(shaderGateSource_);
        } else if (shaderNotRunning_ == "refused") {
            reason = app_.text("enhanceRefused");
        } else if (shaderNotRunning_ == "compile") {
            reason = app_.text("enhanceCompileFailed").arg(QString::fromStdString(app_.engine().lastShaderError()));
        } else {
            reason = app_.text("animeShadersFailed");
        }
    }
    enhanceButton_->setText(label);
    const bool warned = !reason.isEmpty();
    enhanceButton_->setStyleSheet(warned ? QStringLiteral("QPushButton { color: %1; }")
                                               .arg(Theme::hex(Theme::instance().colors().danger))
                                         : QString());
    enhanceButton_->setToolTip(reason.isEmpty()
                                   ? QStringLiteral("%1 — %2").arg(app_.text("shaderMode"), enhancementModeLabel(mode))
                                   : reason);
    // Never squeezed to a fragment of itself: a label that reads "hance: O" tells
    // nobody which mode is on.
    enhanceButton_->setMinimumWidth(enhanceButton_->sizeHint().width());
    updateQualityRow();
}

void PlayerPage::positionCountdown() {
    if (!enhanceCountdown_ || !enhanceCountdown_->isVisible()) return;
    enhanceCountdown_->adjustSize();
    const int w = enhanceCountdown_->width();
    const int h = enhanceCountdown_->height();
    enhanceCountdown_->move((width() - w) / 2, (height() - h) / 2 - 40);
}

void PlayerPage::setEnhancementMode(const std::string& mode) {
    if (mode != "off" && mode != "light" && mode != "anime" && mode != "live") return;
    if (mode == app_.settings().shaderMode) {
        updateEnhancementButton();
        return;
    }
    if (currentPath_.isEmpty()) {
        // Nothing on screen to compare, so no countdown: it applies at once.
        app_.settings().shaderMode = mode;
        app_.saveSettings();
        shaderSeenMode_ = mode;
        updateEnhancementButton();
        applyShaders(mode);
        return;
    }
    startEnhancementCountdown(mode);
}

void PlayerPage::updateQualityRow() {
    const auto& colors = Theme::instance().colors();
    struct Pair {
        const char* mode;
        const char* object;
    };
    for (const Pair& pair : {Pair{"off", "modeOff"}, Pair{"light", "modeLight"}, Pair{"anime", "modeAnime"},
                             Pair{"live", "modeLive"}}) {
        const bool picked = app_.settings().shaderMode == pair.mode;
        const bool running = picked && shaderNotRunning_.empty();
        const bool active = picked;
        for (QAbstractButton* button : modeButtons_) {
            if (button->objectName() != QString::fromLatin1(pair.object)) continue;
            button->setStyleSheet(
                QStringLiteral("QPushButton { background: %1; color: %2; border: 1px solid %3; border-radius: 4px;"
                               " padding: 2px 8px; }")
                    .arg(active ? Theme::hex(colors.amber) : QStringLiteral("rgba(0,0,0,0.35)"),
                         Theme::hex(active ? colors.ink : colors.mut),
                         Theme::hex(active ? (running ? colors.amber : colors.danger) : colors.mut2)));
        }
    }
}

void PlayerPage::cycleEnhancement() {
    const std::string current = app_.settings().shaderMode;
    const std::string next = current == "off"      ? "light"
                             : current == "light"  ? "anime"
                             : current == "anime"  ? "live"
                                                   : "off";
    if (currentPath_.isEmpty()) {
        // Nothing playing: there is no picture to compare, so no countdown.
        app_.settings().shaderMode = next;
        app_.saveSettings();
        shaderSeenMode_ = next;
        updateEnhancementButton();
        applyShaders(next);
        return;
    }
    startEnhancementCountdown(next);
}

void PlayerPage::startEnhancementCountdown(const std::string& mode) {
    enhancePendingMode_ = mode;
    // The setting is written when the picture changes, not now: the button and the
    // settings page must not claim a change the screen has not made yet.
    shaderSeenMode_ = mode;
    enhanceCountdownLeft_ = 10;
    if (!enhanceCountdownTimer_) {
        enhanceCountdownTimer_ = new QTimer(this);
        enhanceCountdownTimer_->setInterval(1000);
        connect(enhanceCountdownTimer_, &QTimer::timeout, this, [this] {
            if (--enhanceCountdownLeft_ <= 0) {
                enhanceCountdownTimer_->stop();
                if (enhanceCountdown_) enhanceCountdown_->hide();
                const std::string previous = app_.settings().shaderMode;
                mss::diag::note("shaders: countdown done, applying '" + enhancePendingMode_ + "' over '" + previous +
                                "', glsl-shaders before '" + app_.engine().readProperty("glsl-shaders") + "'");
                app_.settings().shaderMode = enhancePendingMode_;
                app_.saveSettings();
                updateEnhancementButton();
                applyShaders(enhancePendingMode_);
                mss::diag::note("shaders: after apply, setting '" + app_.settings().shaderMode + "', glsl-shaders '" +
                                app_.engine().readProperty("glsl-shaders") + "'");
                startEnhancementSelfCheck(previous);
                return;
            }
            if (enhanceCountdown_) {
                enhanceCountdown_->setText(QStringLiteral("%1\n%2").arg(enhancementModeLabel(enhancePendingMode_))
                                               .arg(app_.text("enhanceCountdown").arg(enhanceCountdownLeft_)));
                positionCountdown();
            }
        });
    }
    if (enhanceCountdown_) {
        enhanceCountdown_->setText(
            QStringLiteral("%1\n%2").arg(enhancementModeLabel(mode)).arg(app_.text("enhanceCountdown").arg(10)));
        enhanceCountdown_->show();
        enhanceCountdown_->raise();
        positionCountdown();
    }
    enhanceCountdownTimer_->start();
}

void PlayerPage::startShaderFpsWatch() {
    // The only machine that can say what these cost is his, so the app measures
    // the first minute itself and shows the number instead of guessing.
    if (!shaderFpsTimer_) {
        shaderFpsTimer_ = new QTimer(this);
        shaderFpsTimer_->setInterval(2000);
        connect(shaderFpsTimer_, &QTimer::timeout, this, [this] {
            if (++shaderFpsTicks_ > 30) {
                shaderFpsTimer_->stop();
                const double average = shaderFpsSamples_ > 0 ? shaderFpsSum_ / shaderFpsSamples_ : 0.0;
                if (average > 0.0) {
                    mss::diag::note("shaders: average " + std::to_string(average) + " fps over the first minute");
                    emit toastRequested(app_.text("animeShaders"),
                                        app_.text("animeShadersFps").arg(QString::number(average, 'f', 1)), false);
                }
                return;
            }
            const double fps = app_.engine().readNumber("estimated-vf-fps");
            if (!std::isnan(fps) && fps > 0.0) {
                shaderFpsSum_ += fps;
                ++shaderFpsSamples_;
                mss::diag::note("shaders: " + std::to_string(fps) + " fps");
            }
        });
    }
    shaderFpsTicks_ = 0;
    shaderFpsSum_ = 0.0;
    shaderFpsSamples_ = 0;
    shaderFpsTimer_->start();
}

void PlayerPage::setProofStages(int stages) {
    // Measurement only: an exact set of stages, whatever the automatic decision
    // would have chosen, so the cost of each stage can be attributed to it.
    auto& effects = app_.settings().effects;
    effects.sharpen = {(stages & 1) != 0, (stages & 1) ? 60.0 : 0.0};
    effects.deband = {(stages & 2) != 0, (stages & 2) ? 30.0 : 0.0};
    effects.denoise = {(stages & 4) != 0, (stages & 4) ? 15.0 : 0.0};
    proofOverride_ = true;
    applyPicture();
}

void PlayerPage::setEnhancementForProof(bool on) {
    // "On" is the chain that actually ships, not a maximal one: the automatic
    // decision for this file, which for a 360p source is a sharpen plus the
    // scaler. A proof run against a chain nobody gets would prove nothing.
    auto& effects = app_.settings().effects;
    effects.sharpen = {false, 0.0};
    effects.deband = {false, 0.0};
    effects.denoise = {false, 0.0};
    proofOverride_ = !on;
    applyPicture();
}

void PlayerPage::simulateMouseMove() {
    if (!video_) return;
    const QPointF local(width() / 2.0, height() / 2.0);
    const QPoint global = mapToGlobal(local.toPoint());
    // Move the real pointer as well: a synthetic event proves the filter is wired,
    // the pointer moving proves the window system delivers a move at all.
    QCursor::setPos(global);
    QMouseEvent event(QEvent::MouseMove, local, QPointF(global), Qt::NoButton, Qt::NoButton, Qt::NoModifier);
    // The picture, its host and the page: one of them has to be the widget that
    // sees a move over a playing video, and this says which.
    QWidget* targets[] = {video_, videoHost_, this};
    for (QWidget* target : targets) {
        if (target) QCoreApplication::sendEvent(target, &event);
    }
    mss::diag::note("hud: simulated move at " + std::to_string(global.x()) + "," + std::to_string(global.y()) +
                    " hud " + (hudVisible_ ? "visible" : "hidden"));
}

void PlayerPage::applySubtitleStyle() {
    overlay_->setStyle(app_.settings().subtitle);
    app_.saveSettings();
}

MpvVideoWidget* PlayerPage::ensureVideoWidget() {
    if (app_.headless()) return nullptr;  // no surface to attach to
    if (video_) return video_;
    if (!videoHost_) return nullptr;
    auto* layout = qobject_cast<QVBoxLayout*>(videoHost_->layout());
    if (layout && videoHint_) layout->removeWidget(videoHint_);
    if (videoHint_) videoHint_->hide();
    video_ = new MpvVideoWidget(videoHost_);
    video_->setPlaceholderText(QString::fromStdString(app_.text("noVideoSub").toStdString()));
    // A QOpenGLWidget defaults to a Preferred size policy, so a box layout gives
    // it its size hint and leaves the rest of the stage black - which is exactly
    // what the screenshot showed: a correct picture in the top third.
    video_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    video_->setMinimumSize(1, 1);
    if (layout) layout->addWidget(video_, 1);
    video_->installEventFilter(this);
    videoHost_->installEventFilter(this);
    video_->lower();
    video_->show();
    if (hudTop_) hudTop_->raise();
    if (hudBottom_) hudBottom_->raise();
    if (overlay_) overlay_->raise();
    mss::diag::note("video: surface created");
    updateContentRect();
    return video_;
}

void PlayerPage::updateContentRect() {
    if (!overlay_ || !videoHost_) return;
    overlay_->setGeometry(videoHost_->geometry());
    // The picture, not the host: a subtitle drawn against the host lands in the
    // black bar in a letterboxed window and off the visible frame in fullscreen.
    overlay_->setContentRect(pictureRect());
    if (panel_ && panel_->isVisible()) panel_->setGeometry(width() - 344, 54, 330, height() - 200);
    if (errorOverlay_) errorOverlay_->setGeometry(videoHost_->geometry());
    if (compareOverlay_) compareOverlay_->setGeometry(videoHost_->geometry());
}

void PlayerPage::resizeEvent(QResizeEvent* event) {
    QWidget::resizeEvent(event);
    if (hudTop_) hudTop_->setGeometry(0, 0, width(), 56);
    if (hudBottom_) hudBottom_->setGeometry(0, height() - 108, width(), 108);
    if (centerPlay_) centerPlay_->setGeometry(0, 0, width(), height());
    positionCountdown();
    updateContentRect();
    // The gate depends on the size of the picture area, so a resize has to be able
    // to switch the chain off or back on. It is one comparison when nothing changed.
    if (!currentPath_.isEmpty() && shaderWatch_) applyShaders();
}

void PlayerPage::mouseMoveEvent(QMouseEvent*) { pokeHud(); }

void PlayerPage::mouseDoubleClickEvent(QMouseEvent*) { emit fullscreenRequested(); }

// The wheel is the one control a viewer uses without being told: volume, the way
// VLC does it, and a seek when Shift is held so it can also be the scrub.
void PlayerPage::wheelEvent(QWheelEvent* event) {
    const int steps = event->angleDelta().y();
    if (steps == 0) return;
    if (event->modifiers() & Qt::ControlModifier) {
        nudgeZoom(steps > 0 ? 0.1 : -0.1);
    } else if (event->modifiers() & Qt::ShiftModifier) {
        seekBy(steps > 0 ? 10.0 : -10.0);
    } else {
        setVolume(app_.settings().volume + (steps > 0 ? 0.05 : -0.05));
    }
    pokeHud();
    event->accept();
}

std::string PlayerPage::seriesKey() const {
    // The folder the series lives in, which is how a season of episodes is
    // actually organised on a disk. Cheap, stable, and no analysis of the file.
    const QFileInfo info(currentPath_);
    return info.dir().dirName().toLower().toStdString();
}

std::string PlayerPage::storedIntroWindow(const std::string& series) const {
    const std::string& all = app_.settings().introWindows;
    size_t start = 0;
    while (start < all.size()) {
        const size_t end = all.find(";;", start);
        const std::string entry = all.substr(start, end == std::string::npos ? std::string::npos : end - start);
        const size_t a = entry.find('|');
        const size_t b = entry.find('|', a == std::string::npos ? a : a + 1);
        if (a != std::string::npos && b != std::string::npos && entry.substr(0, a) == series) return entry;
        if (end == std::string::npos) break;
        start = end + 2;
    }
    return {};
}

void PlayerPage::rememberIntroWindow(const std::string& series, double start, double end) {
    // An opening is between about twenty seconds and three minutes. Anything
    // outside that is a jump, not an opening, and a four-minute "skip intro"
    // would land him in the middle of the first scene.
    if (series.empty() || end - start < 20.0 || end - start > 180.0) return;
    std::string all = app_.settings().introWindows;
    const std::string entry = series + "|" + std::to_string(start) + "|" + std::to_string(end) + "|0";
    // Replace an existing window for the series rather than piling up entries.
    std::string rebuilt;
    size_t pos = 0;
    while (pos < all.size()) {
        const size_t stop = all.find(";;", pos);
        const std::string item = all.substr(pos, stop == std::string::npos ? std::string::npos : stop - pos);
        const size_t bar = item.find('|');
        if (!item.empty() && (bar == std::string::npos || item.substr(0, bar) != series)) {
            if (!rebuilt.empty()) rebuilt += ";;";
            rebuilt += item;
        }
        if (stop == std::string::npos) break;
        pos = stop + 2;
    }
    if (!rebuilt.empty()) rebuilt += ";;";
    rebuilt += entry;
    app_.settings().introWindows = rebuilt;
    app_.saveSettings();
    mss::diag::note("intro: learned window for '" + series + "' " + std::to_string(start) + " to " +
                    std::to_string(end));
}

bool PlayerPage::introWindow(double& start, double& end) const {
    const double duration = snapshot_.durationSec;
    if (duration < 60.0) return false;  // not an episode
    // A chapter that reads like an opening is exact and free when it exists.
    const auto chapters = app_.engine().chapters();
    for (size_t i = 0; i < chapters.size(); ++i) {
        const std::string& title = chapters[i].title;
        std::string lower;
        lower.reserve(title.size());
        for (const char ch : title) lower.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(ch))));
        const bool looksLikeOpening = lower.rfind("op", 0) == 0 || lower.find("opening") != std::string::npos ||
                                      lower.find("intro") != std::string::npos ||
                                      lower.find("ncop") != std::string::npos ||
                                      title.find("مقدمة") != std::string::npos || title.find("افتتاح") != std::string::npos;
        if (!looksLikeOpening) continue;
        const double chapterStart = chapters[i].startSec;
        const double chapterEnd = i + 1 < chapters.size() ? chapters[i + 1].startSec : chapterStart + 90.0;
        if (chapterStart >= 0.0 && chapterEnd > chapterStart + 5.0 && chapterStart < duration * 0.5) {
            start = chapterStart;
            end = chapterEnd;
            return true;
        }
    }
    // Then his own skip, remembered for the series.
    const std::string entry = storedIntroWindow(seriesKey());
    if (entry.empty()) return false;
    const size_t a = entry.find('|');
    const size_t b = entry.find('|', a + 1);
    if (a == std::string::npos || b == std::string::npos) return false;
    try {
        start = std::stod(entry.substr(a + 1, b - a - 1));
        end = std::stod(entry.substr(b + 1));
    } catch (const std::exception&) {
        return false;
    }
    // A remembered window that does not fit this file must not offer itself: a
    // shorter episode or a cold open is exactly when a wrong skip is worse than none.
    if (end <= start + 3.0 || end > duration * 0.5 || end > duration - 5.0) return false;
    return true;
}

void PlayerPage::maybeOfferIntroSkip() {
    if (introDismissed_ || currentPath_.isEmpty()) return;
    double start = 0.0;
    double end = 0.0;
    if (!introWindow(start, end)) {
        if (introPrompt_) introPrompt_->hide();
        return;
    }
    const double now = snapshot_.positionSec;
    if (now < start - 1.0 || now > end - 3.0) {
        if (introPrompt_) introPrompt_->hide();
        return;
    }
    introStart_ = start;
    introEnd_ = end;
    // A window learned from his own jump gets one chance: offered once, and kept
    // for the series only if he takes it. One stray jump must not become the
    // series' permanent answer. A chapter window is exact and needs no such rule.
    const std::string entry = storedIntroWindow(seriesKey());
    if (entry.empty()) {
        introFromChapter_ = true;   // came from a chapter, exact
    } else {
        if (introEntryState(entry) == 3) {  // offered once, not taken: stop offering
            if (introPrompt_) introPrompt_->hide();
            return;
        }
        introFromChapter_ = false;
    }
    if (!introPrompt_) {
        introPrompt_ = new QLabel(this);
        introPrompt_->setAlignment(Qt::AlignCenter);
        introPrompt_->setFont(Theme::instance().uiFont(11));
        introPrompt_->setStyleSheet(
            QStringLiteral("QLabel { background: rgba(0,0,0,0.82); color: %1; border: 1px solid %2;"
                           " border-radius: 8px; padding: 8px 14px; }")
                .arg(Theme::hex(Theme::instance().colors().ink), Theme::hex(Theme::instance().colors().amber)));
        introPrompt_->setCursor(Qt::PointingHandCursor);
        introPrompt_->installEventFilter(this);
        introPrompt_->setText(app_.text("skipIntro"));
        introPrompt_->adjustSize();
    }
    introPrompt_->move(width() - introPrompt_->width() - 24, height() - 170);
    if (!introPrompt_->isVisible()) {
        introPrompt_->show();
        introPrompt_->raise();
        if (!introFromChapter_) setIntroEntryState(seriesKey(), 3);  // offered; kept only if taken
        mss::diag::note("intro: offering skip " + std::to_string(start) + " to " + std::to_string(end) +
                        (introFromChapter_ ? " (chapter)" : " (learned)"));
    }
}

int PlayerPage::introEntryState(const std::string& entry) const {
    const size_t a = entry.find('|');
    if (a == std::string::npos) return 0;
    const size_t b = entry.find('|', a + 1);
    if (b == std::string::npos) return 0;
    const size_t c = entry.find('|', b + 1);
    if (c == std::string::npos) return 0;
    try {
        return std::stoi(entry.substr(c + 1));
    } catch (const std::exception&) {
        return 0;
    }
}

void PlayerPage::setIntroEntryState(const std::string& series, int state) {
    const std::string entry = storedIntroWindow(series);
    if (entry.empty()) return;
    const size_t a = entry.find('|');
    const size_t b = entry.find('|', a + 1);
    const size_t c = entry.find('|', b + 1);
    if (a == std::string::npos || b == std::string::npos) return;
    const std::string base = c == std::string::npos ? entry : entry.substr(0, c);
    std::string all = app_.settings().introWindows;
    std::string rebuilt;
    size_t pos = 0;
    while (pos < all.size()) {
        const size_t stop = all.find(";;", pos);
        const std::string item = all.substr(pos, stop == std::string::npos ? std::string::npos : stop - pos);
        const size_t bar = item.find('|');
        if (!item.empty() && (bar == std::string::npos || item.substr(0, bar) != series)) {
            if (!rebuilt.empty()) rebuilt += ";;";
            rebuilt += item;
        }
        if (stop == std::string::npos) break;
        pos = stop + 2;
    }
    if (!rebuilt.empty()) rebuilt += ";;";
    rebuilt += base + "|" + std::to_string(state);
    app_.settings().introWindows = rebuilt;
    app_.saveSettings();
}

void PlayerPage::applyFit(FitMode mode, double zoom) {
    appliedFit_ = mode;
    app_.engine().setFitMode(mode, zoom);
}

QRect PlayerPage::pictureRect() const {
    if (!videoHost_) return {};
    const QRect host = videoHost_->rect();
    // Cover and Stretch put picture over the whole host; Contain and Original
    // leave bars, and the picture is the letterboxed frame in the middle.
    if (appliedFit_ == FitMode::Cover || appliedFit_ == FitMode::Stretch) return host;
    const int sourceWidth = snapshot_.width;
    const int sourceHeight = snapshot_.height;
    if (sourceWidth <= 0 || sourceHeight <= 0 || host.width() <= 0 || host.height() <= 0) return host;
    const double scale = std::min(static_cast<double>(host.width()) / sourceWidth,
                                  static_cast<double>(host.height()) / sourceHeight);
    const int width = std::max(1, static_cast<int>(std::lround(sourceWidth * scale)));
    const int height = std::max(1, static_cast<int>(std::lround(sourceHeight * scale)));
    return QRect(host.x() + (host.width() - width) / 2, host.y() + (host.height() - height) / 2, width, height);
}

void PlayerPage::setZoom(double factor) {
    const double clamped = std::max(0.5, std::min(4.0, factor));
    app_.settings().zoom = clamped;
    if (std::abs(clamped - 1.0) < 0.01) {
        panX_ = 0.0;
        panY_ = 0.0;
    }
    applyFit(app_.settings().fit, clamped);
    app_.engine().setVideoPan(panX_, panY_);
    updateZoomControls();
    queuePerFileSave();
    pokeHud();
    emit toastRequested(app_.text("zoom"), QStringLiteral("%1×").arg(QString::number(clamped, 'f', 2)), false);
}

void PlayerPage::nudgeZoom(double delta) { setZoom(app_.settings().zoom + delta); }

void PlayerPage::takeIntroSkip() {
    // The key for the offer on screen: he asked for keys, so the offer has one.
    if (!introPrompt_ || !introPrompt_->isVisible()) {
        emit toastRequested(app_.text("skipIntro"), app_.text("noIntroOffer"), false);
        return;
    }
    seekTo(introEnd_);
    if (!introFromChapter_) setIntroEntryState(seriesKey(), 1);
    introDismissed_ = true;
    introPrompt_->hide();
    mss::diag::note("intro: taken from the key");
}

void PlayerPage::toggleQuickPanel() {
    if (panel_ && panel_->isVisible()) {
        hidePanel();
        return;
    }
    showPanel(0);
}

void PlayerPage::setFitFromPanel(FitMode mode) {
    app_.settings().fit = mode;
    applyFit(mode, app_.settings().zoom);
    queuePerFileSave();
    pokeHud();
}

void PlayerPage::updateZoomControls() {
    if (zoomReadout_) {
        const bool zoomed = app_.settings().zoom > 1.01;
        zoomReadout_->setText(QStringLiteral("%1×").arg(QString::number(app_.settings().zoom, 'f', 2)));
        zoomReadout_->setVisible(zoomed);
    }
    if (zoomLabel_) zoomLabel_->setText(QStringLiteral("%1×").arg(QString::number(app_.settings().zoom, 'f', 2)));
    if (panRow_) panRow_->setVisible(app_.settings().zoom > 1.01);
}

void PlayerPage::cycleFit() {
    // Half of what he calls zoom is a file that is not filling his screen, so the
    // fit cycle sits next to the zoom rather than in Settings.
    const auto current = app_.settings().fit;
    FitMode next = FitMode::Contain;
    QString label = app_.text("fitScreen");
    switch (current) {
        case FitMode::Contain: next = FitMode::Cover; label = app_.text("fillScreen"); break;
        case FitMode::Cover: next = FitMode::Stretch; label = app_.text("stretch"); break;
        case FitMode::Stretch: next = FitMode::Original; label = app_.text("original"); break;
        default: next = FitMode::Contain; label = app_.text("fitScreen"); break;
    }
    app_.settings().fit = next;
    applyFit(next, app_.settings().zoom);
    queuePerFileSave();
    pokeHud();
    emit toastRequested(app_.text("scaling"), label, false);
}

void PlayerPage::panBy(double dx, double dy) {
    if (app_.settings().zoom <= 1.01) {
        emit toastRequested(app_.text("zoom"), app_.text("zoomFirst"), true);
        return;
    }
    panX_ = std::max(-1.0, std::min(1.0, panX_ + dx));
    panY_ = std::max(-1.0, std::min(1.0, panY_ + dy));
    app_.engine().setVideoPan(panX_, panY_);
    pokeHud();
}

void PlayerPage::resetView() {
    panX_ = 0.0;
    panY_ = 0.0;
    app_.settings().fit = FitMode::Contain;
    setZoom(1.0);
    emit toastRequested(app_.text("zoom"), app_.text("reset"), false);
}

void PlayerPage::skipChapter(int direction) {
    const auto chapters = app_.engine().chapters();
    if (chapters.empty()) {
        emit toastRequested(app_.text("chapters"), app_.text("noChapters"), true);
        return;
    }
    const double now = snapshot_.positionSec;
    double target = -1.0;
    if (direction > 0) {
        for (const auto& chapter : chapters) {
            if (chapter.startSec > now + 0.5) { target = chapter.startSec; break; }
        }
    } else {
        for (const auto& chapter : chapters) {
            if (chapter.startSec < now - 1.5) target = chapter.startSec;
        }
        if (target < 0.0) target = 0.0;
    }
    if (target < 0.0) {
        emit toastRequested(app_.text("chapters"), app_.text("lastChapter"), false);
        return;
    }
    seekTo(target);
    pokeHud();
}

void PlayerPage::cancelNextEpisodePrompt() {
    if (nextPromptTimer_) nextPromptTimer_->stop();
    if (nextPrompt_) nextPrompt_->hide();
    nextOffered_ = true;  // one offer per file, whether he took it or not
    mss::diag::note("next-episode: prompt cancelled");
}

void PlayerPage::maybeOfferNextEpisode(const PlayerSnapshot& snapshot) {
    // A series watcher should not have to hunt for the next file in the last ten
    // seconds. Offered once per file, and only when there is something to play.
    if (nextOffered_ || snapshot.durationSec < 30.0) return;
    if (snapshot.positionSec < snapshot.durationSec - 10.0) return;
    if (snapshot.state != PlaybackState::Playing) return;
    if (!app_.settings().autoplayNext) return;
    if (app_.playback().queueSize() < 2) return;
    if (app_.playback().index() + 1 >= app_.playback().queueSize()) return;
    nextOffered_ = true;
    nextPromptLeft_ = 10;
    if (!nextPrompt_) {
        nextPrompt_ = new QLabel(this);
        nextPrompt_->setAlignment(Qt::AlignCenter);
        nextPrompt_->setFont(Theme::instance().uiFont(11));
        nextPrompt_->setStyleSheet(
            QStringLiteral("QLabel { background: rgba(0,0,0,0.78); color: %1; border: 1px solid %2;"
                           " border-radius: 10px; padding: 10px 16px; }")
                .arg(Theme::hex(Theme::instance().colors().ink), Theme::hex(Theme::instance().colors().amber)));
        nextPrompt_->setCursor(Qt::PointingHandCursor);
        nextPrompt_->installEventFilter(this);
    }
    nextPrompt_->setText(app_.text("nextEpisodeSoon").arg(nextPromptLeft_));
    nextPrompt_->adjustSize();
    nextPrompt_->move((width() - nextPrompt_->width()) / 2, height() - 150);
    nextPrompt_->show();
    nextPrompt_->raise();
    if (!nextPromptTimer_) {
        nextPromptTimer_ = new QTimer(this);
        nextPromptTimer_->setInterval(1000);
        connect(nextPromptTimer_, &QTimer::timeout, this, [this] {
            // Only while he is actually watching. A paused file, or a window he
            // has left, means he is not there to be moved on.
            if (!isPlaying() || !isActiveWindow()) {
                cancelNextEpisodePrompt();
                return;
            }
            if (--nextPromptLeft_ > 0) {
                nextPrompt_->setText(app_.text("nextEpisodeSoon").arg(nextPromptLeft_));
                nextPrompt_->adjustSize();
                return;
            }
            nextPromptTimer_->stop();
            nextPrompt_->hide();
            if (app_.playback().advance(true)) {
                const PlaybackEntry* entry = app_.playback().current();
                if (entry) playPath(QString::fromStdString(entry->path), 0.0);
            }
        });
    }
    nextPromptTimer_->start();
}

void PlayerPage::nudgeSubtitleDelay(double delta) {
    double value = subtitleDelay_ + delta;
    if (value < -20.0) value = -20.0;
    if (value > 20.0) value = 20.0;
    subtitleDelay_ = value;
    app_.settings().subtitle.delaySec = value;
    app_.engine().setSubtitleDelay(value);
    overlay_->setPrimaryTrack(primaryCues_, subtitleDelay_);
    overlay_->setSecondaryTrack(secondaryCues_, subtitleDelay_);
    queuePerFileSave();
    emit toastRequested(app_.text("subDelay"),
                        QStringLiteral("%1%2 %3").arg(value >= 0.0 ? QStringLiteral("+") : QString())
                            .arg(QString::number(value, 'f', 1))
                            .arg(app_.text("secondsShort")),
                        false);
}

void PlayerPage::enterEvent(QEnterEvent*) { pokeHud(); }

void PlayerPage::leaveEvent(QEvent*) { hudTimer_->start(); }

void PlayerPage::pokeHud() {
    hudVisible_ = true;
    if (hudTop_) hudTop_->setVisible(true);
    if (hudBottom_) hudBottom_->setVisible(true);
    if (centerPlay_) centerPlay_->setVisible(!isPlaying());
    if (!compact_) hudTimer_->start();
}

void PlayerPage::playPath(const QString& path, double startPosition) {
    currentPath_ = path;
    const auto record = app_.repository().findByPath(path.toStdString());
    currentMediaId_ = record ? record->id : 0;
    title_ = record ? QString::fromStdString(record->displayTitle()) : QFileInfo(path).fileName();
    emit titleChanged(title_);
    if (titleLabel_) titleLabel_->setText(title_);
    errorOverlay_->hide();
    // A new file gets a new video output. The chain belongs to the old one until
    // it is applied again, and applying it while mpv is configuring the new
    // output is how "video output initialization failed" arrives: the player
    // keeps a chain that the vo never took.
    shaderActive_ = false;
    shaderActiveMode_.clear();
    shaderCleared_ = false;
    shaderApplyPending_ = false;
    shaderNotRunning_.clear();
    sidecarsLoaded_ = false;
    sidecarLoadPending_ = false;
    loopAActive_ = false;
    loopA_ = 0.0;
    loopB_ = 0.0;
    abState_ = 0;
    if (abButton_) updateAbButton();
    seekBar_->setLoopRange(std::nullopt, std::nullopt);

    if (spectrum_) {
        spectrum_->setFfmpegPath(findExecutable("ffmpeg", fs::executableDir()));
        spectrum_->setSource(path.toStdString());
    }
    const auto& settings = app_.settings();
    auto* engine = &app_.engine();
    mss::diag::note("open: player path " + path.toStdString());
    if (!engine->isAvailable()) {
        // "not found" was a guess: the DLL can be sitting right there and still
        // refuse to load. Use the loader's own words, which now name the
        // dependency Windows could not satisfy.
        const QString reason = QString::fromStdString(media::MpvLibrary::instance().error());
        mss::diag::note("open: engine unavailable: " + reason.toStdString());
        errorLabel_->setText(app_.text("engineMissingBody").arg(reason));
        errorOverlay_->setVisible(true);
        return;
    }
    if (app_.minimalPlayback()) {
        std::string error;
        if (!engine->open(path.toStdString(), startPosition, error)) {
            errorLabel_->setText(QString::fromStdString(error));
            errorOverlay_->setVisible(true);
            return;
        }
        engine->play();
        mss::diag::note("minimal: open+play only");
        pokeHud();
        return;
    }
    engine->setHwDec(settings.hwdec);
    engine->setVolume(settings.volume);
    engine->setMuted(settings.muted);
    applyPerFileState(path);
    // The bar has drawn chapter marks since it was written; nothing ever gave it
    // any. The engine reads them, so hand them over.
    if (seekBar_) seekBar_->setChapters(engine->chapters());
    if (!app_.settings().keyHintShown) {
        app_.settings().keyHintShown = true;
        app_.saveSettings();
        emit toastRequested(app_.text("shortcutsTitle"), app_.text("pressForKeys"), false);
    }
    nextOffered_ = false;
    introDismissed_ = false;
    if (introPrompt_) introPrompt_->hide();
    if (nextPrompt_) nextPrompt_->hide();
    if (nextPromptTimer_) nextPromptTimer_->stop();
    engine->setSubtitleDelay(settings.subtitle.delaySec);
    app_.applyAudioSettings();
    subtitleDelay_ = settings.subtitle.delaySec;
    refreshAutoPicture(path);

    // The surface and its render context come first: mpv's libmpv output waits
    // for one, and creating it after playback started is how a file ends up
    // playing audio into a widget that never receives a frame.
    if (auto* surface = ensureVideoWidget()) surface->attach(engine->nativeHandle());

    // A file that needed Rescue Mode last time opens with that profile straight away.
    if (const auto saved = app_.settings().rescueProfiles.find(path.toStdString());
        saved != app_.settings().rescueProfiles.end()) {
        const auto profile = saved->second == "minimal" ? media::RescueProfile::Minimal
                             : saved->second == "no-shaders" ? media::RescueProfile::NoShaders
                                                              : media::RescueProfile::SoftwareDecode;
        const auto rescue = media::rescueSettingsFor(profile);
        engine->setHwDec(rescue.hwdec);
        PictureSettings plain;
        engine->setPicture(plain);
        mss::diag::note("rescue: opening with saved profile " + rescue.label);
    }
    seriesAudioApplied_ = false;

    mss::diag::note("open: begin " + path.toStdString());
    std::string error;
    if (!engine->open(path.toStdString(), startPosition, error)) {
        std::string firstError = error;
        if (tryRescue(path, startPosition, firstError)) return;
        errorLabel_->setText(QString::fromStdString(error));
        errorOverlay_->setVisible(true);
        return;
    }
    mss::diag::note("open: ok");
    engine->play();
    mss::diag::note("open: play sent");
    if (app_.settings().autoCropBars) {
        QTimer::singleShot(1500, this, [this] { detectBlackBars(); });
    }
    overlay_->clearTracks();
    pokeHud();
}

bool PlayerPage::tryRescue(const QString& path, double startPosition, std::string& firstError) {
    std::vector<std::string> attempts;
    for (const auto profile : media::rescueLadder()) {
        const auto rescue = media::rescueSettingsFor(profile);
        app_.engine().setHwDec(rescue.hwdec);
        PictureSettings plain;
        plain.toneMapping = rescue.toneMapping ? app_.settings().toneMapping : std::string();
        app_.engine().setPicture(plain);
        std::string error;
        mss::diag::note("rescue: trying " + rescue.label);
        if (app_.engine().open(path.toStdString(), startPosition, error)) {
            app_.engine().play();
            attempts.push_back(rescue.label + ": ok");
            const auto answer = QMessageBox::question(
                this, app_.text("rescueTitle"),
                app_.text("rescueAsk").arg(QString::fromStdString(rescue.label)),
                QMessageBox::Yes | QMessageBox::No, QMessageBox::Yes);
            if (answer == QMessageBox::Yes) {
                app_.settings().rescueProfiles[path.toStdString()] = rescue.label;
                app_.saveSettings();
            }
            emit toastRequested(app_.text("rescueTitle"),
                                app_.text("rescueWorked").arg(QString::fromStdString(rescue.label)), false);
            return true;
        }
        attempts.push_back(rescue.label + ": " + error);
    }

    const std::string folder = app_.paths().logDir;
    std::error_code dirError;
    std::filesystem::create_directories(folder, dirError);
    const std::string reportPath = folder + "/rescue-report.txt";
    fs::writeFileAtomic(reportPath, media::rescueReport(path.toStdString(), firstError, attempts));
    firstError += "\n" + app_.text("rescueReport").arg(QString::fromStdString(reportPath)).toStdString();
    emit toastRequested(app_.text("rescueTitle"), app_.text("rescueFailed").arg(QString::fromStdString(reportPath)),
                        true);
    return false;
}

void PlayerPage::stopPlayback() {
    if (spectrum_) spectrum_->clear();
    autoPicture_ = media::PictureDecision{};
    if (pictureLabel_) pictureLabel_->hide();
    app_.engine().stop();
    app_.engine().setObserver(nullptr);
    // No observer means no more snapshots, so the bar has to be cleared here:
    // it kept the last timecodes of the stopped file and read "0:03 / 2:00"
    // beside "Open a file to start playback".
    if (timeLabel_) timeLabel_->setText(formatTime(0.0));
    if (durationLabel_) durationLabel_->setText(QStringLiteral("/ %1").arg(formatTime(0.0)));
    if (seekBar_) {
        seekBar_->setDuration(0.0);
        seekBar_->setPosition(0.0);
        seekBar_->setBuffered(0.0);
        seekBar_->setSeekEnabled(false);
    }
    if (frameRow_) frameRow_->hide();
    if (video_) video_->detach();
    overlay_->clearTracks();
    currentPath_.clear();
    title_.clear();
    currentMediaId_ = 0;
}

bool PlayerPage::subtitlesVisible() const { return overlay_ != nullptr && !primaryCues_.empty(); }

double PlayerPage::currentVolume() const { return app_.settings().volume; }

bool PlayerPage::isPlaying() const {
    return snapshot_.state == PlaybackState::Playing || snapshot_.state == PlaybackState::Buffering;
}

void PlayerPage::togglePlayPause() {
    app_.engine().togglePause();
    pokeHud();
}

void PlayerPage::seekBy(double deltaSeconds) {
    // One tap of learning: a deliberate forward jump inside the first five
    // minutes, with no window stored for this series yet, is him skipping the
    // opening. Nothing is analysed and nothing runs on the decode path.
    if (deltaSeconds >= 15.0 && snapshot_.positionSec > 1.0 && snapshot_.positionSec < 150.0 &&
        snapshot_.positionSec + deltaSeconds < 240.0 && !currentPath_.isEmpty()) {
        const std::string series = seriesKey();
        // Only inside a folder that holds more than one video. A jump in the first
        // minutes of a single film in a downloads folder is not a series opening,
        // and a wrong skip button that lands him in the middle of a scene is worse
        // than no button at all.
        const QString folder = QFileInfo(currentPath_).dir().absolutePath();
        const QStringList videos = QDir(folder).entryList(
            {QStringLiteral("*.mp4"), QStringLiteral("*.mkv"), QStringLiteral("*.avi"), QStringLiteral("*.mov"),
             QStringLiteral("*.webm"), QStringLiteral("*.m4v"), QStringLiteral("*.ts")},
            QDir::Files);
        if (videos.size() >= 2 && storedIntroWindow(series).empty()) {
            rememberIntroWindow(series, snapshot_.positionSec, snapshot_.positionSec + deltaSeconds);
        }
    }
    app_.engine().seekBy(deltaSeconds);
    pokeHud();
}

void PlayerPage::seekTo(double seconds) {
    app_.engine().seekTo(seconds);
    pokeHud();
}

void PlayerPage::stepFrame(int direction) {
    app_.engine().stepFrame(direction);
    // The step pauses the picture and then settles; both change what the row and
    // its buttons should look like, and neither happens inside the click.
    updateFrameRow();
    updateFrameButtons();
}

void PlayerPage::updateFrameButtons() {
    if (!frameBack_ && !frameFwd_) return;
    const bool idle = !app_.engine().frameStepPending();
    if (frameBack_) frameBack_->setEnabled(idle);
    if (frameFwd_) frameFwd_->setEnabled(idle);
}

void PlayerPage::showInfoPanel() { showPanel(3); }

void PlayerPage::showSleepPanel() { showPanel(4); }

void PlayerPage::showShortcutsPanel() { showPanel(5); }

void PlayerPage::nudgeSpeed(double delta) {
    const double rate = std::clamp(app_.settings().speed + delta, 0.25, 4.0);
    app_.settings().speed = rate;
    app_.engine().setSpeed(rate);
    queuePerFileSave();
    emit toastRequested(app_.text("speed"), QStringLiteral("%1×").arg(rate), false);
}

void PlayerPage::setVolume(double volume) {
    app_.settings().volume = media::clampVolume(volume);
    app_.engine().setVolume(app_.settings().volume);
    app_.engine().setMuted(false);
    const int percent = media::volumePercent(app_.settings().volume);
    if (volumeSlider_ && std::abs(volumeSlider_->value() - percent) > 1) volumeSlider_->setValue(percent);
    if (volumeWarn_) volumeWarn_->setVisible(media::clippingRisk(app_.settings().volume));
    // The limiter has to follow the gain: it is part of the filter chain.
    app_.applyAudioSettings();
    queuePerFileSave();
}

void PlayerPage::toggleMute() {
    app_.settings().muted = !app_.settings().muted;
    app_.engine().setMuted(app_.settings().muted);
}

void PlayerPage::toggleSubtitles() {
    if (primaryCues_.empty()) {
        const auto record = app_.repository().findById(currentMediaId_);
        if (record && !record->subtitles.empty()) {
            const auto parsed = sub::parseFile(record->subtitles.front());
            if (parsed) {
                primaryCues_ = parsed.value().cues;
                overlay_->setPrimaryTrack(primaryCues_, subtitleDelay_);
                overlay_->setEnabled(true);
                return;
            }
        }
        return;
    }
    subtitlesVisible_ = !subtitlesVisible_;
    overlay_->setEnabled(subtitlesVisible_);
}

void PlayerPage::cycleAudioTrack() {
    int currentIndex = -1;
    std::vector<TrackInfo> audio;
    for (const auto& track : tracks_) {
        if (track.type == TrackType::Audio) {
            audio.push_back(track);
            if (track.selected) currentIndex = static_cast<int>(audio.size()) - 1;
        }
    }
    if (audio.size() < 2) return;
    const int nextIndex = (currentIndex + 1) % static_cast<int>(audio.size());
    const auto& chosen = audio[static_cast<size_t>(nextIndex)];
    app_.engine().setAudioTrack(chosen.id);
    if (!currentPath_.isEmpty() && !chosen.lang.empty()) {
        const auto record = app_.repository().findByPath(currentPath_.toStdString());
        const std::string showTitle = record ? record->title : std::string();
        const std::string seriesKey = SeriesAudioPrefs::seriesKeyFor(currentPath_.toStdString(), showTitle);
        app_.settings().seriesAudio.set(seriesKey, chosen.lang);
        app_.saveSettings();
        emit toastRequested(app_.text("audioTrack"), QString::fromStdString(chosen.lang), false);
    }
}

void PlayerPage::cycleSubtitleTrack() {
    std::vector<TrackInfo> subtitles;
    int currentIndex = -1;
    for (const auto& track : tracks_) {
        if (track.type == TrackType::Subtitle) {
            subtitles.push_back(track);
            if (track.selected) currentIndex = static_cast<int>(subtitles.size()) - 1;
        }
    }
    if (subtitles.empty()) return;
    const int nextIndex = (currentIndex + 1) % (static_cast<int>(subtitles.size()) + 1);
    if (nextIndex == static_cast<int>(subtitles.size())) {
        app_.engine().setSubtitleTrack(-1);
    } else {
        app_.engine().setSubtitleTrack(subtitles[static_cast<size_t>(nextIndex)].id);
    }
}

void PlayerPage::takeScreenshot() {
    if (currentPath_.isEmpty()) return;
    const QString path = app_.screenshotPath(QFileInfo(currentPath_).baseName());
    std::string error;
    if (app_.engine().captureScreenshot(path.toStdString(), true, error)) {
        emit toastRequested(app_.text("saved"), QFileInfo(path).fileName(), false);
    } else {
        emit toastRequested(app_.text("failed"), QString::fromStdString(error), true);
    }
}

void PlayerPage::startCompare() {
    // Every way out of this function writes compare-frames.txt, including the
    // ones that do nothing. Three CI runs were spent on a step that failed with
    // "the file was not written" while the app had quietly decided not to run the
    // comparison at all: an early return that says nothing looks exactly like a
    // proof that is broken, and it cost an hour each time.
    const auto writeVerdict = [this](const QString& line) {
        const QString path = QString::fromStdString(app_.paths().logDir) + QStringLiteral("/compare-frames.txt");
        QFile proof(path);
        if (!proof.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate)) {
            mss::diag::note("compare: could not write " + path.toStdString());
            return;
        }
        proof.write(QStringLiteral("# written by PlayerPage::startCompare - the verdict and the frame index of each half\n").toUtf8());
        proof.write(line.toUtf8());
        proof.write("\n");
        proof.flush();
        proof.close();
        mss::diag::note("compare: verdict " + line.toStdString());
    };

    if (currentPath_.isEmpty() || !app_.engine().isAvailable()) {
        writeVerdict(QStringLiteral("status=failed reason=no_media path=%1").arg(currentPath_));
        return;
    }
    if (!compareOverlay_) {
        compareOverlay_ = new CompareOverlay(videoHost_ ? static_cast<QWidget*>(videoHost_) : this);
    }
    // What he is judging is the upscaler, so the wipe compares the chain on against
    // the chain off and leaves every other picture stage exactly as he set it.
    // Clearing glsl-shaders is the only honest way to show what the chain does.
    const std::string liveMode = shaderActiveMode_;
    if (liveMode.empty()) {
        writeVerdict(QStringLiteral("status=failed reason=no_chain_active setting=%1")
                         .arg(QString::fromStdString(app_.settings().shaderMode)));
        emit toastRequested(app_.text("compare"), app_.text("compareNeedsEnhancement"), true);
        return;
    }
    // A started line goes down before the first grab: if the process dies between
    // the two halves the file says where it stopped instead of being absent.
    writeVerdict(QStringLiteral("status=started position=%1 mode=%2").arg(QString::number(positionSeconds(), 'f', 3),
                                                                        QString::fromStdString(liveMode)));
    // The frame has to be the same frame. Two captures a few hundred milliseconds
    // apart during playback are two different moments, and a comparison of two
    // moments proves nothing however convincing it looks. Pause, capture, clear the
    // chain, capture, restore both the chain and the play state.
    const bool wasPlaying = isPlaying();
    if (wasPlaying) togglePlayPause();
    const QString afterPath = app_.screenshotPath(QStringLiteral("compare-after"));
    const QString beforePath = app_.screenshotPath(QStringLiteral("compare-before"));
    // The frame is taken from the widget, not from mpv: mpv's screenshot command
    // blocks waiting for a render that this same thread has to do, so asking for one
    // from here deadlocks the app. The widget's own grab is the frame on screen.
    const QPixmap withChainPixmap = (videoHost_ ? static_cast<QWidget*>(videoHost_) : this)->grab();
    if (withChainPixmap.isNull() || !withChainPixmap.save(afterPath)) {
        if (wasPlaying) togglePlayPause();
        writeVerdict(QStringLiteral("status=failed reason=first_grab_failed null=%1 path=%2")
                         .arg(withChainPixmap.isNull() ? 1 : 0)
                         .arg(afterPath));
        emit toastRequested(app_.text("failed"), app_.text("compareCaptureFailed"), true);
        return;
    }
    const std::string frameWithChain = app_.engine().readProperty("estimated-frame-number");
    // A capture that can deadlock the render thread must not take the run with it:
    // if the second half has not landed in four seconds, say so in the same file so
    // the proof fails with a named error instead of sitting there until CI kills it.
    compareFinished_ = false;
    QTimer::singleShot(4000, this, [this, writeVerdict, liveMode, frameWithChain] {
        if (compareFinished_) return;
        mss::diag::note("compare: timed out holding the second frame");
        writeVerdict(QStringLiteral("status=failed reason=second_half_timeout mode=%1 with_chain=%2 without_chain=")
                         .arg(QString::fromStdString(liveMode), QString::fromStdString(frameWithChain)));
    });
    std::string applied;
    app_.engine().setShaders(std::string(), applied);
    QTimer::singleShot(400, this, [this, beforePath, afterPath, frameWithChain, liveMode, wasPlaying, writeVerdict] {
        const std::string frameWithoutChain = app_.engine().readProperty("estimated-frame-number");
        const QPixmap withoutChain = (videoHost_ ? static_cast<QWidget*>(videoHost_) : this)->grab();
        const bool ok = !withoutChain.isNull() && withoutChain.save(beforePath);
        // Back to the live mode, not to whatever the settings page says: the bar
        // button can have moved it since the setting was written.
        applyShaders(liveMode);
        // The frame index goes into a file as well as the log: a side-by-side of
        // two different frames is not evidence, and the file is what a proof reads.
        compareFinished_ = true;
        if (!ok) {
            writeVerdict(QStringLiteral("status=failed reason=second_grab_failed null=%1 path=%2 with_chain=%3 without_chain=%4")
                             .arg(withoutChain.isNull() ? 1 : 0)
                             .arg(beforePath, QString::fromStdString(frameWithChain),
                                  QString::fromStdString(frameWithoutChain)));
        } else {
            writeVerdict(QStringLiteral("status=ok position=%1 mode=%2 with_chain=%3 without_chain=%4")
                             .arg(QString::number(positionSeconds(), 'f', 3), QString::fromStdString(liveMode),
                                  QString::fromStdString(frameWithChain), QString::fromStdString(frameWithoutChain)));
        }
        if (wasPlaying) togglePlayPause();
        if (!ok) {
            emit toastRequested(app_.text("failed"), app_.text("compareCaptureFailed"), true);
            return;
        }
        auto* overlay = static_cast<CompareOverlay*>(compareOverlay_);
        overlay->setImages(QPixmap(beforePath), QPixmap(afterPath));
        overlay->setGeometry(videoHost_ ? videoHost_->geometry() : rect());
        overlay->raise();
        // The comparison is the thing being looked at: a countdown box left over
        // from a mode change would sit in the middle of it.
        if (enhanceCountdown_) enhanceCountdown_->hide();
        if (nextPrompt_) nextPrompt_->hide();
        if (introPrompt_) introPrompt_->hide();
    });
}

void PlayerPage::toggleAbLoop() {
    if (currentPath_.isEmpty()) return;
    if (abState_ == 0) {
        loopA_ = snapshot_.positionSec;
        abState_ = 1;
        app_.engine().setLoopRange(loopA_, loopA_);
        seekBar_->setLoopRange(loopA_, std::nullopt);
        emit toastRequested(app_.text("abLoop"), app_.text("abSetA").arg(formatTime(loopA_)), false);
    } else if (abState_ == 1) {
        const double b = snapshot_.positionSec;
        if (b > loopA_ + 0.5) {
            loopB_ = b;
            abState_ = 2;
            app_.engine().setLoopRange(loopA_, b);
            seekBar_->setLoopRange(loopA_, b);
            emit toastRequested(app_.text("abLoop"),
                                app_.text("abSetAB").arg(formatTime(loopA_), formatTime(b)), false);
        } else {
            // Saying nothing here is what a no-op control feels like: say why.
            emit toastRequested(app_.text("abLoop"), app_.text("abTooShort"), true);
        }
    } else {
        abState_ = 0;
        loopB_ = 0.0;
        app_.engine().clearLoopRange();
        seekBar_->setLoopRange(std::nullopt, std::nullopt);
        emit toastRequested(app_.text("abLoop"), app_.text("off"), false);
    }
    loopAActive_ = abState_ != 0;
    updateAbButton();
}

void PlayerPage::updateAbButton() {
    if (!abButton_) return;
    const auto& colors = Theme::instance().colors();
    abButton_->setText(abState_ == 1 ? QStringLiteral("A") : abState_ == 2 ? QStringLiteral("A\u00b7B")
                                                                          : QStringLiteral("A/B"));
    // The state is on the button, not only in a toast that has already gone: a
    // loop he cannot see the state of is a loop he will leave running by accident.
    abButton_->setStyleSheet(
        QStringLiteral("QPushButton { background: %1; color: %2; border: 1px solid %3; border-radius: 4px;"
                       " padding: 1px 7px; }")
            .arg(abState_ == 0 ? QStringLiteral("rgba(0,0,0,0.35)") : Theme::hex(colors.amber),
                 Theme::hex(abState_ == 0 ? colors.mut : colors.ink),
                 Theme::hex(abState_ == 0 ? colors.mut2 : colors.amber)));
}

void PlayerPage::updateFrameRow() {
    if (!frameRow_) return;
    // Only while paused, and only with something open: an empty player has no
    // frames to step through. Guarded: this runs on every snapshot, and asking
    // for the same visibility still re-runs the layout of the bar underneath.
    const bool wanted = !currentPath_.isEmpty() && !isPlaying();
    if (frameRow_->isVisible() != wanted) frameRow_->setVisible(wanted);
}

void PlayerPage::jumpBy(double seconds) {
    if (currentPath_.isEmpty() || snapshot_.durationSec <= 0.0) return;
    // A jump is not an intro skip. seekBy() learns from a deliberate forward jump
    // in the first minutes, and a "+5 minutes" button is not him skipping an
    // opening, so this seeks directly instead of going through that path.
    const double target = std::max(0.0, std::min(snapshot_.durationSec, snapshot_.positionSec + seconds));
    app_.engine().seekTo(target);
    pokeHud();
}

void PlayerPage::toggleCinema() { setCinema(!cinema_); }

void PlayerPage::setCinema(bool enabled) {
    cinema_ = enabled;
    if (hudTop_) hudTop_->setVisible(!enabled || hudVisible_);
    // Fullscreen used to switch the fit to Cover, which is mpv's panscan: it
    // scales the picture up and cuts the edges off to fill the screen. That is
    // the "strange zoom" he saw, and it is also why the subtitles went missing -
    // they are placed against the picture, and the picture no longer had a bottom
    // edge on screen. Fullscreen now keeps the whole frame and letterboxes it,
    // which is what every other player does.
    setFillScreen(enabled);
    updateContentRect();
    emit cinemaChanged(enabled);
    pokeHud();
}

void PlayerPage::setFillScreen(bool fill) {
    if (fill) {
        // The whole frame, letterboxed, and nothing else: no crop (that was
        // panscan) and no zoom carried in from the window. A zoom of 1.3 in a
        // window is a reasonable thing to have set; applied to a full screen it
        // is the picture blown up until the edges fall off, which is what he saw.
        applyFit(FitMode::Contain, 1.0);
        app_.engine().setVideoPan(0.0, 0.0);
        mss::diag::note("video: fit contain at 1.00 (fullscreen)");
        return;
    }
    applyFit(app_.settings().fit, app_.settings().zoom);
    app_.engine().setVideoPan(panX_, panY_);
    mss::diag::note("video: fit restored");
}

bool PlayerPage::eventFilter(QObject* watched, QEvent* event) {
    // The picture is a QOpenGLWidget child: it eats every mouse event, so the
    // page never saw a move and the bar never appeared over the video. Watch the
    // surface and the bar itself instead.
    if (watched == video_ || watched == videoHost_) {
        if (event->type() == QEvent::MouseMove || event->type() == QEvent::Enter) {
            // No note here: every note opens, writes and closes the log file, and
            // this runs on every mouse move. One drag across the picture was
            // hundreds of file writes on the thread that draws the video, which is
            // the drag he could feel.
            pokeHud();
        }
        else if (event->type() == QEvent::Leave) hudTimer_->start();
    } else if (watched == introPrompt_) {
        if (event->type() == QEvent::MouseButtonPress) {
            // One tap takes the skip. Ignoring it hides it once the window passes,
            // and it does not come back for this file.
            seekTo(introEnd_);
            if (!introFromChapter_) setIntroEntryState(seriesKey(), 1);  // taken: keep it for the series
            introDismissed_ = true;
            introPrompt_->hide();
            mss::diag::note("intro: taken, jumped to " + std::to_string(introEnd_));
            return true;
        }
    } else if (watched == nextPrompt_) {
        // Tapping it cancels. A prompt that swallows the tap and then advances
        // anyway starts an episode he is not there for.
        if (event->type() == QEvent::MouseButtonPress) {
            cancelNextEpisodePrompt();
            return true;
        }
    } else if (watched == hudBottom_ || watched == hudTop_) {
        if (event->type() == QEvent::Enter) {
            hudTimer_->stop();          // stay while the mouse is on the controls
        } else if (event->type() == QEvent::Leave) {
            hudTimer_->start();         // and leave two seconds after it goes
        }
    }
    return QWidget::eventFilter(watched, event);
}

void PlayerPage::setCompact(bool compact) {
    compact_ = compact;
    if (compact) {
        if (hudTop_) hudTop_->setVisible(false);
        if (hudBottom_) hudBottom_->setVisible(false);
        if (centerPlay_) centerPlay_->setVisible(false);
        hudTimer_->stop();
    } else {
        pokeHud();
    }
}

void PlayerPage::refreshTracks() {
    tracks_ = app_.engine().tracks();
    // The series' remembered audio language wins over the container default.
    if (!seriesAudioApplied_ && !currentPath_.isEmpty()) {
        seriesAudioApplied_ = true;
        const auto record = app_.repository().findByPath(currentPath_.toStdString());
        const std::string showTitle = record ? record->title : std::string();
        const std::string seriesKey = SeriesAudioPrefs::seriesKeyFor(currentPath_.toStdString(), showTitle);
        if (const auto wanted = app_.settings().seriesAudio.get(seriesKey)) {
            for (const auto& track : tracks_) {
                if (track.type != TrackType::Audio) continue;
                if (track.lang == *wanted && !track.selected) {
                    app_.engine().setAudioTrack(track.id);
                    break;
                }
            }
        }
    }
    if (panelStack_) {
        // Rebuild the audio page with the current track list.
        QWidget* audioPage = buildAudioPanel();
        QWidget* old = panelStack_->widget(2);
        panelStack_->insertWidget(2, audioPage);
        panelStack_->removeWidget(old);
        old->deleteLater();
    }
}

void PlayerPage::loadSidecarSubtitles(const QString& mediaPath) {
    if (sidecarsLoaded_) return;
    sidecarsLoaded_ = true;
    const auto files = fs::findSidecarSubtitles(mediaPath.toStdString());
    if (files.empty()) return;
    // Prefer an Arabic sidecar, then the first available file.
    std::string chosen = files.front();
    for (const auto& file : files) {
        if (file.find(".ar.") != std::string::npos) {
            chosen = file;
            break;
        }
    }
    const auto parsed = sub::parseFile(chosen);
    if (!parsed) return;
    primaryCues_ = parsed.value().cues;
    overlay_->setPrimaryTrack(primaryCues_, subtitleDelay_);
    overlay_->setEnabled(true);
    int trackId = -1;
    std::string error;
    app_.engine().addSubtitleFile(chosen, {}, trackId, error);
    emit toastRequested(app_.text("subFound"), QFileInfo(QString::fromStdString(chosen)).fileName(), false);
}

void PlayerPage::setEnhancementModeForProof(const std::string& mode) {
    app_.settings().shaderMode = mode;
    updateEnhancementButton();
    applyShaders(mode);
}

int PlayerPage::hostWidthForProof() const {
    return videoHost_ ? videoHost_->width() : 0;
}

QString PlayerPage::enhancementStateForProof() const {
    return enhanceButton_ ? enhanceButton_->text() : QString();
}

bool PlayerPage::shaderRunningForProof() const {
    return shaderActive_ && shaderNotRunning_.empty();
}

QString PlayerPage::errorText() const {
    return errorLabel_ ? errorLabel_->text() : QString();
}

bool PlayerPage::errorVisible() const {
    return errorOverlay_ && errorOverlay_->isVisible();
}

void PlayerPage::applySnapshot(const PlayerSnapshot& snapshot) {
    // A new picture size moves the letterbox, and the subtitles have to follow it.
    // Only the subtitle rectangle is touched here: the rest of updateContentRect
    // re-geometries the panels, and doing that from inside a snapshot handler put
    // the app on the floor right after the file loaded.
    const bool pictureResized = snapshot.width != snapshot_.width || snapshot.height != snapshot_.height;
    snapshot_ = snapshot;
    if (pictureResized && overlay_) overlay_->setContentRect(pictureRect());
    if (app_.remote().running()) {
        app_.remote().setState(title_, snapshot.state == PlaybackState::Playing, snapshot.positionSec,
                               snapshot.durationSec, snapshot.volume);
    }

    if (titleLabel_ && !title_.isEmpty() && titleLabel_->text() != title_) titleLabel_->setText(title_);
    if (metaLabel_) {
        const QString resolution = snapshot.width > 0 ? QStringLiteral("%1×%2").arg(snapshot.width).arg(snapshot.height)
                                                      : app_.text("noVideo");
        const QString meta = QStringLiteral("%1 · %2 · %3")
                                 .arg(resolution, QString::fromStdString(media::HwDecPolicy::describe(snapshot.hwdecActive)),
                                      app_.text("offline"));
        // A label set to the text it already has still costs a layout pass, and
        // this one only ever changes when the resolution or the decoder does.
        if (metaLabel_->text() != meta) metaLabel_->setText(meta);
    }

    // The frame row follows the play state: on screen while paused, gone while
    // the picture is moving. Its buttons come back when a step has landed.
    updateFrameRow();
    updateFrameButtons();

    // No file loaded means no timecodes anywhere on the bar. It used to keep the
    // last numbers of a file that had been stopped, so the bar read "0:03 / 2:00"
    // next to "Open a file to start playback" - two stories at once.
    const bool loaded = !currentPath_.isEmpty();
    if (seekBar_) {
        seekBar_->setDuration(loaded ? snapshot.durationSec : 0.0);
        seekBar_->setPosition(loaded ? snapshot.positionSec : 0.0);
        seekBar_->setBuffered(loaded ? snapshot.positionSec + snapshot.cachedSec : 0.0);
        seekBar_->setSeekEnabled(loaded && snapshot.durationSec > 0.0);
    }
    maybeOfferNextEpisode(snapshot);
    maybeOfferIntroSkip();
    // Every one of these used to be written on every snapshot, changed or not:
    // ten label sets and a rebuilt play icon, twenty to fifty times a second.
    const auto setIfChanged = [](QLabel* label, const QString& text) {
        if (label && label->text() != text) label->setText(text);
    };
    setIfChanged(infoRes_, QStringLiteral("%1×%2").arg(snapshot.width).arg(snapshot.height));
    setIfChanged(infoFps_, QString::number(snapshot.fps, 'f', 3));
    setIfChanged(infoDur_, formatTime(snapshot.durationSec));
    if (infoFile_ && !currentPath_.isEmpty()) setIfChanged(infoFile_, QFileInfo(currentPath_).fileName());
    setIfChanged(timeLabel_, formatTime(loaded ? snapshot.positionSec : 0.0));
    setIfChanged(durationLabel_, QStringLiteral("/ %1").arg(formatTime(loaded ? snapshot.durationSec : 0.0)));
    if (overlay_) overlay_->setPosition(snapshot.positionSec);
    if (playButton_) {
        // The icon is drawn from SVG, so it is cached and only swapped when the
        // state it shows actually flips.
        const int wanted = isPlaying() ? 1 : 0;
        if (playIconState_ != wanted) {
            playIconState_ = wanted;
            playButton_->setIcon(Icon::icon(isPlaying() ? QStringLiteral("pause") : QStringLiteral("play"), 16,
                                            Theme::instance().colors().ink));
        }
    }
    if (centerPlay_) {
        const bool wanted = !isPlaying() && !compact_ && snapshot.state != PlaybackState::Idle;
        if (centerPlay_->isVisible() != wanted) centerPlay_->setVisible(wanted);
    }

    // Persist progress every ~5 s so a crash never loses more than that.
    if (currentMediaId_ > 0 && snapshot.durationSec > 0.0 &&
        std::abs(snapshot.positionSec - lastSavedPosition_) > 5.0) {
        lastSavedPosition_ = snapshot.positionSec;
        app_.recordProgress(currentMediaId_, snapshot.positionSec, snapshot.durationSec);
    }

    if (!sidecarsLoaded_ && !sidecarLoadPending_ && snapshot.state != PlaybackState::Idle &&
        !currentPath_.isEmpty()) {
        // Not here. This runs inside the snapshot handler, on the turn the file
        // finished loading, and loading a subtitle from here hung the app: the
        // video is being configured on this thread at that moment, and anything
        // that touches mpv or repaints the window in the middle of it waits for a
        // thread that is waiting for this one. One turn later it is safe - the
        // same load from a timer has always worked.
        sidecarLoadPending_ = true;
        const QString media = currentPath_;
        // A moment, not a turn: at the turn the file finishes loading the video
        // output is still being configured, and touching mpv then is what hung.
        // Four hundred milliseconds in, the picture is running and the load is
        // the same one that has always worked from a timer.
        QTimer::singleShot(400, this, [this, media] {
            sidecarLoadPending_ = false;
            loadSidecarSubtitles(media);
        });
    }
    // An error the picture itself disproves. mpv reports "video output
    // initialization failed" while it is tearing down one video output and making
    // the next, then plays the file anyway - and the panel stayed up over a
    // working episode. If the file on screen is playing and the picture is
    // moving, the panel is wrong and comes down.
    if (errorOverlay_ && errorOverlay_->isVisible() && !currentPath_.isEmpty() &&
        snapshot.state == PlaybackState::Playing && snapshot.positionSec > 0.0) {
        errorOverlay_->hide();
        mss::diag::note("error panel cleared, the picture is playing: " + currentPath_.toStdString());
    }
    if (snapshot.state == PlaybackState::Ended) hudTimer_->stop();
}

}  // namespace mss::ui
