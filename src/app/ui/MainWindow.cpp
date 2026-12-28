#include "ui/MainWindow.h"

#include "mss/media/MpvLibrary.h"

#include <QAbstractButton>
#include <QApplication>
#include <QCloseEvent>
#include <QComboBox>
#include <QDir>
#include <QElapsedTimer>
#include <QScrollArea>
#include <QSlider>
#include <QTimer>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLineEdit>
#include <QTextEdit>
#include <QPlainTextEdit>
#include <QLabel>
#include <QMimeData>
#include <QPixmap>
#include <QPushButton>
#include <QShortcut>
#include <QStackedWidget>
#include <QStringList>
#include <QVBoxLayout>
#include <QVector>

#include "Application.h"
#include "mss/core/Types.h"
#include "mss/core/Fs.h"
#include "ui/Icons.h"
#include "ui/Pages.h"
#include "ui/Theme.h"
#include "Diagnostics.h"
#include "mss/net/RemoteControl.h"

// Bumped with every build that carries something he can see: it is what makes the
// "what is new" line appear exactly once per install.
static constexpr const char* kBuildTag = "2026-12-25b";
#include "ui/Widgets.h"
#include "mss/settings/Settings.h"
#include "mss/core/I18n.h"
#include <QFile>
#include <QScreen>
#include "ui/player/PlayerPage.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <memory>
#include <vector>

namespace mss::ui {
namespace {

QPushButton* railButton(const QString& icon, const QString& label, QWidget* parent, int height = 62) {
    auto* button = new QPushButton(parent);
    button->setCheckable(true);
    button->setFixedHeight(height);
    button->setCursor(Qt::PointingHandCursor);
    button->setStyleSheet(QStringLiteral(
                              "QPushButton { border: none; border-left: 2px solid transparent; color: %1; font-size: 9px; }"
                              "QPushButton:hover { background: %2; color: %3; }"
                              "QPushButton:checked { border-left: 2px solid %4; color: %4; background: %5; }")
                              .arg(Theme::hex(Theme::instance().colors().mut),
                                   Theme::hex(Theme::instance().colors().raised),
                                   Theme::hex(Theme::instance().colors().txt),
                                   Theme::hex(Theme::instance().colors().amber),
                                   Theme::rgba(Theme::instance().colors().amber, 0.08)));
    button->setIcon(Icon::icon(icon, 18, Theme::instance().colors().mut));
    button->setIconSize(QSize(18, 18));
    button->setText(label);
    return button;
}

}  // namespace

MainWindow::MainWindow(app::Application& app, QWidget* parent) : QMainWindow(parent), app_(app) {
    setWindowTitle(QStringLiteral("MSS Player"));
    setMinimumSize(1000, 620);
    resize(1280, 780);
    setAcceptDrops(true);
    setStyleSheet(Theme::instance().styleSheet());

    buildUi();
    buildShortcuts();
    applyLanguage();

    connect(&app_, &app::Application::libraryChanged, this, [this] {
        if (home_) home_->refresh();
        if (library_) library_->refresh();
        if (playlists_) playlists_->refresh();
    });
    connect(&app_, &app::Application::toast, this, [this](const QString& title, const QString& body, bool warning) {
        if (toasts_) toasts_->showToast(title, body, warning);
    });
    connect(&app_, &app::Application::playbackRequested, this, [this](const QString& path, double start) {
        enterPlayer(path, start);
    });

    // What changed, once per build. He installs each build by hand and otherwise
    // has no way to tell what moved; a build that says nothing feels like a
    // download, and a build that says two things feels like a gift.
    QTimer::singleShot(1400, this, [this] {
        if (app_.settings().lastSeenBuild == std::string(kBuildTag)) return;
        app_.settings().lastSeenBuild = kBuildTag;
        app_.saveSettings();
        mss::diag::note("whats-new: shown for build " + std::string(kBuildTag));
        // A file, not a log line: the CI counts this, and a check that reads the
        // wrong sink passes on zero and proves nothing.
        QFile marker(QString::fromStdString(app_.paths().logDir + "/whats-new.txt"));
        if (marker.open(QIODevice::Append | QIODevice::Text)) {
            marker.write(QString::fromStdString(std::string(kBuildTag) + "\n").toUtf8());
            marker.close();
        }
        app_.toast(app_.text("whatsNewTitle"), app_.text("whatsNewBody"), false);
    });
}

MainWindow::~MainWindow() = default;

void MainWindow::buildUi() {
    root_ = new QWidget(this);
    root_->setObjectName(QStringLiteral("Root"));
    auto* rootLayout = new QVBoxLayout(root_);
    rootLayout->setContentsMargins(0, 0, 0, 0);
    rootLayout->setSpacing(0);

    // ---- title bar ------------------------------------------------------
    titleBar_ = new QWidget(root_);
    titleBar_->setObjectName(QStringLiteral("TitleBar"));
    titleBar_->setFixedHeight(38);
    auto* titleLayout = new QHBoxLayout(titleBar_);
    titleLayout->setContentsMargins(12, 0, 8, 0);
    titleLayout->setSpacing(8);

    auto* mark = new QLabel(titleBar_);
    mark->setPixmap(Icon::pixmap(QStringLiteral("mark"), 18, Theme::instance().colors().amber));
    titleLayout->addWidget(mark);
    auto* brand = new QLabel(QStringLiteral("MSS"), titleBar_);
    brand->setFont(Theme::instance().displayFont(12, QFont::Bold));
    brand->setStyleSheet(QStringLiteral("color:%1; letter-spacing:2px;").arg(Theme::hex(Theme::instance().colors().amber)));
    titleLayout->addWidget(brand);

    auto* divider = new QFrame(titleBar_);
    divider->setFixedSize(1, 16);
    divider->setStyleSheet(QStringLiteral("background:%1;").arg(Theme::hex(Theme::instance().colors().line)));
    titleLayout->addWidget(divider);

    crumb_ = new QLabel(titleBar_);
    crumb_->setFont(Theme::instance().uiFont(11));
    crumb_->setStyleSheet(QStringLiteral("color:%1;").arg(Theme::hex(Theme::instance().colors().mut)));
    titleLayout->addWidget(crumb_, 1);

    // The badge used to say OFFLINE, which claims a measurement nobody took.
    // It now says what is actually true of this build, and the tooltip carries
    // the two things that can touch the network at all, in plain words.
    auto* offlineDot = new QLabel(QStringLiteral("●"), titleBar_);
    offlineDot->setStyleSheet(QStringLiteral("color:%1;").arg(Theme::hex(Theme::instance().colors().amber)));
    offlineDot->setToolTip(app_.text("offlineHint"));
    titleLayout->addWidget(offlineDot);
    offlineLabel_ = new QLabel(app_.text("offlineBadge"), titleBar_);
    offlineLabel_->setFont(Theme::instance().monoFont(9));
    offlineLabel_->setStyleSheet(QStringLiteral("color:%1;").arg(Theme::hex(Theme::instance().colors().amber)));
    offlineLabel_->setToolTip(app_.text("offlineHint"));
    titleLayout->addWidget(offlineLabel_);

    languageButton_ = new QPushButton(QStringLiteral("ع"), titleBar_);
    languageButton_->setFixedSize(28, 22);
    languageButton_->setFont(Theme::instance().uiFont(11));
    languageButton_->setToolTip(app_.text("language"));
    connect(languageButton_, &QPushButton::clicked, this, [this] {
        app_.setLanguage(app_.settings().language == Language::Arabic ? Language::English : Language::Arabic);
        applyLanguage();
    });
    titleLayout->addWidget(languageButton_);

    auto* miniButton = new IconBtn(QStringLiteral("mini"), app_.text("mini"), 13, titleBar_);
    connect(miniButton, &QToolButton::clicked, this, &MainWindow::toggleMiniPlayer);
    titleLayout->addWidget(miniButton);
    auto* fullButton = new IconBtn(QStringLiteral("expand"), app_.text("fullscreen"), 13, titleBar_);
    connect(fullButton, &QToolButton::clicked, this, &MainWindow::toggleFullscreen);
    titleLayout->addWidget(fullButton);
    auto* stopButton = new IconBtn(QStringLiteral("x"), app_.text("stop"), 13, titleBar_);
    connect(stopButton, &QToolButton::clicked, this, [this] {
        if (player_) player_->stopPlayback();
        exitPlayer();
    });
    titleLayout->addWidget(stopButton);

    rootLayout->addWidget(titleBar_);

    // ---- body -----------------------------------------------------------
    auto* body = new QWidget(root_);
    auto* bodyLayout = new QHBoxLayout(body);
    bodyLayout->setContentsMargins(0, 0, 0, 0);
    bodyLayout->setSpacing(0);

    rail_ = new QWidget(body);
    rail_->setObjectName(QStringLiteral("Rail"));
    rail_->setFixedWidth(76);
    auto* railLayout = new QVBoxLayout(rail_);
    railLayout->setContentsMargins(0, 6, 0, 10);
    railLayout->setSpacing(0);

    struct NavItem {
        const char* icon;
        const char* key;
    };
    const NavItem nav[] = {{"home", "home"}, {"film", "library"}, {"list", "playlists"}, {"gear", "settings"},
                           {"gauge", "toolbox"}};
    for (int i = 0; i < 5; ++i) {
        auto* button = railButton(QString::fromLatin1(nav[i].icon), app_.text(nav[i].key), rail_);
        button->setProperty("page", i);
        connect(button, &QPushButton::clicked, this, [this, i] { setPage(i); });
        railLayout->addWidget(button);
    }
    railLayout->addStretch(1);

    body_ = body;
    pages_ = new QStackedWidget(body);
    createPages();

    bodyLayout->addWidget(rail_);
    bodyLayout->addWidget(pages_, 1);
    rootLayout->addWidget(body, 1);

    // ---- player overlay -------------------------------------------------
    playerHost_ = new QWidget(root_);
    playerHost_->setObjectName(QStringLiteral("PlayerHost"));
    auto* playerLayout = new QVBoxLayout(playerHost_);
    playerLayout->setContentsMargins(0, 0, 0, 0);
    player_ = new PlayerPage(app_, playerHost_);
    playerLayout->addWidget(player_);
    playerHost_->hide();
    rootLayout->addWidget(playerHost_, 1);

    connect(player_, &PlayerPage::exitRequested, this, &MainWindow::exitPlayer);
    connect(player_, &PlayerPage::fullscreenRequested, this, &MainWindow::toggleFullscreen);
    connect(player_, &PlayerPage::miniRequested, this, &MainWindow::toggleMiniPlayer);
    connect(player_, &PlayerPage::cinemaChanged, this, &MainWindow::applyCinema);
    connect(player_, &PlayerPage::titleChanged, this, [this](const QString& title) {
        crumb_->setText(title);
        setWindowTitle(title.isEmpty() ? QStringLiteral("MSS Player") : QStringLiteral("%1 — MSS Player").arg(title));
    });
    connect(player_, &PlayerPage::toastRequested, this,
            [this](const QString& title, const QString& body, bool warning) { toasts_->showToast(title, body, warning); });

    // The phone remote only forwards what the player already does.
    connect(&app_.remote(), &app::RemoteServer::command, this, [this](int kind, double value, int track) {
        (void)track;
        if (!player_) return;
        using Kind = net::RemoteCommandKind;
        switch (static_cast<Kind>(kind)) {
            case Kind::PlayPause: player_->togglePlayPause(); break;
            case Kind::Play:
                if (!player_->isPlaying()) player_->togglePlayPause();
                break;
            case Kind::Pause:
                if (player_->isPlaying()) player_->togglePlayPause();
                break;
            case Kind::Seek: player_->seekTo(value); break;
            case Kind::SeekBy: player_->seekBy(value); break;
            case Kind::Volume: player_->setVolume(value); break;
            case Kind::Subtitle: player_->toggleSubtitles(); break;
            default: break;
        }
    });
    connect(&app_.remote(), &app::RemoteServer::fullscreenRequested, this, &MainWindow::toggleFullscreen);

    toasts_ = new ToastHost(root_);
    toasts_->raise();

    // No mpv-2.dll means no playback at all. Say it on screen at startup instead
    // of failing quietly the first time a file is opened.
    if (!app_.engine().isAvailable()) {
        // The reason matters: "not next to the exe" and "there but Windows
        // refused to load it" look identical to the user and need different
        // answers. Show what the loader actually said.
        const QString reason = QString::fromStdString(media::MpvLibrary::instance().error()).trimmed();
        const QString body = reason.isEmpty() ? app_.text("engineMissingBody").arg(app_.text("unsupported"))
                                              : app_.text("engineMissingBody").arg(reason);
        toasts_->showToast(app_.text("engineMissing"), body, true, 20000);
        mss::diag::note("engine: libmpv unavailable at startup - playback is disabled: " + reason.toStdString());
    }

    setCentralWidget(root_);
    setPage(0);
    updateHeader();
}

void MainWindow::buildShortcuts() {
    const Settings& settings = app_.settings();
    auto add = [this](const QString& keys, std::function<void()> action) {
        if (keys.isEmpty()) return;
        auto* shortcut = new QShortcut(QKeySequence(keys), this);
        shortcut->setContext(Qt::ApplicationShortcut);
        // A single letter must never fire while he is typing in a field: the
        // search box, a rename, a note. Every letter key in the app goes through
        // here, so the guard is in one place rather than thirty.
        connect(shortcut, &QShortcut::activated, this, [action = std::move(action)] {
            QWidget* focus = QApplication::focusWidget();
            if (qobject_cast<QLineEdit*>(focus) || qobject_cast<QTextEdit*>(focus) ||
                qobject_cast<QPlainTextEdit*>(focus)) {
                return;
            }
            action();
        });
    };

    add(QKeySequence(settings.shortcutFor("playPause").c_str()).toString(), [this] {
        if (player_) player_->togglePlayPause();
    });
    add(settings.shortcutFor("seekBack").c_str(), [this] { if (player_) player_->seekBy(-10.0); });
    add(settings.shortcutFor("seekFwd").c_str(), [this] { if (player_) player_->seekBy(10.0); });
    add(QStringLiteral("PgDown"), [this] { if (player_) player_->skipChapter(1); });
    // Zoom, pan and the fit cycle live on the picture with the rest: he should
    // never have to leave the video to change how it fills the screen.
    add(QStringLiteral("Ctrl+="), [this] { if (player_) player_->nudgeZoom(0.1); });
    add(QStringLiteral("Ctrl+-"), [this] { if (player_) player_->nudgeZoom(-0.1); });
    add(QStringLiteral("Ctrl+0"), [this] { if (player_) player_->resetView(); });
    add(QStringLiteral("X"), [this] { if (player_) player_->cycleFit(); });
    add(QStringLiteral("E"), [this] { if (player_) player_->cycleEnhancement(); });
    add(QStringLiteral("O"), [this] { if (player_) player_->takeIntroSkip(); });
    add(QStringLiteral("Q"), [this] { if (player_) player_->toggleQuickPanel(); });
    add(QStringLiteral("Alt+Left"), [this] { if (player_) player_->panBy(-0.1, 0.0); });
    add(QStringLiteral("Alt+Right"), [this] { if (player_) player_->panBy(0.1, 0.0); });
    add(QStringLiteral("Alt+Up"), [this] { if (player_) player_->panBy(0.0, 0.1); });
    add(QStringLiteral("Alt+Down"), [this] { if (player_) player_->panBy(0.0, -0.1); });
    add(QStringLiteral("PgUp"), [this] { if (player_) player_->skipChapter(-1); });
    // The jump ladder the reference players have: 10 s on the arrows, a minute
    // with Shift, five minutes with Ctrl. No configuring, no menu.
    add(QStringLiteral("Shift+Right"), [this] { if (player_) player_->seekBy(60.0); });
    add(QStringLiteral("Shift+Left"), [this] { if (player_) player_->seekBy(-60.0); });
    add(QStringLiteral("Ctrl+Right"), [this] { if (player_) player_->seekBy(300.0); });
    add(QStringLiteral("Ctrl+Left"), [this] { if (player_) player_->seekBy(-300.0); });
    // Subtitle sync on two keys, with the number on screen. The slider in the
    // panel is not reachable while an episode is running.
    add(QStringLiteral("H"), [this] { if (player_) player_->nudgeSubtitleDelay(0.2); });
    add(QStringLiteral("G"), [this] { if (player_) player_->nudgeSubtitleDelay(-0.2); });
    add(settings.shortcutFor("volUp").c_str(), [this] { if (player_) player_->setVolume(app_.settings().volume + 0.05); });
    add(settings.shortcutFor("volDown").c_str(), [this] { if (player_) player_->setVolume(app_.settings().volume - 0.05); });
    add(settings.shortcutFor("mute").c_str(), [this] { if (player_) player_->toggleMute(); });
    add(settings.shortcutFor("fullscreen").c_str(), [this] { toggleFullscreen(); });
    add(settings.shortcutFor("subs").c_str(), [this] { if (player_) player_->toggleSubtitles(); });
    add(settings.shortcutFor("theatre").c_str(), [this] { if (player_) player_->toggleCinema(); });
    add(settings.shortcutFor("mini").c_str(), [this] { toggleMiniPlayer(); });
    add(settings.shortcutFor("screenshot").c_str(), [this] { if (player_) player_->takeScreenshot(); });
    add(settings.shortcutFor("ab").c_str(), [this] { if (player_) player_->toggleAbLoop(); });
    add(settings.shortcutFor("prev").c_str(), [this] { if (player_) player_->seekBy(-30.0); });
    add(settings.shortcutFor("next").c_str(), [this] { if (player_) player_->seekBy(30.0); });
    add(settings.shortcutFor("frameBack").c_str(), [this] { if (player_) player_->stepFrame(-1); });
    add(settings.shortcutFor("frameFwd").c_str(), [this] { if (player_) player_->stepFrame(1); });
    add(settings.shortcutFor("speedUp").c_str(), [this] { if (player_) player_->nudgeSpeed(0.25); });
    add(settings.shortcutFor("speedDown").c_str(), [this] { if (player_) player_->nudgeSpeed(-0.25); });
    add(settings.shortcutFor("cycleSubs").c_str(), [this] { if (player_) player_->cycleSubtitleTrack(); });
    add(settings.shortcutFor("cycleAudio").c_str(), [this] { if (player_) player_->cycleAudioTrack(); });
    add(settings.shortcutFor("compare").c_str(), [this] { if (player_) player_->startCompare(); });
    add(settings.shortcutFor("info").c_str(), [this] { if (player_) player_->showInfoPanel(); });
    add(settings.shortcutFor("open").c_str(), [this] {
        const QString file = pickMediaFile(this, app_.text("openFile"));
        if (!file.isEmpty()) openPath(file);
    });
    add(settings.shortcutFor("sleep").c_str(), [this] { if (player_) player_->showSleepPanel(); });
    add(settings.shortcutFor("shortcuts").c_str(), [this] { if (player_) player_->showShortcutsPanel(); });
    add(settings.shortcutFor("nightMode").c_str(), [this] {
        app_.settings().nightMode = !app_.settings().nightMode;
        app_.applyAudioSettings();
        app_.saveSettings();
        toasts_->showToast(app_.text("nightMode"), app_.settings().nightMode ? app_.text("on") : app_.text("off"),
                           false, 2200);
    });
    add(settings.shortcutFor("alwaysOnTop").c_str(), [this] {
        app_.settings().alwaysOnTop = !app_.settings().alwaysOnTop;
        app_.saveSettings();
        applyAlwaysOnTop();
        toasts_->showToast(app_.text("alwaysOnTop"), app_.settings().alwaysOnTop ? app_.text("on") : app_.text("off"),
                           false, 2200);
    });
    add(settings.shortcutFor("cycleSubs").c_str(), [this] { if (player_) player_->cycleSubtitleTrack(); });
    add(settings.shortcutFor("cycleAudio").c_str(), [this] { if (player_) player_->cycleAudioTrack(); });
    add(settings.shortcutFor("open").c_str(), [this] {
        // Same helper as the buttons: the shortcut was the one place still
        // building its own dialog, with no filter and no remembered folder.
        const QString file = pickMediaFile(this, app_.text("openFile"));
        if (!file.isEmpty()) openPath(file);
    });
}

void MainWindow::createPages() {
    // The page widgets build their labels once, so switching language rebuilds
    // them; refresh() alone would leave the old language in place.
    while (pages_->count() > 0) {
        QWidget* page = pages_->widget(0);
        pages_->removeWidget(page);
        page->deleteLater();
    }
    home_ = nullptr;
    library_ = nullptr;
    playlists_ = nullptr;
    settings_ = nullptr;
    tools_ = nullptr;

    home_ = new HomePage(app_, pages_);
    library_ = new LibraryPage(app_, pages_);
    playlists_ = new PlaylistsPage(app_, pages_);
    settings_ = new SettingsPage(app_, pages_);
    tools_ = new ToolsPage(app_, pages_);
    pages_->addWidget(home_);
    pages_->addWidget(library_);
    pages_->addWidget(playlists_);
    pages_->addWidget(settings_);
    pages_->addWidget(tools_);

    const char* railKeys[] = {"home", "library", "playlists", "settings", "toolbox"};
    if (rail_) {
        const auto buttons = rail_->findChildren<QPushButton*>();
        for (auto* button : buttons) {
            const int page = button->property("page").toInt();
            if (page >= 0 && page < 5) button->setText(app_.text(railKeys[page]));
        }
    }

    connect(home_, &HomePage::playRequested, this, [this](qint64 id) { app_.playMedia(id); });
    connect(home_, &HomePage::openFolderRequested, this, [this] {
        const QString folder = QFileDialog::getExistingDirectory(this, app_.text("openFolder"));
        if (folder.isEmpty()) return;
        mss::diag::note("open folder: " + folder.toStdString());
        // Indexing runs on this thread, so show the folder was taken before it
        // starts; otherwise a slow disk looks like a dead button.
        toasts_->showToast(app_.text("openFolder"), folder, false);
        QTimer::singleShot(0, this, [this, folder] {
            QString error;
            if (!app_.addFolder(folder, true, error)) {
                toasts_->showToast(app_.text("failed"), error.isEmpty() ? folder : error, true);
                return;
            }
            mss::diag::note("open folder: indexed " + folder.toStdString());
            toasts_->showToast(app_.text("addedFolder"), folder, false);
        });
    });
    connect(home_, &HomePage::openFileRequested, this, [this] {
        const QString file = pickMediaFile(this, app_.text("openFile"));
        if (!file.isEmpty()) openPath(file);
    });
    connect(home_, &HomePage::navigateRequested, this, &MainWindow::setPage);
    connect(library_, &LibraryPage::playRequested, this, [this](qint64 id) { app_.playMedia(id); });
    connect(library_, &LibraryPage::networkPlayRequested, this, [this](const QString& url) { enterPlayer(url); });
    connect(playlists_, &PlaylistsPage::playRequested, this, [this](qint64 id) { app_.playMedia(id); });
    connect(player_, &PlayerPage::settingsRequested, this, [this] {
        if (isFullScreen()) toggleFullscreen();
        setPage(3);
        if (settings_) settings_->selectCategory(1);   // Playback: volume, picture, default player
    });
    connect(settings_, &SettingsPage::languageChanged, this, &MainWindow::applyLanguage);
    connect(settings_, &SettingsPage::libraryChanged, this, [this] { home_->refresh(); library_->refresh(); });

}

void MainWindow::setPage(int index) {
    if (index < 0 || index > 3) return;
    currentPage_ = index;
    pages_->setCurrentIndex(index);
    playerHost_->hide();
    if (body_) body_->show();
    pages_->show();
    rail_->show();
    for (auto* button : rail_->findChildren<QPushButton*>()) {
        button->setChecked(button->property("page").toInt() == index);
    }
    updateHeader();
}

void MainWindow::updateHeader() {
    static const char* keys[] = {"home", "library", "playlists", "settings"};
    if (playerHost_ && playerHost_->isVisible()) return;
    crumb_->setText(app_.text(keys[std::min(3, std::max(0, currentPage_))]));
    setWindowTitle(QStringLiteral("MSS Player"));
}

void MainWindow::enterPlayer(const QString& path, double startPosition) {
    if (!player_) return;
    if (mini_) toggleMiniPlayer();
    if (body_) body_->hide();
    pages_->hide();
    playerHost_->show();
    player_->show();
    player_->raise();
    player_->playPath(path, startPosition < 0.0 ? 0.0 : startPosition);
    setWindowTitle(QStringLiteral("%1 — MSS Player").arg(player_->currentTitle()));
}

void MainWindow::exitPlayer() {
    if (player_) player_->stopPlayback();
    if (mini_) toggleMiniPlayer();
    playerHost_->hide();
    setPage(currentPage_);
    if (home_) home_->refresh();
}

void MainWindow::openPaths(const QStringList& paths) {
    if (paths.isEmpty()) return;
    if (paths.size() > 1) {
        toasts_->showToast(app_.text("openFile"), app_.text("multipleFiles").arg(paths.size()), false, 4000);
    }
    openPath(paths.first());
}

void MainWindow::openPath(const QString& path) {
    mss::diag::note("open: picked " + path.toStdString());
    if (!fs::isMediaFile(path.toStdString())) {
        toasts_->showToast(app_.text("unsupported"), path, true);
        return;
    }
    if (!app_.playPath(path)) {
        // The click must never end with nothing on screen.
        toasts_->showToast(app_.text("failed"), path, true);
    }
}

void MainWindow::toggleFullscreen() {
    if (isFullScreen()) {
        showNormal();
        if (player_) player_->setCinema(cinema_);
    } else {
        showFullScreen();
        if (player_) player_->setCinema(true);
    }
}

void MainWindow::toggleMiniPlayer() {
    if (!player_ || !player_->isVisible()) return;
    mini_ = !mini_;
    if (mini_) {
        if (!miniWindow_) {
            Qt::WindowFlags flags = Qt::Tool | Qt::FramelessWindowHint;
            if (app_.settings().alwaysOnTop) flags |= Qt::WindowStaysOnTopHint;
            miniWindow_ = new QWidget(nullptr, flags);
            miniWindow_->setStyleSheet(Theme::instance().styleSheet());
            miniWindow_->resize(460, 280);
            auto* layout = new QVBoxLayout(miniWindow_);
            layout->setContentsMargins(0, 0, 0, 0);
            layout->addWidget(player_);
        }
        playerHost_->hide();
        pages_->show();
        rail_->show();
        miniWindow_->show();
        player_->setCompact(true);
        player_->show();
        const QRect screen = QApplication::primaryScreen()->availableGeometry();
        miniWindow_->move(screen.right() - miniWindow_->width() - 24, screen.bottom() - miniWindow_->height() - 24);
        toasts_->showToast(app_.text("mini"), app_.text("mini"), false, 2500);
    } else {
        if (miniWindow_) miniWindow_->hide();
        auto* layout = qobject_cast<QVBoxLayout*>(playerHost_->layout());
        if (layout) layout->addWidget(player_);
        player_->setCompact(false);
        if (body_) body_->hide();
        playerHost_->show();
        pages_->hide();
        player_->show();
    }
}

void MainWindow::applyAlwaysOnTop() {
    if (!miniWindow_) return;
    const bool on = app_.settings().alwaysOnTop;
    const bool wasVisible = miniWindow_->isVisible();
    miniWindow_->setWindowFlag(Qt::WindowStaysOnTopHint, on);
    if (wasVisible) {
        miniWindow_->show();  // re-showing applies the new window flag
        miniWindow_->raise();
    }
}

void MainWindow::applyLanguage() {
    const bool rtl = app_.settings().language == Language::Arabic;
    Theme::instance().setRtl(rtl);
    QApplication::setLayoutDirection(rtl ? Qt::RightToLeft : Qt::LeftToRight);
    setStyleSheet(Theme::instance().styleSheet());
    if (languageButton_) languageButton_->setText(rtl ? QStringLiteral("EN") : QStringLiteral("ع"));
    if (offlineLabel_) {
        offlineLabel_->setText(app_.text("offlineBadge"));
        offlineLabel_->setToolTip(app_.text("offlineHint"));
    }
    // Called from the settings page's own signal, so rebuild once it returns.
    QTimer::singleShot(0, this, [this] {
        if (!pages_) return;
        createPages();
        // A rebuild must not pull the user out of the player.
        if (!(playerHost_ && playerHost_->isVisible())) setPage(currentPage_);
    });
    updateHeader();
    app_.saveSettings();
}

void MainWindow::applyCinema(bool enabled) {
    cinema_ = enabled;
    if (rail_) rail_->setVisible(!enabled);
    if (titleBar_) titleBar_->setVisible(!enabled);
}

void MainWindow::closeEvent(QCloseEvent* event) {
    app_.saveSettings();
    if (player_) player_->stopPlayback();
    QMainWindow::closeEvent(event);
}

void MainWindow::dragEnterEvent(QDragEnterEvent* event) {
    if (event->mimeData()->hasUrls()) event->acceptProposedAction();
}

void MainWindow::dropEvent(QDropEvent* event) {
    const auto urls = event->mimeData()->urls();
    if (urls.isEmpty()) return;
    QStringList files;
    for (const auto& url : urls) {
        const QString path = url.toLocalFile();
        if (path.isEmpty()) continue;
        if (QFileInfo(path).isDir()) {
            QString error;
            if (app_.addFolder(path, true, error)) toasts_->showToast(app_.text("addedFolder"), path, false);
            else toasts_->showToast(app_.text("failed"), error, true);
            continue;
        }
        files.append(path);
    }
    openPaths(files);
}

// A Windows path is full of backslashes; written raw into JSON it makes the file
// unreadable for any strict parser, so escape what the format requires.
static QString jsonEscape(const QString& value) {
    QString out;
    out.reserve(value.size() + 8);
    for (const QChar ch : value) {
        switch (ch.unicode()) {
        case '\\': out += QStringLiteral("\\\\"); break;
        case '"': out += QStringLiteral("\\\""); break;
        case '\n': out += QStringLiteral("\\n"); break;
        case '\r': out += QStringLiteral("\\r"); break;
        case '\t': out += QStringLiteral("\\t"); break;
        default: out += ch; break;
        }
    }
    return out;
}

void MainWindow::runSelfTest(const QString& dir, const QString& videoPath) {
    QDir().mkpath(dir);
    if (!videoPath.isEmpty()) openPath(videoPath);
    auto samples = std::make_shared<std::vector<double>>();
    auto elapsed = std::make_shared<int>(0);
    auto* timer = new QTimer(this);
    timer->setInterval(600);
    connect(timer, &QTimer::timeout, this, [this, timer, samples, elapsed, dir, videoPath] {
        if (player_) samples->push_back(player_->positionSeconds());
        *elapsed += 600;
        if (*elapsed < 13000) return;
        timer->stop();
        timer->deleteLater();

        const double first = samples->empty() ? 0.0 : samples->front();
        double last = 0.0;
        for (const double value : *samples) last = std::max(last, value);
        const bool advanced = last > first + 2.0;
        const bool subtitles = player_ && player_->subtitlesVisible();
        const double duration = player_ ? player_->durationSeconds() : 0.0;

        player_->setVolume(1.5);
        const double at150 = player_ ? player_->currentVolume() : 0.0;
        player_->setVolume(1.0);
        const double backTo100 = player_ ? player_->currentVolume() : 0.0;

        setPage(3);
        const bool settingsPage = pages_ && pages_->currentIndex() == 3;
        setPage(0);
        app_.saveSettings();

        const bool passed = advanced && subtitles && std::fabs(at150 - 1.5) < 0.001 && std::fabs(backTo100 - 1.0) < 0.001 && settingsPage && duration > 1.0;
        QStringList json;
        json << QStringLiteral("{");
        json << QStringLiteral("  \"passed\": %1,").arg(passed ? QStringLiteral("true") : QStringLiteral("false"));
        json << QStringLiteral("  \"file\": \"%1\",").arg(jsonEscape(videoPath));
        json << QStringLiteral("  \"durationSec\": %1,").arg(duration, 0, 'f', 2);
        json << QStringLiteral("  \"firstPosition\": %1,").arg(first, 0, 'f', 2);
        json << QStringLiteral("  \"lastPosition\": %1,").arg(last, 0, 'f', 2);
        json << QStringLiteral("  \"positionAdvanced\": %1,").arg(advanced ? QStringLiteral("true") : QStringLiteral("false"));
        json << QStringLiteral("  \"samples\": %1,").arg(samples->size());
        json << QStringLiteral("  \"subtitlesVisible\": %1,").arg(subtitles ? QStringLiteral("true") : QStringLiteral("false"));
        json << QStringLiteral("  \"volumeAt150\": %1,").arg(at150, 0, 'f', 2);
        json << QStringLiteral("  \"volumeBackTo100\": %1,").arg(backTo100, 0, 'f', 2);
        json << QStringLiteral("  \"settingsPageVisited\": %1,").arg(settingsPage ? QStringLiteral("true") : QStringLiteral("false"));
        json << QStringLiteral("  \"playbackState\": %1,").arg(player_ ? player_->playbackStateCode() : -1);
        json << QStringLiteral("  \"hwdecActive\": \"%1\"").arg(player_ ? player_->hwdecActive() : QString());
        json << QStringLiteral("}");
        QFile file(dir + "/selftest.json");
        if (file.open(QIODevice::WriteOnly | QIODevice::Text)) {
            file.write(json.join('\n').toUtf8());
            file.close();
        }
        mss::diag::note("selftest: " + (passed ? std::string("passed") : std::string("failed")));
        QCoreApplication::exit(passed ? 0 : 2);
    });
    timer->start();
}

void MainWindow::runSelfTestVerify(const QString& dir) {
    QDir().mkpath(dir);
    const auto& settings = app_.settings();
    QStringList json;
    json << QStringLiteral("{");
    json << QStringLiteral("  \"volume\": %1,").arg(settings.volume, 0, 'f', 2);
    json << QStringLiteral("  \"speed\": %1,").arg(settings.speed, 0, 'f', 2);
    json << QStringLiteral("  \"autoUpscale\": \"%1\",").arg(QString::fromStdString(autoUpscaleName(settings.autoUpscale)));
    json << QStringLiteral("  \"nightMode\": %1,").arg(settings.nightMode ? QStringLiteral("true") : QStringLiteral("false"));
    json << QStringLiteral("  \"rememberPerFile\": %1,").arg(settings.rememberPerFile ? QStringLiteral("true") : QStringLiteral("false"));
    json << QStringLiteral("  \"language\": \"%1\",").arg(QString::fromStdString(I18n::languageCode(settings.language)));
    json << QStringLiteral("  \"fileStates\": %1").arg(settings.perFile.size());
    json << QStringLiteral("}");
    QFile file(dir + "/selftest-verify.json");
    if (file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        file.write(json.join('\n').toUtf8());
        file.close();
    }
    QCoreApplication::exit(0);
}

// Zoom and pan are proved through the buttons on the picture, not through keys:
// he taps, he does not type chords, so a proof that drives the keyboard would prove
// something he will never do.
void MainWindow::runZoomProof(const QString& dir, const QString& videoPath) {
    QDir().mkpath(dir);
    if (videoPath.isEmpty()) {
        mss::diag::note("zoom-proof: no video given");
        QCoreApplication::exit(2);
        return;
    }
    const auto note = [dir](const std::string& line) {
        mss::diag::note("zoom-proof: " + line);
        QFile file(dir + "/zoom.txt");
        if (file.open(QIODevice::Append | QIODevice::Text)) {
            file.write(QString::fromStdString(line + "\n").toUtf8());
            file.close();
        }
    };
    openPath(videoPath);
    QTimer::singleShot(2500, this, [this, note] {
        if (!player_) return;
        player_->seekTo(1.0);
        if (!player_->isPlaying()) player_->togglePlayPause();
        player_->showPanelForProof(0);  // the picture panel, where the zoom row lives
        note("playing at " + std::to_string(player_->positionSeconds()) + " zoom " +
             std::to_string(app_.settings().zoom));
    });
    QTimer::singleShot(4000, this, [this, dir, note] {
        if (!player_) return;
        const bool saved = grab().save(dir + "/zoom-before.png");
        auto* zoomIn = player_->findChild<QPushButton*>(QStringLiteral("zoomIn"));
        if (!zoomIn) {
            note("no zoomIn button found - the tap path is missing");
            QCoreApplication::exit(3);
            return;
        }
        note(std::string("before ") + std::to_string(saved ? 1 : 0) + " zoom " + std::to_string(app_.settings().zoom));
        zoomIn->click();
        zoomIn->click();
        zoomIn->click();
    });
    QTimer::singleShot(6000, this, [this, dir, note] {
        const bool saved = grab().save(dir + "/zoom-after.png");
        note(std::string("after three taps ") + std::to_string(saved ? 1 : 0) + " zoom " +
             std::to_string(app_.settings().zoom));
        // The picture panel is the one the tap path lives on, so it is what the
        // capture shows. Media Info is a different panel, and a picture of the
        // buttons says nothing about the resolution and duration it reports -
        // so the same zoomed state is captured again with the info panel open.
        if (player_) player_->showInfoPanel();
    });
    QTimer::singleShot(7800, this, [this, dir, note] {
        const bool saved = grab().save(dir + "/zoom-info.png");
        note(std::string("info panel ") + std::to_string(saved ? 1 : 0));
        QCoreApplication::exit(0);
    });
}

void MainWindow::runCompareProof(const QString& dir, const QString& videoPath) {
    QDir().mkpath(dir);
    if (videoPath.isEmpty()) {
        mss::diag::note("compare-proof: no video given");
        QCoreApplication::exit(2);
        return;
    }
    const auto note = [dir](const std::string& line) {
        mss::diag::note("compare-proof: " + line);
        QFile file(dir + "/compare.txt");
        if (file.open(QIODevice::Append | QIODevice::Text)) {
            file.write(QString::fromStdString(line + "\n").toUtf8());
            file.close();
        }
    };
    openPath(videoPath);
    // A chain has to be on for the comparison to have two halves, and it has to be
    // a known one rather than whatever the previous proof left behind.
    app_.settings().shaderMode = "anime";
    app_.saveSettings();
    QTimer::singleShot(2500, this, [this, note] {
        if (!player_) return;
        player_->seekTo(2.0);
        if (!player_->isPlaying()) player_->togglePlayPause();
        player_->applyShaders("anime");
        note("playing at " + std::to_string(player_->positionSeconds()) + " mode anime");
    });
    QTimer::singleShot(5000, this, [this, note] {
        if (!player_) {
            note("no player - the comparison cannot run");
            QCoreApplication::exit(2);
            return;
        }
        note("requesting the comparison at " + std::to_string(player_->positionSeconds()));
        player_->startCompare();
    });
    // Wait for the comparison to say it is finished instead of exiting on a fixed
    // clock. Two widget grabs take seconds on a loaded runner, and the old fixed
    // 8s/9s timers could fire before the second half had run: the app exited with
    // the comparison half written and nothing said why. Thirty seconds is the
    // deadline; a comparison that has not finished by then is reported as such.
    auto* wait = new QTimer(this);
    auto waited = std::make_shared<int>(0);
    connect(wait, &QTimer::timeout, this, [this, dir, note, wait, waited] {
        *waited += 250;
        const bool done = player_ && player_->compareProofFinished();
        if (!done && *waited < 30000) return;
        wait->stop();
        wait->deleteLater();
        if (!done) note("the comparison never finished within 30s");
        // The verdict file belongs next to the pictures as well as in the logs:
        // the log directory is what the proof reads, and the proof directory is
        // what the artifact carries.
        const QString verdict = QString::fromStdString(app_.paths().logDir) + "/compare-frames.txt";
        const QString carried = dir + "/compare-frames.txt";
        if (QFile::exists(verdict)) {
            QFile::remove(carried);
            QFile::copy(verdict, carried);
        }
        // One more turn of the event loop, so the overlay is on screen before the
        // capture: a picture of the frame before the wipe proves nothing.
        QTimer::singleShot(600, this, [this, dir, note] {
            const bool saved = grab().save(dir + "/compare.png");
            const std::string frame = app_.engine().readProperty("estimated-frame-number");
            note(std::string("captured ") + std::to_string(saved ? 1 : 0) + " frame " + frame);
            QCoreApplication::exit(0);
        });
    });
    wait->start(250);
}

void MainWindow::runControlsProof(const QString& dir, const QString& videoPath) {
    QDir().mkpath(dir);
    // Every line is written and closed immediately: a proof that is killed
    // halfway must still say where it got to, and a buffered log that dies with
    // the process is the same as no log at all.
    const auto note = [dir](const std::string& line) {
        mss::diag::note("controls-proof: " + line);
        QFile file(dir + "/controls.txt");
        if (file.open(QIODevice::Append | QIODevice::Text)) {
            file.write(QString::fromStdString(line + "\n").toUtf8());
            file.close();
        }
    };
    note("started=1");
    if (videoPath.isEmpty()) {
        note("failed reason=no_video");
        QCoreApplication::exit(2);
        return;
    }
    // This proof is about buttons, not about the upscaler. A heavy chain on a
    // software renderer only adds a way to be slow, so the chain is off while
    // the buttons are being tapped.
    app_.settings().shaderMode = "off";
    app_.saveSettings();

    openPath(videoPath);
    note("opened=1");

    const auto button = [this](const char* name) -> QAbstractButton* {
        return player_ ? player_->findChild<QAbstractButton*>(QString::fromLatin1(name)) : nullptr;
    };
    const auto tap = [button, note](const char* name) {
        QAbstractButton* target = button(name);
        if (!target) {
            note(std::string("missing_button=") + name);
            return;
        }
        if (!target->isVisible()) note(std::string("hidden_button=") + name);
        target->click();
    };
    const auto position = [this] { return player_ ? player_->positionSeconds() : 0.0; };
    const auto capture = [this, dir, note](const char* name) {
        const bool saved = grab().save(dir + "/" + QString::fromLatin1(name));
        note(std::string("capture ") + name + "=" + std::to_string(saved ? 1 : 0));
    };
    auto last = std::make_shared<double>(0.0);
    const auto remember = [position, last] { *last = position(); };
    const auto delta = [position, last, note](const char* name) {
        const double now = position();
        note(std::string(name) + " delta=" + QString::number(now - *last, 'f', 3).toStdString() +
             " at=" + QString::number(now, 'f', 3).toStdString());
        *last = now;
    };

    struct Step {
        int atMs = 0;
        std::function<void()> run;
    };
    auto steps = std::make_shared<std::vector<Step>>();
    const auto add = [steps](int atMs, std::function<void()> run) {
        steps->push_back(Step{atMs, std::move(run)});
    };

    // Paused state first: the frame row must not be on screen while the picture
    // is moving, and must be there when it stops. The pause is set on the engine
    // rather than toggled through the player, because a toggle read back through
    // a lagging snapshot is how a proof ends up measuring playback and calling it
    // a frame step.
    add(2500, [this, note] {
        if (!player_) { note("no_player=1"); return; }
        note(std::string("playing_at_start=") + std::to_string(player_->isPlaying() ? 1 : 0));
        note(std::string("frame_row_playing=") + std::to_string(player_->frameRowVisible() ? 1 : 0));
        std::string error;
        app_.engine().setProperty("pause", "yes", error);
    });
    add(3400, [this, note] {
        if (!player_) return;
        player_->showPanelForProof(0);
        note(std::string("paused_state=") + std::to_string(player_->isPlaying() ? 1 : 0));
        note(std::string("frame_row_paused=") + std::to_string(player_->frameRowVisible() ? 1 : 0));
    });
    // A baseline with no tap at all: if the picture is still moving while paused,
    // a frame step cannot be told apart from playback and the proof would be
    // measuring the wrong thing.
    add(4100, [remember] { remember(); });
    add(4800, [delta] { delta("baseline"); });
    add(5500, [remember, tap] { remember(); tap("frameFwd"); });
    add(6200, [delta, tap] { delta("frame_fwd"); tap("frameFwd"); });
    add(6900, [delta, tap] { delta("frame_fwd2"); tap("frameBack"); });
    add(7600, [delta, capture] { delta("frame_back"); capture("controls-frame.png"); });
    add(8300, [remember, tap] { remember(); tap("jumpFwd1"); });
    add(9000, [delta, tap] { delta("jump_plus1"); tap("jumpBack1"); });
    add(9700, [delta, remember, tap] { delta("jump_minus1"); remember(); tap("chapterNext"); });
    add(10400, [this, delta, capture, note] {
        delta("chapter_next");
        note("chapters=" + std::to_string(app_.engine().chapters().size()));
        capture("controls-seek.png");
    });
    add(11100, [remember, tap] { remember(); tap("chapterPrev"); });
    add(11800, [delta] { delta("chapter_prev"); });
    add(12500, [this, tap, note] {
        tap("abButton");
        note(std::string("ab_after_first_tap=") + std::to_string(player_ ? player_->abState() : -1));
    });
    add(13200, [this, position, note] {
        if (player_) player_->seekTo(player_->positionSeconds() + 3.0);
        note(std::string("ab_seek_at=") + QString::number(position(), 'f', 3).toStdString());
    });
    add(14200, [this, tap, note] {
        tap("abButton");
        note(std::string("ab_after_second_tap=") + std::to_string(player_ ? player_->abState() : -1));
    });
    add(15100, [capture] { capture("controls-ab.png"); });
    add(15800, [this, tap, note] {
        tap("abButton");
        note(std::string("ab_after_third_tap=") + std::to_string(player_ ? player_->abState() : -1));
    });
    // The fault he hit: the previous-frame button froze the player. The taps
    // above prove which way it steps; these prove it does not take the app down.
    // First with the picture running - the row is hidden then, so that click is
    // programmatic, and what it tests is the engine's guard rather than a path he
    // can reach. Then the case he actually hit: three taps in a row, paused.
    add(17000, [this, note] {
        app_.engine().play();
        note("back_playing=1");
    });
    add(17400, [this, remember, tap, note] {
        if (player_) {
            note(std::string("frame_row_playing_back=") + std::to_string(player_->frameRowVisible() ? 1 : 0));
        }
        remember();
        tap("frameBack");
        note(std::string("back_pending_after_tap=") +
             std::to_string(player_ && player_->frameBackEnabled() ? 0 : 1));
    });
    // Measured well after the tap: on a loaded runner a backward step is a real
    // seek, and a number taken too early would call a slow step a broken one.
    add(18300, [this, delta, note] {
        delta("frame_back_playing");
        // Read as a direction this number would lie: the playhead runs until the
        // pause lands, so the net is drift minus one frame. It is here to show the
        // picture stopped and the app is still answering; the direction is proved
        // by frame_back_rapid on the still picture below.
        note("frame_back_playing_note=net includes playback before the pause");
        note("alive_after_back_playing=1");
        note(std::string("paused_after_back=") + std::to_string(player_ && player_->isPlaying() ? 0 : 1));
        note(std::string("back_enabled_again=") + std::to_string(player_ && player_->frameBackEnabled() ? 1 : 0));
    });
    add(19000, [this, remember, note] {
        remember();
        if (auto* back = player_ ? player_->findChild<QAbstractButton*>(QStringLiteral("frameBack")) : nullptr) {
            for (int i = 0; i < 3; ++i) back->click();
        } else {
            note("missing_button=frameBack");
        }
        note("rapid_taps=3");
    });
    add(19800, [note] { note("alive_after_rapid=1"); });
    add(20800, [this, delta, note, capture] {
        delta("frame_back_rapid");
        note(std::string("back_enabled_after_rapid=") +
             std::to_string(player_ && player_->frameBackEnabled() ? 1 : 0));
        capture("controls-frame-back.png");
    });
    add(22000, [this, tap, note] {
        tap("stopButton");
        note(std::string("stop playing=") + std::to_string(player_ && player_->isPlaying() ? 1 : 0));
    });
    add(22700, [capture] { capture("controls-stop.png"); });
    add(23400, [note] { note("done=1"); QCoreApplication::exit(0); });

    // One timer, not a pile of them: each tick runs whatever is due and writes
    // where it is, so a slow runner makes the proof slower instead of making it
    // lie, and a stuck one still leaves a record of how far it got.
    auto elapsed = std::make_shared<int>(0);
    auto index = std::make_shared<int>(0);
    auto* tick = new QTimer(this);
    connect(tick, &QTimer::timeout, this, [this, steps, index, elapsed, note, tick] {
        *elapsed += 250;
        while (*index < static_cast<int>(steps->size()) && (*steps)[static_cast<size_t>(*index)].atMs <= *elapsed) {
            const int at = *index;
            note("step=" + std::to_string(at));
            (*steps)[static_cast<size_t>(at)].run();
            *index = at + 1;
        }
        if (*index >= static_cast<int>(steps->size())) {
            tick->stop();
            tick->deleteLater();
        }
    });
    tick->start(250);
}

// Fullscreen, proved on the screen and not in a window. Two things went wrong
// here for him: the picture was scaled up and cut at the edges (mpv panscan,
// which is what FitMode::Cover asks for), and the subtitles disappeared because
// they were placed against the video host rather than against the picture that
// was actually on screen.
void MainWindow::runFullscreenProof(const QString& dir, const QString& videoPath) {
    QDir().mkpath(dir);
    const auto note = [dir](const std::string& line) {
        mss::diag::note("fullscreen-proof: " + line);
        QFile file(dir + "/fullscreen.txt");
        if (file.open(QIODevice::Append | QIODevice::Text)) {
            file.write(QString::fromStdString(line + "\n").toUtf8());
            file.close();
        }
    };
    note("started=1");
    if (videoPath.isEmpty()) {
        note("failed reason=no_video");
        QCoreApplication::exit(2);
        return;
    }
    // The shader chain is not what this proves, and on a software renderer it only
    // makes every frame slower.
    app_.settings().shaderMode = "off";
    app_.saveSettings();

    const auto fitName = [](FitMode mode) -> const char* {
        switch (mode) {
            case FitMode::Contain: return "contain";
            case FitMode::Cover: return "cover";
            case FitMode::Stretch: return "stretch";
            case FitMode::Original: return "original";
        }
        return "unknown";
    };
    const auto state = [this, note, fitName](const std::string& label) {
        if (!player_) {
            note(label + " no_player=1");
            return;
        }
        const QRect host = player_->videoHostRect();
        const QRect picture = player_->pictureRect();
        const std::string mpvSubs = app_.engine().readProperty("sub-visibility");
        note(label + " window=" + std::to_string(width()) + "x" + std::to_string(height()) + " host=" +
             std::to_string(host.width()) + "x" + std::to_string(host.height()) + " picture=" +
             std::to_string(picture.width()) + "x" + std::to_string(picture.height()) + " fit=" +
             fitName(player_->appliedFit()) + " cues=" + std::to_string(player_->subtitlesVisible() ? 1 : 0) +
             " mpv_subs=" + (mpvSubs.empty() ? std::string("unreadable") : mpvSubs) +
             " zoom=" + std::to_string(app_.engine().readNumber("video-zoom")) +
             " fullscreen=" + std::to_string(isFullScreen() ? 1 : 0));
    };
    const auto shoot = [this, dir, note](const char* name, bool wholeScreen) {
        const QString path = dir + "/" + QString::fromLatin1(name);
        const bool saved = wholeScreen && screen() ? screen()->grabWindow(0).save(path) : grab().save(path);
        note(std::string("capture ") + name + "=" + std::to_string(saved ? 1 : 0));
    };

    openPath(videoPath);
    note("opened=1");
    // A breadcrumb trail through the first second: a run that dies in here has to
    // say which part of it died, or every retry is a guess.
    QTimer::singleShot(0, this, [note] { note("alive_next_turn=1"); });
    QTimer::singleShot(150, this, [note] { note("alive_150ms=1"); });
    QTimer::singleShot(400, this, [note] { note("alive_400ms=1"); });
    QTimer::singleShot(900, this, [note] { note("alive_after_open=1"); });
    // No manual subtitle load here on purpose: the clip has a sidecar with its own
    // name beside it, which is how a real file arrives, and the app has to survive
    // loading it during the open. That path used to hang.
    QTimer::singleShot(1500, this, [note] { note("alive_after_sidecar=1"); });
    QTimer::singleShot(2600, this, [this, note, state] {
        // Somewhere a subtitle is on screen, so the capture can show where it lands.
        if (player_) {
            player_->seekTo(1.5);
            if (!player_->isPlaying()) player_->togglePlayPause();
        }
        state("windowed");
    });
    QTimer::singleShot(3600, this, [shoot] { shoot("fullscreen-windowed.png", false); });
    QTimer::singleShot(4400, this, [this, note] {
        if (!isFullScreen()) toggleFullscreen();
        note(std::string("entered fullscreen=") + std::to_string(isFullScreen() ? 1 : 0));
    });
    // Long enough for the window manager to settle and for the bar to put itself
    // away, so the second capture is the picture alone.
    QTimer::singleShot(7000, this, [state, shoot] {
        state("fullscreen");
        shoot("fullscreen-on.png", true);
    });
    QTimer::singleShot(10200, this, [state, shoot] {
        state("fullscreen-clean");
        shoot("fullscreen-clean.png", true);
    });
    QTimer::singleShot(11200, this, [this, note] {
        if (isFullScreen()) toggleFullscreen();
        note(std::string("exited=") + std::to_string(isFullScreen() ? 0 : 1));
    });
    QTimer::singleShot(13200, this, [state, shoot] {
        state("exited");
        shoot("fullscreen-exit.png", false);
    });
    QTimer::singleShot(14200, this, [note] {
        note("done=1");
        QCoreApplication::exit(0);
    });
}

// Opening the options, timed. He said the app is heavy and slow when the options
// open, which is either work done on every open (rebuilding widgets, reloading
// files, re-initialising the player) or the same work done once and paid again.
// The number decides which: a first open that costs far more than the second is a
// build; two opens that cost the same is per-open work.
void MainWindow::runOptionsProof(const QString& dir, const QString& videoPath) {
    QDir().mkpath(dir);
    const auto note = [dir](const std::string& line) {
        mss::diag::note("options-proof: " + line);
        QFile file(dir + "/options.txt");
        if (file.open(QIODevice::Append | QIODevice::Text)) {
            file.write(QString::fromStdString(line + "\n").toUtf8());
            file.close();
        }
    };
    note("started=1");
    app_.settings().shaderMode = "off";
    app_.saveSettings();
    openPath(videoPath);
    note("opened=1");

    // Synchronous cost of the call itself, then the time until the event loop has
    // come back round twice - which is when the page has been laid out and drawn.
    auto measure = std::make_shared<std::function<void(const std::string&, std::function<void()>)>>();
    *measure = [note](const std::string& label, std::function<void()> action) {
        auto timer = std::make_shared<QElapsedTimer>();
        timer->start();
        action();
        const qint64 syncMs = timer->elapsed();
        QObject* loop = QCoreApplication::instance();
        QTimer::singleShot(0, loop, [note, label, syncMs, timer, loop] {
            QTimer::singleShot(0, loop, [note, label, syncMs, timer] {
                note(label + " sync_ms=" + std::to_string(syncMs) + " settled_ms=" + std::to_string(timer->elapsed()));
            });
        });
    };

    QTimer::singleShot(3000, this, [this, measure, note] {
        if (player_ && !player_->isPlaying()) player_->togglePlayPause();
        note("playing=" + std::to_string(player_ && player_->isPlaying() ? 1 : 0));
        (*measure)("settings_first", [this] { setPage(3); });
    });
    QTimer::singleShot(5000, this, [this, measure] {
        (*measure)("home_back", [this] { setPage(0); });
    });
    QTimer::singleShot(6500, this, [this, measure] {
        (*measure)("settings_second", [this] { setPage(3); });
    });
    QTimer::singleShot(8500, this, [this, measure] {
        setPage(0);
        if (player_) player_->showPanelForProof(0);
    });
    QTimer::singleShot(10000, this, [this, measure] {
        (*measure)("panel_picture", [this] { if (player_) player_->showPanelForProof(0); });
    });
    QTimer::singleShot(12000, this, [this, measure] {
        // Opening the same panel again is the second measurement: if the first
        // open is expensive and this one is not, the cost is a build.
        (*measure)("panel_picture_again", [this] { if (player_) player_->showPanelForProof(0); });
    });
    // One drag across a picture knob: forty value changes, the way a thumb sends
    // them. What matters is how many times the picture settings actually reached
    // the engine - one per step is the stutter, one per drag is the fix.
    // What the old drag cost, measured: one picture apply, then forty of them in a
    // row. Before the coalescing, a forty-step drag did exactly this, one apply per
    // step, on the thread that draws the picture.
    QTimer::singleShot(12500, this, [this, measure] {
        (*measure)("apply_once", [this] { if (player_) player_->pictureApplyForProof(); });
    });
    QTimer::singleShot(12800, this, [this, measure] {
        (*measure)("apply_40x", [this] {
            if (player_) {
                for (int i = 0; i < 40; ++i) player_->pictureApplyForProof();
            }
        });
    });
    QTimer::singleShot(14000, this, [this, note, measure] {
        if (!player_) {
            note("knob_drag_40 skipped=1");
            return;
        }
        QSlider* knob = player_->pictureKnobForProof();
        if (!knob) {
            note("knob_drag_40 skipped=1 reason=no_slider");
            return;
        }
        // A stage that is off sends nothing to mpv however far the slider moves,
        // so the drag would measure an empty change. Switch the stage on first.
        if (QWidget* row = knob->parentWidget()) {
            if (auto* toggle = row->findChild<QAbstractButton*>()) {
                if (toggle->isCheckable() && !toggle->isChecked()) toggle->click();
            }
        }
        const int before = player_->pictureApplyCount();
        const int setsBefore = player_->picturePropertySets();
        (*measure)("knob_drag_40", [knob] {
            for (int i = 0; i < 40; ++i) knob->setValue(20 + (i % 20));
        });
        QTimer::singleShot(400, this, [this, note, before, setsBefore] {
            note("knob_drag_40 applies=" + std::to_string(player_ ? player_->pictureApplyCount() - before : -1) +
                 " property_sets=" + std::to_string(player_ ? player_->picturePropertySets() - setsBefore : -1) +
                 " steps=40");
        });
    });
    QTimer::singleShot(16500, this, [note] {
        note("done=1");
        QCoreApplication::exit(0);
    });
}

// The interface thread, measured. "You click and it feels like the click did not
// register" is a queue: the click waits behind whatever the thread is doing. This
// asks for an event-loop turn every 50 ms and records how long each one took to
// arrive, so the worst stall and the typical one are numbers instead of a feeling.
void MainWindow::runUiLatencyProof(const QString& dir, const QString& videoPath) {
    QDir().mkpath(dir);
    const auto note = [dir](const std::string& line) {
        mss::diag::note("ui-latency-proof: " + line);
        QFile file(dir + "/ui-latency.txt");
        if (file.open(QIODevice::Append | QIODevice::Text)) {
            file.write(QString::fromStdString(line + "\n").toUtf8());
            file.close();
        }
    };
    note("started=1");
    if (videoPath.isEmpty()) {
        note("failed reason=no_video");
        QCoreApplication::exit(2);
        return;
    }
    app_.settings().shaderMode = "off";
    app_.saveSettings();
    openPath(videoPath);
    note("opened=1");

    auto samples = std::make_shared<std::vector<qint64>>();
    auto clicks = std::make_shared<std::vector<qint64>>();

    QTimer::singleShot(2500, this, [this, note] {
        if (player_ && !player_->isPlaying()) player_->togglePlayPause();
        note(std::string("playing=") + std::to_string(player_ && player_->isPlaying() ? 1 : 0));
    });
    // A turn requested every 50 ms for five seconds: each one is a click that has
    // to wait for whatever the thread is already doing.
    QTimer::singleShot(3000, this, [this, samples] {
        auto* tick = new QTimer(this);
        tick->setInterval(50);
        connect(tick, &QTimer::timeout, this, [this, tick, samples] {
            auto timer = std::make_shared<QElapsedTimer>();
            timer->start();
            QTimer::singleShot(0, this, [timer, samples] { samples->push_back(timer->elapsed()); });
            if (static_cast<int>(samples->size()) >= 100) {
                tick->stop();
                tick->deleteLater();
            }
        });
        tick->start();
    });
    // And a real click, five times: the handler runs on this thread, so its cost is
    // the part of the click the user waits for before anything moves.
    QTimer::singleShot(4000, this, [this, clicks] {
        if (!player_) return;
        for (int i = 0; i < 5; ++i) {
            auto timer = std::make_shared<QElapsedTimer>();
            timer->start();
            player_->togglePlayPause();
            clicks->push_back(timer->elapsed());
        }
        if (player_ && !player_->isPlaying()) player_->togglePlayPause();
    });
    QTimer::singleShot(9000, this, [this, note, samples, clicks] {
        auto sorted = *samples;
        std::sort(sorted.begin(), sorted.end());
        const auto at = [&sorted](double fraction) -> qint64 {
            if (sorted.empty()) return -1;
            const size_t index = std::min(sorted.size() - 1, static_cast<size_t>(fraction * sorted.size()));
            return sorted[index];
        };
        note("turns=" + std::to_string(sorted.size()) + " p50_ms=" + std::to_string(at(0.50)) +
             " p90_ms=" + std::to_string(at(0.90)) + " max_ms=" + std::to_string(sorted.empty() ? -1 : sorted.back()));
        qint64 worstClick = -1;
        for (const qint64 value : *clicks) worstClick = std::max(worstClick, value);
        note("clicks=" + std::to_string(clicks->size()) + " worst_click_ms=" + std::to_string(worstClick));
        note("done=1");
        QCoreApplication::exit(0);
    });
}

// The worst first impression available: he double-clicks a file the player cannot
// read. It must say what happened, in words about that file, and it must still be
// running afterwards - a silent exit or a dead window there costs more than any
// feature gains. The bad path arrives as a command-line argument, which is the
// same road Explorer's double-click takes.
void MainWindow::runBadFileProof(const QString& dir, const QString& goodClip) {
    QDir().mkpath(dir);
    const auto note = [dir](const std::string& line) {
        mss::diag::note("bad-file-proof: " + line);
        QFile file(dir + "/bad-file.txt");
        if (file.open(QIODevice::Append | QIODevice::Text)) {
            file.write(QString::fromStdString(line + "\n").toUtf8());
            file.close();
        }
    };
    // The whole window, the way the controls proof captures: the error overlay is
    // a child of the player area and a child grab has not been tried on this
    // renderer.
    const auto capture = [this, dir](const char* name) {
        return grab().save(dir + "/" + QString::fromLatin1(name));
    };
    note("started=1");
    note("cli_paths=" + std::to_string(QCoreApplication::arguments().size()));

    QTimer::singleShot(3500, this, [this, note, capture] {
        const QString text = player_ ? player_->errorText() : QString();
        note(std::string("alive=1"));
        note(std::string("error_shown=") + std::to_string(player_ && player_->errorVisible() ? 1 : 0));
        note("error_text=" + text.simplified().toStdString());
        note(std::string("capture bad-file.png=") + std::to_string(capture("bad-file.png") ? 1 : 0));
    });
    // A file takes as long as it takes to open - on this runner the picture
    // sometimes starts a second or two after the load, and a fixed deadline
    // called that a failure once. Wait for the state instead, with a deadline,
    // and start waiting only once the good file has been asked for.
    auto waited = std::make_shared<int>(0);
    auto* poll = new QTimer(this);
    poll->setInterval(250);
    connect(poll, &QTimer::timeout, this, [this, note, capture, goodClip, waited, poll] {
        *waited += 250;
        const bool playing = player_ && player_->isPlaying();
        if (playing || *waited >= 20000) {
            poll->stop();
            poll->deleteLater();
            note(std::string("after_good_error_shown=") +
                 std::to_string(player_ && player_->errorVisible() ? 1 : 0));
            note(std::string("after_good_playing=") + std::to_string(playing ? 1 : 0));
            note(std::string("after_good_waited_ms=") + std::to_string(*waited));
            if (!goodClip.isEmpty()) note(std::string("capture bad-file-recovered.png=") + std::to_string(capture("bad-file-recovered.png") ? 1 : 0));
            note("done=1");
            QCoreApplication::exit(playing ? 0 : 2);
        }
    });
    if (!goodClip.isEmpty()) {
        QTimer::singleShot(4500, this, [this, note, goodClip, poll] {
            note("opening_good=1");
            openPath(goodClip);
            poll->start();
        });
    } else {
        poll->start();
    }
}

// The enhancement control has to carry the truth, not the setting. Two states, two
// files, one window - the window cannot be made narrower than 1000 px, so the
// chain is exercised by the file instead: a 1280-wide source at a 1000-wide
// picture has nothing to upscale and must say so, and a 640-wide one must come
// back to life on its own.
void MainWindow::runEnhanceStateProof(const QString& dir, const QString& wideClip, const QString& smallClip) {
    QDir().mkpath(dir);
    const auto note = [dir](const std::string& line) {
        mss::diag::note("enhance-state-proof: " + line);
        QFile file(dir + "/enhance-state.txt");
        if (file.open(QIODevice::Append | QIODevice::Text)) {
            file.write(QString::fromStdString(line + "\n").toUtf8());
            file.close();
        }
    };
    const auto capture = [this, dir](const char* name) {
        return grab().save(dir + "/" + QString::fromLatin1(name));
    };
    note("started=1");
    if (wideClip.isEmpty() || smallClip.isEmpty()) {
        note("failed reason=need_two_clips");
        QCoreApplication::exit(2);
        return;
    }
    openPath(wideClip);
    note("opened_wide=1");

    QTimer::singleShot(3000, this, [this, note] {
        if (!player_) return;
        player_->setEnhancementModeForProof("anime");
        note("wide_applied=1");
    });
    QTimer::singleShot(4300, this, [this, note, capture] {
        if (!player_) return;
        note("wide_window=" + std::to_string(width()));
        note("wide_picture=" + std::to_string(player_->pictureWidthForProof()) + "x" +
             std::to_string(player_->pictureHeightForProof()) + " host=" + std::to_string(player_->hostWidthForProof()));
        note(std::string("wide_running=") + std::to_string(player_->shaderRunningForProof() ? 1 : 0));
        note("wide_label=" + player_->enhancementStateForProof().toStdString());
        note(std::string("capture enhance-state-gated.png=") + std::to_string(capture("enhance-state-gated.png") ? 1 : 0));
    });
    QTimer::singleShot(4800, this, [this, note, smallClip] {
        openPath(smallClip);
        note("opened_small=1");
    });
    QTimer::singleShot(7500, this, [this, note] {
        if (!player_) return;
        player_->setEnhancementModeForProof("anime");
        note("small_applied=1");
    });
    QTimer::singleShot(9500, this, [this, note, capture] {
        if (!player_) return;
        note("small_picture=" + std::to_string(player_->pictureWidthForProof()) + " host=" +
             std::to_string(player_->hostWidthForProof()));
        note(std::string("small_running=") + std::to_string(player_->shaderRunningForProof() ? 1 : 0));
        note("small_label=" + player_->enhancementStateForProof().toStdString());
        note(std::string("capture enhance-state-running.png=") + std::to_string(capture("enhance-state-running.png") ? 1 : 0));
        note("done=1");
        QCoreApplication::exit(0);
    });
}

// What each mode costs, measured on one clip in one run. The number that matters
// is the one from his machine, but a number from any machine beats an opinion, and
// this one also proves the modes are actually reaching the video output.
void MainWindow::runEnhanceFpsProof(const QString& dir, const QString& videoPath) {
    QDir().mkpath(dir);
    if (videoPath.isEmpty()) {
        mss::diag::note("fps-proof: no video given");
        QCoreApplication::exit(2);
        return;
    }
    openPath(videoPath);
    QTimer::singleShot(2500, this, [this] {
        if (!player_) return;
        player_->seekTo(0.0);
        if (!player_->isPlaying()) player_->togglePlayPause();
    });
    const auto modes =
        std::make_shared<std::vector<std::string>>(std::vector<std::string>{"off", "light", "anime", "live"});
    auto index = std::make_shared<int>(0);
    auto runMode = std::make_shared<std::function<void()>>();
    // One mode at a time: set it through the same path the button uses, let it
    // settle for a second, then take six samples a second apart. A chain that
    // cannot hold shows up immediately; a longer pass only wastes the run.
    *runMode = [this, dir, modes, index, runMode]() {
        const int i = *index;
        if (i >= static_cast<int>(modes->size())) {
            mss::diag::note("fps-proof: done");
            QCoreApplication::exit(0);
            return;
        }
        const std::string mode = (*modes)[static_cast<size_t>(i)];
        app_.settings().shaderMode = mode;
        app_.saveSettings();
        if (player_) player_->applyShaders(mode);
        auto samples = std::make_shared<std::vector<double>>();
        auto counter = std::make_shared<int>(0);
        auto sampler = std::make_shared<std::function<void()>>();
        *sampler = [this, dir, mode, index, runMode, samples, counter, sampler]() {
            const double fps = app_.engine().readNumber("estimated-vf-fps");
            if (!std::isnan(fps) && fps > 0.0) samples->push_back(fps);
            if (++*counter < 6) {
                QTimer::singleShot(1000, this, *sampler);
                return;
            }
            std::string line = mode + "=unreadable";
            if (!samples->empty()) {
                double sum = 0.0;
                for (const double value : *samples) sum += value;
                line = mode + "=" + std::to_string(sum / static_cast<double>(samples->size())) + " fps";
            }
            mss::diag::note("fps-proof: " + line);
            QFile file(dir + "/fps.txt");
            if (file.open(QIODevice::Append | QIODevice::Text)) {
                file.write(QString::fromStdString(line + "\n").toUtf8());
                file.close();
            }
            ++*index;
            QTimer::singleShot(600, this, *runMode);
        };
        QTimer::singleShot(1200, this, *sampler);
    };
    QTimer::singleShot(3500, this, *runMode);
}

// The live switch, proved rather than asserted. The claim is that pressing the
// enhancement button changes the picture under a playing video without reloading
// the file and without seeking - so the run logs the position at every step, and
// a position that keeps climbing is the difference between a live swap and a
// reopen in a costume.
void MainWindow::runShaderSwapProof(const QString& dir, const QString& videoPath) {
    QDir().mkpath(dir);
    // The proof writes its own file. Notes that go only to the diagnostic log did
    // not arrive - the log the CI reads is the engine's, not the app's notes - and
    // a proof that exists only where nobody reads it is not a proof.
    const auto note = [dir](const std::string& line) {
        mss::diag::note("swap-proof: " + line);
        QFile file(dir + "/swap.txt");
        if (file.open(QIODevice::Append | QIODevice::Text)) {
            file.write(QString::fromStdString(line + "\n").toUtf8());
            file.close();
        }
    };
    if (videoPath.isEmpty()) {
        mss::diag::note("swap-proof: no video given");
        QCoreApplication::exit(2);
        return;
    }
    openPath(videoPath);
    // A known starting point: the frame-rate proof leaves its last mode behind, so
    // without this the swap direction and the gate test change from run to run.
    app_.settings().shaderMode = "off";
    app_.saveSettings();
    QTimer::singleShot(2500, this, [this, note] {
        if (!player_) return;
        player_->seekTo(0.0);
        if (!player_->isPlaying()) player_->togglePlayPause();
        player_->applyShaders("off");
        note("playing at " + std::to_string(player_->positionSeconds()) + " mode " + app_.settings().shaderMode);
    });
    QTimer::singleShot(3200, this, [this, dir, note] {
        if (!player_) return;
        const bool saved = grab().save(dir + "/swap-before.png");
        note(std::string("before ") + std::to_string(saved ? 1 : 0) + " position " +
             std::to_string(player_->positionSeconds()) + " glsl-shaders '" +
             app_.engine().readProperty("glsl-shaders") + "'");
    });
    QTimer::singleShot(3600, this, [this, note] {
        if (!player_) return;
        note("pressing the enhancement button at " + std::to_string(player_->positionSeconds()));
        player_->pressEnhancementForProof();
    });
    QTimer::singleShot(5000, this, [this, dir, note] {
        const bool saved = grab().save(dir + "/swap-countdown.png");
        note(std::string("countdown ") + std::to_string(saved ? 1 : 0) + " visible " +
             std::to_string(player_ && player_->enhancementCountdownVisible() ? 1 : 0) + " position " +
             std::to_string(player_ ? player_->positionSeconds() : -1.0));
    });
    QTimer::singleShot(15500, this, [this, dir, note] {
        const bool saved = grab().save(dir + "/swap-after.png");
        const std::string shaders = app_.engine().readProperty("glsl-shaders");
        note(std::string("after ") + std::to_string(saved ? 1 : 0) + " position " +
             std::to_string(player_ ? player_->positionSeconds() : -1.0) + " mode " +
             app_.settings().shaderMode + " glsl-shaders '" + shaders + "'");
    });
    // The gate: shrink the window below the source width and the chain must stop by
    // itself, because at that size it would invent pixels and throw them away. A
    // chain that keeps running here is costing frames for nothing.
    QTimer::singleShot(16500, this, [this, dir, note] {
        resize(600, 420);
        note("window shrunk below the source width");
        QTimer::singleShot(1500, this, [this, dir, note] {
            const bool saved = grab().save(dir + "/swap-gated.png");
            const std::string shaders = app_.engine().readProperty("glsl-shaders");
            note(std::string("gated ") + std::to_string(saved ? 1 : 0) + " glsl-shaders '" + shaders + "'");
            QCoreApplication::exit(0);
        });
    });
}

void MainWindow::runEnhanceProof(const QString& dir, const QString& videoPath) {
    QDir().mkpath(dir);
    if (videoPath.isEmpty()) {
        mss::diag::note("enhance-proof: no video given");
        QCoreApplication::exit(2);
        return;
    }
    openPath(videoPath);
    // PLAYING, not paused, for the whole proof. A paused picture keeps the frame
    // it already has, so a filter switched on while paused never reaches the
    // screen - four attempts died on that. The sample is a still frame held for
    // six seconds, so playing changes nothing in the picture and the chain is
    // still the only thing that can differ between the two captures.
    QTimer::singleShot(3000, this, [this] {
        if (!player_) return;
        player_->seekTo(0.0);
        if (!player_->isPlaying()) player_->togglePlayPause();
    });
    // Both captures are taken with the bars up. The bars change the height of the
    // video area, so a pair taken one with them and one without differs by the
    // layout as well as by the filter - which is the sixth way this capture has
    // managed to compare the wrong two things.
    QTimer::singleShot(4000, this, [this] {
        if (player_) player_->simulateMouseMove();
    });
    QTimer::singleShot(6200, this, [this] {
        if (player_) player_->simulateMouseMove();
    });
    QTimer::singleShot(4200, this, [this, dir] {
        const QString path = dir + "/before.png";
        // The window grab is the right instrument here after all: mpv's own
        // screenshot command blocks waiting for a render that this same thread
        // has to do, so asking for one from here deadlocks the proof. The frame
        // the widget has composited is the frame on screen, which is the thing
        // being claimed; what made the pair identical was capturing it paused,
        // and the proof plays through the new chain before the second capture.
        const bool saved = grab().save(path);
        mss::diag::note(std::string("enhance-proof: before ") + std::to_string(saved ? 1 : 0) + " " + path.toStdString());
        if (player_) player_->setEnhancementForProof(true);
    });
    QTimer::singleShot(6400, this, [this, dir] {
        const QString path = dir + "/after.png";
        const bool saved = grab().save(path);
        mss::diag::note(std::string("enhance-proof: after ") + std::to_string(saved ? 1 : 0) + " " + path.toStdString());
        // Fullscreen next, so the same run proves the picture covers the screen.
        if (!isFullScreen()) toggleFullscreen();
        // Playing, not paused: the bar's own timer only behaves the way the user
        // sees it while the video is running.
        if (player_ && !player_->isPlaying()) player_->togglePlayPause();
    });
    // Long enough after entering fullscreen that the bar has put itself away:
    // the capture has to show a full screen of picture and nothing else.
    QTimer::singleShot(10600, this, [this, dir] {
        const QString path = dir + "/fullscreen.png";
        const bool saved = screen() && screen()->grabWindow(0).save(path);
        mss::diag::note(std::string("enhance-proof: fullscreen ") + std::to_string(saved ? 1 : 0) + " " +
                        path.toStdString() + " hud " + (player_ && player_->hudVisible() ? "visible" : "hidden"));
        // One mouse move over the picture: the bar has to appear. The same frame
        // was just captured without it, so the pair proves the bar came back.
        if (player_) player_->simulateMouseMove();
    });
    QTimer::singleShot(11200, this, [this, dir] {
        const QString path = dir + "/bar-after-one-move.png";
        const bool saved = screen() && screen()->grabWindow(0).save(path);
        mss::diag::note(std::string("enhance-proof: bar ") + std::to_string(saved ? 1 : 0) + " " +
                        path.toStdString() + " hud " + (player_ && player_->hudVisible() ? "visible" : "hidden"));
        QCoreApplication::exit(0);
    });
}

// A/V drift, measured rather than guessed. The user's words were that the
// speech stops matching the face - which is either a clock that walks (avsync
// drifting monotonically), or frames being dropped or repeated by the decode
// and filter chain (a stable avsync with a rising mistimed/drop counter). Those
// are different bugs, so the run logs mpv's own numbers every five seconds
// instead of an impression: avsync, video-sync, mistimed-frame-count,
// decoder-frame-drop-count, the VO drop counter, and the two frame rates.
//
// Enhancement off first, on second, because the lavfi graph sits in the video
// path: if off is clean and on drifts, the filter chain is the cause.
void MainWindow::runAvsyncProof(const QString& dir, const QString& videoPath, int seconds, const QString& phase) {
    QDir().mkpath(dir);
    if (videoPath.isEmpty()) {
        mss::diag::note("avsync-proof: no video given");
        QCoreApplication::exit(2);
        return;
    }
    if (seconds < 10) seconds = 10;
    const int samples = std::max(2, seconds / 5);

    struct State {
        int phase = 0;               // 0 = enhancement off, 1 = enhancement on
        int tick = 0;
        int counted = 0;
        double maxAbs = 0.0;         // ms
        double first = std::numeric_limits<double>::quiet_NaN();
        double last = std::numeric_limits<double>::quiet_NaN();
        double sum = 0.0;
        long long mistimedStart = -1;
        long long droppedStart = -1;
        long long voDropStart = -1;
        long long mistimedEnd = 0;
        long long droppedEnd = 0;
        long long voDropEnd = 0;
        QString syncMode;
        // Fallback when the player will not hand over avsync: the gap between the
        // audio clock and the video clock is the same quantity measured from the
        // two numbers it is made of.
        double audioGapMax = 0.0;
        int audioGapSamples = 0;
        QStringList rows;
        QStringList summary;
    };
    auto state = std::make_shared<State>();

    const auto finishPhase = [dir, state](int phase) {
        const QString name = phase == 0 ? QStringLiteral("off") : QStringLiteral("on");
        QFile csv(dir + "/avsync-" + name + ".csv");
        if (csv.open(QIODevice::WriteOnly | QIODevice::Text)) {
            csv.write("t_s,time_pos,avsync_ms,video_sync,mistimed,decoder_dropped,vo_dropped,vf_fps,display_fps\n");
            csv.write(state->rows.join('\n').toUtf8());
            csv.write("\n");
            csv.close();
        }
        const long long mistimed = state->mistimedStart < 0 ? 0 : state->mistimedEnd - state->mistimedStart;
        const long long dropped = state->droppedStart < 0 ? 0 : state->droppedEnd - state->droppedStart;
        const long long voDrop = state->voDropStart < 0 ? 0 : state->voDropEnd - state->voDropStart;
        const double mean = state->counted > 0 ? state->sum / state->counted : 0.0;
        if (state->counted == 0) {
            // No avsync samples is not a clean result. Say what could not be read,
            // and fall back to the gap between the two clocks it is made of.
            const QString gap = state->audioGapSamples > 0
                                    ? QStringLiteral("audio_gap_max_ms=%1").arg(state->audioGapMax, 0, 'f', 1)
                                    : QStringLiteral("audio_gap=unreadable");
            state->summary << QStringLiteral(
                                  "enhancement=%1 avsync=unreadable %2 "
                                  "mistimed=%3 decoder_dropped=%4 vo_dropped=%5 video_sync=%6 samples=%7")
                                  .arg(name)
                                  .arg(gap)
                                  .arg(static_cast<double>(mistimed), 0, 'f', 0)
                                  .arg(static_cast<double>(dropped), 0, 'f', 0)
                                  .arg(static_cast<double>(voDrop), 0, 'f', 0)
                                  .arg(state->syncMode)
                                  .arg(state->audioGapSamples);
            return;
        }
        const double walk = (std::isnan(state->first) || std::isnan(state->last)) ? 0.0 : state->last - state->first;
        state->summary << QStringLiteral(
                              "enhancement=%1 max_drift_ms=%2 mean_ms=%3 walk_ms=%4 "
                              "mistimed=%5 decoder_dropped=%6 vo_dropped=%7 video_sync=%8 samples=%9")
                              .arg(name)
                              .arg(state->maxAbs, 0, 'f', 1)
                              .arg(mean, 0, 'f', 1)
                              .arg(walk, 0, 'f', 1)
                              .arg(mistimed)
                              .arg(dropped)
                              .arg(voDrop)
                              .arg(state->syncMode)
                              .arg(state->counted);
    };

    openPath(videoPath);
    // One phase per run when asked: the player's own log is per process, so a run
    // that plays both phases writes one log for both and the numbers cannot be
    // attributed to the enhancement or to the absence of it.
    const bool offOnly = phase == QStringLiteral("off");
    const bool onOnly = phase == QStringLiteral("on");
    if (onOnly) {
        state->phase = 1;
        if (player_) player_->setEnhancementForProof(true);
    } else if (player_) {
        player_->setEnhancementForProof(false);
    }

    auto* timer = new QTimer(this);
    timer->setInterval(5000);
    connect(timer, &QTimer::timeout, this, [this, dir, state, timer, samples, finishPhase, offOnly] {
        auto& engine = app_.engine();
        const double avsync = engine.readNumber("avsync");
        const double pos = engine.readNumber("time-pos");
        const double audioPts = engine.readNumber("audio-pts");
        const double mistimed = engine.readNumber("mistimed-frame-count");
        const double dropped = engine.readNumber("decoder-frame-drop-count");
        const double voDrop = engine.readNumber("vo-drop-frame-count");
        const double vfFps = engine.readNumber("estimated-vf-fps");
        const double displayFps = engine.readNumber("display-fps");
        const QString syncMode = QString::fromStdString(engine.readProperty("video-sync"));
        if (!syncMode.isEmpty()) state->syncMode = syncMode;

        if (state->mistimedStart < 0 && !std::isnan(mistimed)) state->mistimedStart = static_cast<long long>(mistimed);
        if (state->droppedStart < 0 && !std::isnan(dropped)) state->droppedStart = static_cast<long long>(dropped);
        if (state->voDropStart < 0 && !std::isnan(voDrop)) state->voDropStart = static_cast<long long>(voDrop);
        if (!std::isnan(mistimed)) state->mistimedEnd = static_cast<long long>(mistimed);
        if (!std::isnan(dropped)) state->droppedEnd = static_cast<long long>(dropped);
        if (!std::isnan(voDrop)) state->voDropEnd = static_cast<long long>(voDrop);

        const double ms = std::isnan(avsync) ? std::numeric_limits<double>::quiet_NaN() : avsync * 1000.0;
        if (!std::isnan(pos) && !std::isnan(audioPts)) {
            state->audioGapMax = std::max(state->audioGapMax, std::abs((audioPts - pos) * 1000.0));
            ++state->audioGapSamples;
        }
        if (!std::isnan(ms)) {
            state->maxAbs = std::max(state->maxAbs, std::abs(ms));
            if (std::isnan(state->first)) state->first = ms;
            state->last = ms;
            state->sum += ms;
            ++state->counted;
        }
        ++state->tick;
        state->rows << QStringLiteral("%1,%2,%3,%4,%5,%6,%7,%8,%9")
                           .arg(state->tick * 5)
                           .arg(pos, 0, 'f', 2)
                           .arg(ms, 0, 'f', 1)
                           .arg(syncMode)
                           .arg(static_cast<double>(mistimed), 0, 'f', 0)
                           .arg(static_cast<double>(dropped), 0, 'f', 0)
                           .arg(static_cast<double>(voDrop), 0, 'f', 0)
                           .arg(vfFps, 0, 'f', 2)
                           .arg(displayFps, 0, 'f', 2);
        if (state->tick < samples) return;

        finishPhase(state->phase);
        if (offOnly && state->phase == 0) {
            QFile report(dir + "/avsync.txt");
            if (report.open(QIODevice::WriteOnly | QIODevice::Text)) {
                report.write(state->summary.join('\n').toUtf8());
                report.write("\n");
                report.close();
            }
            for (const QString& line : state->summary) mss::diag::note("avsync-proof: " + line.toStdString());
            timer->stop();
            QCoreApplication::exit(0);
            return;
        }
        if (state->phase == 0) {
            // Same file, same moment, enhancement on: the only thing that changed
            // is the filter chain, which is what the second half has to clear.
            state->phase = 1;
            state->tick = 0;
            state->counted = 0;
            state->maxAbs = 0.0;
            state->first = std::numeric_limits<double>::quiet_NaN();
            state->last = std::numeric_limits<double>::quiet_NaN();
            state->sum = 0.0;
            state->mistimedStart = state->mistimedEnd;
            state->droppedStart = state->droppedEnd;
            state->voDropStart = state->voDropEnd;
            state->rows.clear();
            state->audioGapMax = 0.0;
            state->audioGapSamples = 0;
            if (player_) {
                player_->setEnhancementForProof(true);
                player_->seekTo(0.0);
                if (!player_->isPlaying()) player_->togglePlayPause();
            }
            return;
        }

        QFile report(dir + "/avsync.txt");
        if (report.open(QIODevice::WriteOnly | QIODevice::Text)) {
            report.write(state->summary.join('\n').toUtf8());
            report.write("\n");
            report.close();
        }
        for (const QString& line : state->summary) mss::diag::note("avsync-proof: " + line.toStdString());
        timer->stop();
        QCoreApplication::exit(0);
    });
    // Let the file open and the clock settle before the first sample.
    QTimer::singleShot(2500, this, [timer] { timer->start(); });
}

// What each stage of the enhancement costs, on the machine running this. The
// product decision is to ship the strongest chain that still plays normally, so
// the choice has to come from a measurement rather than from an opinion about
// which filter is expensive: four passes of the same footage, one stage added at
// a time, with mpv's own drop counters and filter frame rate as the numbers.
void MainWindow::runStageCost(const QString& dir, const QString& videoPath, int seconds) {
    QDir().mkpath(dir);
    if (videoPath.isEmpty()) {
        mss::diag::note("stage-cost: no video given");
        QCoreApplication::exit(2);
        return;
    }
    if (seconds < 5) seconds = 5;

    const QVector<int> configs{0, 1, 3, 7};
    const QVector<QString> names{QStringLiteral("none"), QStringLiteral("sharpen"),
                                 QStringLiteral("sharpen+deband"),
                                 QStringLiteral("sharpen+deband+denoise")};
    auto results = std::make_shared<QStringList>();
    auto baseline = std::make_shared<QVector<double>>();
    baseline->resize(configs.size() * 2);
    for (double& value : *baseline) value = std::numeric_limits<double>::quiet_NaN();

    openPath(videoPath);

    for (int i = 0; i < configs.size(); ++i) {
        const int startMs = 2500 + i * (seconds + 3) * 1000;
        const int endMs = startMs + seconds * 1000;
        QTimer::singleShot(startMs, this, [this, configs, baseline, i] {
            if (!player_) return;
            player_->setProofStages(configs.at(i));
            player_->seekTo(0.0);
            if (!player_->isPlaying()) player_->togglePlayPause();
            auto& engine = app_.engine();
            (*baseline)[i * 2] = engine.readNumber("decoder-frame-drop-count");
            (*baseline)[i * 2 + 1] = engine.readNumber("mistimed-frame-count");
        });
        QTimer::singleShot(endMs, this, [this, results, baseline, names, i] {
            auto& engine = app_.engine();
            const double dropped = engine.readNumber("decoder-frame-drop-count");
            const double mistimed = engine.readNumber("mistimed-frame-count");
            const double vfFps = engine.readNumber("estimated-vf-fps");
            const double droppedStart = (*baseline)[i * 2];
            const double mistimedStart = (*baseline)[i * 2 + 1];
            const double droppedDelta = std::isnan(droppedStart) ? dropped : std::max(0.0, dropped - droppedStart);
            const double mistimedDelta =
                std::isnan(mistimedStart) ? mistimed : std::max(0.0, mistimed - mistimedStart);
            results->append(QStringLiteral("%1 dropped=%2 mistimed=%3 vf_fps=%4")
                                .arg(names.at(i))
                                .arg(droppedDelta, 0, 'f', 0)
                                .arg(mistimedDelta, 0, 'f', 0)
                                .arg(vfFps, 0, 'f', 2));
        });
    }

    const int finishMs = 2500 + static_cast<int>(configs.size()) * (seconds + 3) * 1000 + 500;
    QTimer::singleShot(finishMs, this, [dir, results] {
        QFile report(dir + "/stage-cost.txt");
        if (report.open(QIODevice::WriteOnly | QIODevice::Text)) {
            report.write(results->join('\n').toUtf8());
            report.write("\n");
            report.close();
        }
        for (const QString& line : *results) mss::diag::note("stage-cost: " + line.toStdString());
        QCoreApplication::exit(0);
    });
}

void MainWindow::captureScreens(const QString& dir, const QString& videoPath) {
    QDir().mkpath(dir);

    struct Step {
        QString name;
        int settleMs = 900;
        std::function<void()> prepare;
    };
    auto steps = std::make_shared<std::vector<Step>>();
    steps->push_back({QStringLiteral("01-home.png"), 1200, {}});
    steps->push_back({QStringLiteral("02-library.png"), 900, [this] { setPage(1); }});
    steps->push_back({QStringLiteral("03-settings.png"), 900, [this] { setPage(3); }});
    steps->push_back({QStringLiteral("04-settings-arabic-rtl.png"), 1400, [this] {
                          if (languageButton_) languageButton_->click();
                      }});
    steps->push_back({QStringLiteral("05-home-arabic-rtl.png"), 1000, [this] { setPage(0); }});
    steps->push_back({QStringLiteral("06b-settings-default-apps.png"), 1100, [this] {
                          setPage(3);
                          if (settings_) settings_->selectCategory(1);  // Playback
                      }});
    // The Playback page is longer than the window, and the enhancement choice sits
    // below the fold: a screenshot that stops above it proves nothing about the one
    // control this build adds. Scroll to it by finding the choice itself.
    //
    // The language switch rebuilds the settings page and lands on General, so it
    // gets a step of its own - doing both in one step photographed General, which
    // is exactly the kind of screenshot that looks like proof and is not.
    const auto showShaderChoice = [this] {
        setPage(3);
        if (!settings_) return;
        settings_->selectCategory(1);  // Playback
        // The page is rebuilt by the category change, and a widget's geometry is
        // only real after the layout has run: scrolling in the same step scrolled
        // to where the control used to be, which is why the capture kept stopping
        // a few rows above it.
        QTimer::singleShot(350, this, [this] {
            if (!settings_) return;
            auto* scroll = settings_->findChild<QScrollArea*>();
            if (!scroll) return;
            for (auto* combo : settings_->findChildren<QComboBox*>()) {
                for (int i = 0; i < combo->count(); ++i) {
                    if (combo->itemData(i).toString() == QStringLiteral("anime")) {
                        scroll->ensureWidgetVisible(combo, 40, 260);
                        return;
                    }
                }
            }
        });
    };
    steps->push_back({QStringLiteral("06c-lang-en.png"), 1500, [this] {
                          if (languageButton_) languageButton_->click();  // back to English
                      }});
    steps->push_back({QStringLiteral("06d-settings-shader-en.png"), 1500, showShaderChoice});
    steps->push_back({QStringLiteral("06e-lang-ar.png"), 1500, [this] {
                          if (languageButton_) languageButton_->click();  // Arabic, RTL
                      }});
    steps->push_back({QStringLiteral("06f-settings-shader-ar.png"), 1500, showShaderChoice});
    steps->push_back({QStringLiteral("06-player.png"), 2600, [this, videoPath] {
                          if (languageButton_) languageButton_->click();
                          if (!videoPath.isEmpty()) openPath(videoPath);
                      }});

    auto index = std::make_shared<int>(0);
    auto tick = std::make_shared<std::function<void()>>();
    *tick = [this, steps, index, dir, tick]() {
        const int i = *index;
        if (i > 0) {
            const QPixmap shot = grab();
            const QString path = dir + "/" + (*steps)[static_cast<size_t>(i - 1)].name;
            const bool saved = shot.save(path);
            mss::diag::note("capture: " + path.toStdString() + (saved ? " ok" : " FAILED"));
        }
        if (i >= static_cast<int>(steps->size())) return;
        const auto& step = (*steps)[static_cast<size_t>(i)];
        if (step.prepare) step.prepare();
        ++(*index);
        QTimer::singleShot(step.settleMs, this, *tick);
    };
    QTimer::singleShot(900, this, *tick);
}

void MainWindow::keyPressEvent(QKeyEvent* event) {
    if (event->key() == Qt::Key_Escape) {
        if (isFullScreen()) {
            showNormal();
            if (player_) player_->setCinema(cinema_);
            return;
        }
        if (playerHost_ && playerHost_->isVisible()) {
            exitPlayer();
            return;
        }
    }
    QMainWindow::keyPressEvent(event);
}

}  // namespace mss::ui
