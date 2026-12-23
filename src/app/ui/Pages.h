#pragma once

#include <QWidget>

#include <vector>

#include "mss/core/Types.h"

class QLineEdit;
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
    void showOrganizePreview();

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

class SettingsPage : public QWidget {
    Q_OBJECT
public:
    explicit SettingsPage(app::Application& app, QWidget* parent = nullptr);
    void refresh();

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
