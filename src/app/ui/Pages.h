#pragma once

#include <QWidget>

#include <vector>

#include "mss/core/Types.h"

class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPlainTextEdit;
class QProcess;
class QProgressBar;
class QListWidget;
class QPushButton;
class QVBoxLayout;

namespace mss::app {
class Application;
}

namespace mss::ui {

class SectionHead;
class Label;

class HomePage : public QWidget {
    Q_OBJECT
public:
    explicit HomePage(app::Application& app, QWidget* parent = nullptr);
    void refresh();

signals:
    void playRequested(qint64 mediaId);
    void openFolderRequested();
    void openFileRequested();
    void navigateRequested(int pageIndex);

private:
    void rebuildContinueWatching();

    app::Application& app_;
    QWidget* continueRow_ = nullptr;
    QWidget* recentRow_ = nullptr;
    QWidget* profileBox_ = nullptr;
};

class LibraryPage : public QWidget {
    Q_OBJECT
public:
    explicit LibraryPage(app::Application& app, QWidget* parent = nullptr);
    void refresh();

signals:
    void playRequested(qint64 mediaId);
    void networkPlayRequested(const QString& url);

private:
    void rebuild();
    void applyFilter();
    void openNetworkDialog();

    app::Application& app_;
    QLineEdit* search_ = nullptr;
    QListWidget* list_ = nullptr;
    Label* counter_ = nullptr;
    QString filter_ = QStringLiteral("all");
    QString sort_ = QStringLiteral("added");
    bool group_ = false;
    std::vector<int64_t> visibleIds_;
};

class PlaylistsPage : public QWidget {
    Q_OBJECT
public:
    explicit PlaylistsPage(app::Application& app, QWidget* parent = nullptr);
    void refresh();

signals:
    void playRequested(qint64 mediaId);

private:
    app::Application& app_;
    QListWidget* playlists_ = nullptr;
    QListWidget* items_ = nullptr;
};

// The local toolbox: every job is one ffmpeg command line with a progress bar,
// plus a batch-rename preview that only touches files after the user confirms.
class ToolsPage : public QWidget {
    Q_OBJECT
public:
    explicit ToolsPage(app::Application& app, QWidget* parent = nullptr);
    void refresh();

private:
    void runTask();
    void cancelTask();
    void browseInput();
    void browseOutput();
    void refreshRenamePreview();
    void applyRename();
    [[nodiscard]] QString ffmpegPath() const;

    app::Application& app_;
    QComboBox* task_ = nullptr;
    QLineEdit* input_ = nullptr;
    QLineEdit* output_ = nullptr;
    QPushButton* run_ = nullptr;
    QPushButton* cancel_ = nullptr;
    QProgressBar* progress_ = nullptr;
    QLabel* status_ = nullptr;
    QPlainTextEdit* log_ = nullptr;
    QProcess* process_ = nullptr;
    double durationSec_ = 0.0;
    QStringList renameFiles_;
    QLineEdit* renamePrefix_ = nullptr;
    QListWidget* renamePreview_ = nullptr;
};

class SettingsPage : public QWidget {
    Q_OBJECT
public:
    explicit SettingsPage(app::Application& app, QWidget* parent = nullptr);
    void refresh();
    void showOrganizePreview();
    // Used by the screenshot pass so a capture can show a specific category.
    void selectCategory(int row);

signals:
    void languageChanged();
    void libraryChanged();

private:
    QWidget* buildGeneral();
    QWidget* buildPlayback();
    QWidget* buildSubtitles();
    QWidget* buildLibrary();
    QWidget* buildAdvanced();

    app::Application& app_;
    QListWidget* categories_ = nullptr;
    QWidget* stack_ = nullptr;
    QVBoxLayout* stackLayout_ = nullptr;
    int current_ = 0;
};

}  // namespace mss::ui
