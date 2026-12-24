#pragma once

#include <QObject>
#include <QString>
#include <QStringList>

#include <memory>

#include "mss/adaptive/HardwareProbe.h"
#include "mss/core/PlaybackModel.h"
#include "mss/core/Types.h"
#include "mss/library/FolderWatcher.h"
#include "mss/library/LibraryScanner.h"
#include "mss/library/Repository.h"
#include "mss/media/MediaProbe.h"
#include "mss/media/MpvEngine.h"
#include "mss/media/Thumbnailer.h"
#include "mss/settings/Settings.h"
#include "net/RemoteServer.h"

namespace mss::app {

// Wires the Qt layer to the portable core: settings, library database, the
// playback engine, the FFmpeg helpers and the folder watcher. The UI asks this
// object for services and never touches libmpv or SQLite directly.
class Application : public QObject {
    Q_OBJECT
public:
    static Application& instance();

    bool initialize(const QStringList& arguments, QString& error);
    void shutdown();

    [[nodiscard]] SettingsStore& settingsStore() { return *settingsStore_; }
    [[nodiscard]] Settings& settings() { return settingsStore_->settings(); }
    [[nodiscard]] library::Repository& repository() { return *repository_; }
    [[nodiscard]] media::MpvEngine& engine() { return *engine_; }
    [[nodiscard]] media::MediaProbe& probe() { return *probe_; }
    [[nodiscard]] media::Thumbnailer& thumbnails() { return *thumbnails_; }
    [[nodiscard]] RemoteServer& remote() { return *remote_; }
    [[nodiscard]] library::LibraryScanner& scanner() { return *scanner_; }
    [[nodiscard]] library::FolderWatcher& watcher() { return *watcher_; }
    [[nodiscard]] PlaybackModel& playback() { return playback_; }
    [[nodiscard]] const adaptive::HardwareProfile& hardware() const { return hardware_; }
    [[nodiscard]] const AppPaths& paths() const { return paths_; }
    [[nodiscard]] bool portable() const { return paths_.portable; }
    [[nodiscard]] bool headless() const { return headless_; }
    // Diagnostic: open and play with no settings applied at all.
    [[nodiscard]] bool minimalPlayback() const { return minimal_; }

    [[nodiscard]] QString text(const char* key) const;
    void setLanguage(Language language);
    void saveSettings();
    // Pushes the audio settings (including passthrough) to the engine.
    void applyAudioSettings();

    bool addFolder(const QString& path, bool scanNow, QString& error);
    void scanAllFolders();
    void refreshThumbnail(int64_t mediaId);
    void recordProgress(int64_t mediaId, double position, double duration);

    // Windows integration: register the ProgIDs/capabilities for this executable
    // and open the page where the user chooses the default app.
    bool registerFileAssociations(std::string& error);
    bool unregisterFileAssociations(std::string& error);
    bool openDefaultAppsSettings(std::string& error);
    // Registers the ProgIDs, the Open with entries and the Applications key the
    // first time the app runs, so Explorer knows the program without anyone
    // finding a settings page. Same opt-out and same once-only rule as the
    // desktop shortcut.
    void ensureFileTypeRegistration();
    // Puts a shortcut on the desktop the first time the app runs, unless the
    // user turned that off. A shortcut the user deletes is not put back.
    void ensureDesktopShortcut();
    // Same work, on demand: the settings page button and the --shortcut-check
    // diagnostic both come through here.
    bool createDesktopShortcutNow(std::string& shortcutPath, std::string& error);
    // Sleep-timer actions.
    void sleepComputer();
    void shutDownComputer();

    void playMedia(int64_t mediaId);
    // Returns false when the file could not be opened at all, so the caller
    // can say so instead of leaving the click with no effect.
    bool playPath(const QString& path);
    void playQueue(const std::vector<PlaybackEntry>& queue, size_t index);
    [[nodiscard]] QString screenshotPath(const QString& title);

signals:
    void libraryChanged();
    void settingsChanged();
    void toast(const QString& title, const QString& body, bool warning);
    void playRequested(qint64 mediaId);
    void languageChanged();
    void playbackRequested(const QString& path, double startPosition);

private:
    Application() = default;

    std::unique_ptr<SettingsStore> settingsStore_;
    std::unique_ptr<library::Repository> repository_;
    std::unique_ptr<media::MpvEngine> engine_;
    std::unique_ptr<media::MediaProbe> probe_;
    std::unique_ptr<media::Thumbnailer> thumbnails_;
    std::unique_ptr<RemoteServer> remote_;
    std::unique_ptr<library::LibraryScanner> scanner_;
    std::unique_ptr<library::FolderWatcher> watcher_;
    PlaybackModel playback_;
    adaptive::HardwareProfile hardware_;
    AppPaths paths_;
    bool headless_ = false;
    bool minimal_ = false;
};

}  // namespace mss::app
