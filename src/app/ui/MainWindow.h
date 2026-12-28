#pragma once

#include <QMainWindow>

class QStackedWidget;
class QLabel;
class QPushButton;

namespace mss::app {
class Application;
}

namespace mss::ui {

class PlayerPage;
class HomePage;
class LibraryPage;
class PlaylistsPage;
class SettingsPage;
class ToolsPage;
class ToastHost;

// Main shell: MSS title bar, the four-section rail, the page stack and the
// player overlay. The player keeps running while minimised into the floating
// mini window, so switching screens never restarts playback.
class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(app::Application& app, QWidget* parent = nullptr);
    ~MainWindow() override;

    void openPath(const QString& path);
    // Opens the first path and says so when more were handed over (CLI or drop).
    void openPaths(const QStringList& paths);
    // Scripted playback check for CI: opens a file, watches the position move,
    // steps the volume, visits the settings page and writes a JSON report.
    void runSelfTest(const QString& dir, const QString& videoPath);
    // Second run: reports what the settings file actually held on startup.
    void runSelfTestVerify(const QString& dir);

    // Drives the real UI through its screens and saves one PNG per screen.
    // Used by `--capture` so the screenshots come from the shipped build.
    void captureScreens(const QString& dir, const QString& videoPath);
    // Two frames of the same moment, enhancement off then on, for the proof run.
    void runEnhanceProof(const QString& dir, const QString& videoPath);
    // Presses the player's own enhancement button during playback: the chain has
    // to change under the running picture, with the position still advancing.
    void runShaderSwapProof(const QString& dir, const QString& videoPath);
    // Every mode on the same clip, so the cost of each one is a number and not
    // an opinion. Off is the baseline the others are read against.
    void runEnhanceFpsProof(const QString& dir, const QString& videoPath);
    // Holds one frame, captures it with and without the chain, and photographs
    // the wipe: a comparison is only evidence if both halves are the same frame.
    void runCompareProof(const QString& dir, const QString& videoPath);
    // Drives the zoom buttons on the picture, because that is how he uses it.
    void runZoomProof(const QString& dir, const QString& videoPath);
    // Taps the five controls he reaches for while watching - stop, frame step,
    // A/B, the jumps and the chapter chevrons - and records what each one did.
    void runControlsProof(const QString& dir, const QString& videoPath);
    // Fullscreen, with a subtitle on screen: the picture must keep its whole
    // frame (letterboxed, never cropped) and the subtitle must stay on the
    // picture. Writes fullscreen.txt with the numbers behind the captures.
    void runFullscreenProof(const QString& dir, const QString& videoPath);
    // Time to open the options surface, first open against second: the number
    // that says whether the cost is a one-off build or work done on every open.
    void runOptionsProof(const QString& dir, const QString& videoPath);
    // How long the interface thread is unavailable while a video plays: the delay
    // between asking for a turn and getting one. This is the number behind "you
    // click and it feels like the click did not register".
    void runUiLatencyProof(const QString& dir, const QString& videoPath);
    // A first attempt at a file the player cannot read: does it say so, does it
    // stay alive, and does opening a good file afterwards clear it. The bad file
    // arrives the way a double-click delivers it - as a command-line path.
    void runBadFileProof(const QString& dir, const QString& goodClip);
    // Does the enhancement control tell the truth? A chain that is held off or
    // refused must read as not running on the picture, not only in the log.
    void runEnhanceStateProof(const QString& dir, const QString& wideClip, const QString& smallClip);
    void runAvsyncProof(const QString& dir, const QString& videoPath, int seconds, const QString& phase);
    void runStageCost(const QString& dir, const QString& videoPath, int seconds);
    void toggleFullscreen();
    void toggleMiniPlayer();

signals:
    void windowTitleChanged(const QString& title);

protected:
    void closeEvent(QCloseEvent* event) override;
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dropEvent(QDropEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;

private:
    void buildUi();
    void createPages();
    void buildShortcuts();
    void setPage(int index);
    void enterPlayer(const QString& path, double startPosition = -1.0);
    void exitPlayer();
    void applyLanguage();
    void applyCinema(bool enabled);
    void applyAlwaysOnTop();
    void updateHeader();

    app::Application& app_;
    QWidget* root_ = nullptr;
    QWidget* body_ = nullptr;
    QWidget* titleBar_ = nullptr;
    QWidget* rail_ = nullptr;
    QStackedWidget* pages_ = nullptr;
    QWidget* playerHost_ = nullptr;
    PlayerPage* player_ = nullptr;
    HomePage* home_ = nullptr;
    LibraryPage* library_ = nullptr;
    PlaylistsPage* playlists_ = nullptr;
    SettingsPage* settings_ = nullptr;
    ToolsPage* tools_ = nullptr;
    ToastHost* toasts_ = nullptr;
    QLabel* crumb_ = nullptr;
    QLabel* offlineLabel_ = nullptr;
    QPushButton* languageButton_ = nullptr;
    QWidget* miniWindow_ = nullptr;
    int currentPage_ = 0;
    bool cinema_ = false;
    bool mini_ = false;
};

}  // namespace mss::ui
