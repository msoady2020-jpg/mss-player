#include "Application.h"

#include <QCoreApplication>
#include <QDesktopServices>
#include <QProcess>
#include <QUrl>

#include <QDateTime>
#include <QRegularExpression>
#include <QDir>
#include <QFileInfo>
#include <QTimer>

#include "mss/adaptive/AdaptiveEngine.h"
#include "mss/core/Fs.h"
#include "mss/core/I18n.h"
#include "mss/core/Log.h"
#include "mss/core/Process.h"
#include "mss/core/Str.h"
#include "Diagnostics.h"
#include "mss/platform/DesktopShortcut.h"
#include "mss/platform/FileAssociations.h"
#include "platform/FileAssociationWriter.h"
#include "platform/PlatformInfo.h"

namespace mss::app {
namespace {

bool hasArg(const QStringList& arguments, const QString& flag) {
    return arguments.contains(flag);
}

}  // namespace

Application& Application::instance() {
    static Application app;
    return app;
}

bool Application::initialize(const QStringList& arguments, QString& error) {
    // The package ships portable.txt next to the executable: that marker is what
    // makes the build portable, so the settings travel with it instead of landing
    // in %APPDATA% where the user would never find them.
    const bool portable = hasArg(arguments, QStringLiteral("--portable")) ||
                          fs::isRegularFile(fs::join(fs::executableDir(), "portable.txt"));
    paths_ = platform::resolvePaths(portable);
    hardware_ = adaptive::HardwareProbe::probe();

    Log::instance().setLevel(LogLevel::Info);
    Log::instance().openFile(paths_.logDir + "/mss-player.log");

    settingsStore_ = std::make_unique<SettingsStore>(paths_.configDir + "/settings.json");
    std::string settingsError;
    if (!settingsStore_->load(&settingsError) && !settingsError.empty()) {
        logWarn("app", "settings: " + settingsError);
    }
    // The diagnostic log switch now decides something. The file has to be opened
    // before the settings are read - the load itself may need to log - so the choice
    // is applied the moment they arrive.
    if (!settingsStore_->settings().logging) Log::instance().closeFile();
    I18n::instance().setLanguage(settings().language);

    repository_ = std::make_unique<library::Repository>();
    std::string dbError;
    if (!repository_->open(paths_.dataDir + "/library.db", dbError)) {
        error = QString::fromStdString("Cannot open the library database: " + dbError);
        return false;
    }

    remote_ = std::make_unique<RemoteServer>();
    if (settings().remoteEnabled) {
        QString remoteError;
        if (!remote_->start(static_cast<quint16>(settings().remotePort), remoteError)) {
            logWarn("app", "remote server: " + remoteError.toStdString());
        }
    }
    probe_ = std::make_unique<media::MediaProbe>(media::MediaProbe::locate(paths_.ffmpegDir));
    // ffprobe gives the detailed report; ffmpeg's own header covers every field
    // the app uses, so the packaged folder only needs ffmpeg.exe.
    probe_->setFfmpegPath(findExecutable("ffmpeg", paths_.ffmpegDir));
    diag::note(probe_->available() ? (probe_->ffprobePath().empty() ? "probe: ffmpeg found next to the executable"
                                                                    : "probe: ffprobe found next to the executable")
                                   : "probe: no ffprobe or ffmpeg found - durations and thumbnails will be empty");
    thumbnails_ = std::make_unique<media::Thumbnailer>(media::Thumbnailer::locate(paths_.ffmpegDir), paths_.cacheDir);
    scanner_ = std::make_unique<library::LibraryScanner>(*repository_, *probe_);

    engine_ = std::make_unique<media::MpvEngine>();
    EngineConfig config;
    // A CI machine has no usable GPU: decode without a video surface so the
    // timeline still moves and the checks mean something.
    if (arguments.contains(QStringLiteral("--minimal"))) {
        minimal_ = true;
        config.videoOutput = "null";
        config.hwdec = HwDecMode::Off;
        headless_ = true;
        logInfo("app", "engine: minimal playback diagnostic");
    }
    if (arguments.contains(QStringLiteral("--headless"))) {
        config.videoOutput = "null";
        config.hwdec = HwDecMode::Off;   // no GPU to decode on
        headless_ = true;
        logInfo("app", "engine: headless (vo=null, hwdec=no)");
    }
    config.hwdec = settings().hwdec;
    config.demuxerMaxBytes = settings().demuxerCacheMb * 1024 * 1024;
    std::string engineError;
    if (!engine_->initialize(config, engineError)) {
        // Not fatal: the UI still opens, and the player reports the reason.
        logError("app", "engine: " + engineError);
    }
    engine_->setVolume(settings().volume);
    engine_->setMuted(settings().muted);

    watcher_ = std::make_unique<library::FolderWatcher>();
    watcher_->setIntervalSeconds(std::max(30, settings().scanIntervalMinutes * 60));
    watcher_->setCallback([this](const std::string& root) {
        Q_UNUSED(root);
        QTimer::singleShot(0, this, [this] { scanAllFolders(); });
    });

    for (const auto& folder : settings().folders) {
        repository_->addFolder(folder, true);
    }
    if (settings().watchFolders && !settings().folders.empty()) {
        watcher_->setRoots(settings().folders);
        watcher_->start();
    }

    // The shortcut diagnostic drives creation itself, so it does not want the
    // startup path to have run first.
    if (!arguments.contains(QStringLiteral("--shortcut-check"))) ensureDesktopShortcut();
    ensureFileTypeRegistration();

    logInfo("app", "initialized: " + paths_.dataDir + (portable ? " (portable)" : ""));
    return true;
}

void Application::shutdown() {
    if (remote_) remote_->stop();
    if (watcher_) watcher_->stop();
    saveSettings();
    if (engine_) engine_->shutdown();
    if (repository_) repository_->close();
    Log::instance().closeFile();
}

QString Application::text(const char* key) const {
    return QString::fromStdString(I18n::instance().tr(key));
}

void Application::setLanguage(Language language) {
    I18n::instance().setLanguage(language);
    settings().language = language;
    saveSettings();
    emit languageChanged();
}

void Application::applyAudioSettings() {
    if (!engine_) return;
    AudioSettings audio;
    const auto& s = settings();
    audio.volume = s.volume;
    audio.muted = s.muted;
    audio.speed = s.speed;
    audio.audioDelaySec = s.audioDelaySec;
    audio.eq = s.eq;
    audio.bassDb = s.bassDb;
    audio.trebleDb = s.trebleDb;
    audio.normalize = s.normalize;
    audio.dialogueBoost = s.dialogueBoost;
    audio.boostQuiet = s.boostQuiet;
    audio.nightMode = s.nightMode;
    audio.passthrough = s.audioPassthrough;
    engine_->setAudioSettings(audio);
}

bool Application::registerFileAssociations(std::string& error) {
    const auto plan = platform::buildAssociationPlan(QCoreApplication::applicationFilePath().toStdString());
    if (!platform::writeAssociations(plan, error)) return false;
    diag::note("assoc: registered " + std::to_string(plan.entries.size()) + " registry values");
    return true;
}

bool Application::unregisterFileAssociations(std::string& error) {
    const auto plan = platform::buildAssociationPlan(QCoreApplication::applicationFilePath().toStdString());
    if (!platform::removeAssociations(plan, error)) return false;
    diag::note("assoc: removed the registration");
    return true;
}

void Application::ensureFileTypeRegistration() {
#ifdef _WIN32
    if (!settings().registerFileTypes || settings().fileTypesRegistered) return;
    std::string error;
    if (registerFileAssociations(error)) {
        settings().fileTypesRegistered = true;
        saveSettings();
    } else {
        logWarn("app", "file types: " + error);
    }
#endif
}

void Application::ensureDesktopShortcut() {
#ifdef _WIN32
    if (!settings().createDesktopShortcut || settings().desktopShortcutCreated) return;
    std::string shortcutPath;
    std::string error;
    if (createDesktopShortcutNow(shortcutPath, error)) {
        settings().desktopShortcutCreated = true;
        // Saved at once: a crash before shutdown must not leave the flag unset,
        // or every launch would fight the user over the same icon.
        saveSettings();
    } else {
        logWarn("app", "desktop shortcut: " + error);
    }
#endif
}

bool Application::createDesktopShortcutNow(std::string& shortcutPath, std::string& error) {
    const std::string exe = QCoreApplication::applicationFilePath().toStdString();
    const platform::ShortcutResult result = platform::createDesktopShortcut(exe);
    shortcutPath = result.path;
    if (!result.created) {
        error = result.error;
        return false;
    }
    logInfo("app", "desktop shortcut created: " + result.path);
    diag::note("shortcut: created " + result.path);
    return true;
}

bool Application::openDefaultAppsSettings(std::string& error) {
#ifdef Q_OS_WIN
    // Windows 11 22H2+ accepts the app in the URL and lands on our own card,
    // which turns a hunt through a list into one click. Older builds ignore the
    // parameter, so the general page is the fallback.
    if (QDesktopServices::openUrl(
            QUrl(QStringLiteral("ms-settings:defaultapps?registeredAppUser=MSS%20Player")))) {
        return true;
    }
    if (QDesktopServices::openUrl(QUrl(QStringLiteral("ms-settings:defaultapps")))) return true;
    error = "Windows did not open the default apps page.";
    return false;
#else
    error = "The default apps page is a Windows feature.";
    return false;
#endif
}

void Application::sleepComputer() {
#ifdef Q_OS_WIN
    QProcess::startDetached(QStringLiteral("rundll32.exe"),
                            {QStringLiteral("powrprof.dll,SetSuspendState"), QStringLiteral("0"), QStringLiteral("1"),
                             QStringLiteral("0")});
    diag::note("sleep: suspend requested");
#else
    diag::note("sleep: suspend is a Windows feature");
#endif
}

void Application::shutDownComputer() {
#ifdef Q_OS_WIN
    QProcess::startDetached(QStringLiteral("shutdown"), {QStringLiteral("/s"), QStringLiteral("/t"), QStringLiteral("0")});
    diag::note("sleep: shutdown requested");
#else
    diag::note("sleep: shutdown is a Windows feature");
#endif
}

void Application::saveSettings() {
    if (!settingsStore_) return;
    std::string error;
    if (!settingsStore_->save(&error) && !error.empty()) logWarn("app", "settings save: " + error);
}

bool Application::addFolder(const QString& path, bool scanNow, QString& error) {
    if (!QFileInfo(path).isDir()) {
        error = QStringLiteral("Not a folder: %1").arg(path);
        return false;
    }
    std::string dbError;
    repository_->addFolder(path.toStdString(), true, &dbError);
    if (!dbError.empty()) {
        error = QString::fromStdString(dbError);
        return false;
    }
    auto& folders = settings().folders;
    const std::string value = path.toStdString();
    if (std::find(folders.begin(), folders.end(), value) == folders.end()) folders.push_back(value);
    saveSettings();
    if (scanNow) {
        scanner_->scanFolder(value, true);
        emit libraryChanged();
    }
    return true;
}

void Application::scanAllFolders() {
    scanner_->scanAll();
    emit libraryChanged();
}

void Application::refreshThumbnail(int64_t mediaId) {
    const auto record = repository_->findById(mediaId);
    if (!record || !settings().generateThumbnails) return;
    const double at = record->duration > 120.0 ? record->duration * 0.15 : 5.0;
    const std::string path = thumbnails_->thumbnail(record->path, at, 480);
    if (!path.empty()) {
        repository_->setThumbnail(mediaId, path);
        emit libraryChanged();
    }
}

void Application::recordProgress(int64_t mediaId, double position, double duration) {
    if (mediaId <= 0) return;
    repository_->updateProgress(mediaId, position, duration, std::time(nullptr));
}

void Application::playMedia(int64_t mediaId) {
    const auto record = repository_->findById(mediaId);
    if (!record) return;
    // Build the queue from the same series/season when possible, else the folder.
    std::vector<PlaybackEntry> queue;
    size_t index = 0;
    if (record->isEpisode()) {
        const auto episodes = repository_->episodesOf(record->normalizedTitle, record->season);
        for (const auto& episode : episodes) {
            PlaybackEntry entry;
            entry.id = episode.id;
            entry.path = episode.path;
            entry.title = episode.displayTitle();
            entry.duration = episode.duration;
            entry.startPosition = episode.position;
            if (episode.id == mediaId) index = queue.size();
            queue.push_back(entry);
        }
    }
    if (queue.empty()) {
        for (const auto& item : repository_->list()) {
            PlaybackEntry entry;
            entry.id = item.id;
            entry.path = item.path;
            entry.title = item.displayTitle();
            entry.duration = item.duration;
            entry.startPosition = item.position;
            if (item.id == mediaId) index = queue.size();
            queue.push_back(entry);
        }
    }
    if (queue.empty()) return;
    playQueue(queue, index);
}

bool Application::playPath(const QString& path) {
    const std::string target = path.toStdString();
    diag::note("open: requested " + target);
    if (!fs::isRegularFile(target)) {
        diag::note("open: refused, not a readable file: " + target);
        return false;
    }
    std::string error;
    const int64_t id = scanner_->probeAndUpsert(path.toStdString(), true, &error) ? 0 : 0;
    Q_UNUSED(id);
    std::vector<PlaybackEntry> queue;
    PlaybackEntry entry;
    entry.path = path.toStdString();
    entry.title = fs::stem(path.toStdString());
    entry.id = 0;
    const auto found = repository_->findByPath(fs::absolute(path.toStdString()));
    if (found) {
        entry.id = found->id;
        entry.title = found->displayTitle();
        entry.startPosition = found->position;
        entry.duration = found->duration;
    }
    queue.push_back(entry);
    playQueue(queue, 0);
    emit libraryChanged();
    diag::note("open: handed to the player: " + target);
    return true;
}

void Application::playQueue(const std::vector<PlaybackEntry>& queue, size_t index) {
    playback_.setQueue(queue, index);
    const PlaybackEntry* current = playback_.current();
    if (!current) return;
    double start = settings().autoResume ? current->startPosition : 0.0;
    // A file that was watched to the end starts over. Resuming into the last
    // seconds looks like a broken player - and on a short clip it means the
    // file ends the instant it opens, which is exactly how the automated
    // playback check read it.
    if (start > 0.0 && current->duration > 0.0) {
        const double remaining = current->duration - start;
        if (remaining <= 10.0 || start / current->duration > 0.95) start = 0.0;
    }
    emit playbackRequested(QString::fromStdString(current->path), start);
}

QString Application::screenshotPath(const QString& title) {
    QString safe = title;
    safe.replace(QRegularExpression(QStringLiteral("[^\\w\\- ]+")), QStringLiteral("_"));
    const QString stamp = QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss"));
    const QString extension = QString::fromStdString(settings().screenshotFormat);
    return QDir(QString::fromStdString(paths_.screenshotsDir))
        .filePath(QStringLiteral("%1-%2.%3").arg(safe.left(60), stamp, extension));
}

}  // namespace mss::app
