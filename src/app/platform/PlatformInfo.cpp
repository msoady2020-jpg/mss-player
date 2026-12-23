#include "platform/PlatformInfo.h"

#include <QDesktopServices>
#include <QDir>
#include <QGuiApplication>
#include <QProcess>
#include <QScreen>
#include <QStandardPaths>
#include <QUrl>

#include "mss/adaptive/HardwareProbe.h"
#include "mss/core/Fs.h"

namespace mss::platform {

AppPaths resolvePaths(bool portable, const QString& appDir) {
    AppPaths paths;
    paths.portable = portable;

    QString base;
    if (portable) {
        base = appDir.isEmpty() ? QCoreApplication::applicationDirPath() : appDir;
    } else {
        base = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
        if (base.isEmpty()) base = QCoreApplication::applicationDirPath();
    }
    const QDir root(base);
    paths.dataDir = root.filePath(QStringLiteral("data")).toStdString();
    paths.cacheDir = root.filePath(QStringLiteral("cache")).toStdString();
    paths.configDir = root.filePath(QStringLiteral("config")).toStdString();
    paths.screenshotsDir = root.filePath(QStringLiteral("screenshots")).toStdString();
    paths.logDir = root.filePath(QStringLiteral("logs")).toStdString();

    if (paths.portable) {
        // Portable: everything sits next to the executable.
        paths.dataDir = base.toStdString();
        paths.configDir = base.toStdString();
        paths.cacheDir = QDir(base).filePath(QStringLiteral("cache")).toStdString();
        paths.logDir = QDir(base).filePath(QStringLiteral("logs")).toStdString();
        paths.screenshotsDir = QDir(base).filePath(QStringLiteral("screenshots")).toStdString();
    }

    fs::ensureDirectory(paths.dataDir);
    fs::ensureDirectory(paths.cacheDir);
    fs::ensureDirectory(paths.configDir);
    fs::ensureDirectory(paths.logDir);
    fs::ensureDirectory(paths.screenshotsDir);
    paths.ffmpegDir = fs::executableDir();
    return paths;
}

QString openInFileManagerCommand(const QString& path) {
#if defined(_WIN32)
    return QStringLiteral("explorer.exe /select,\"%1\"").arg(QDir::toNativeSeparators(path));
#elif defined(__APPLE__)
    return QStringLiteral("open -R \"%1\"").arg(path);
#else
    return QStringLiteral("xdg-open \"%1\"").arg(QFileInfo(path).absolutePath());
#endif
}

bool revealInFileManager(const QString& path) {
#if defined(_WIN32)
    return QProcess::startDetached(QStringLiteral("explorer.exe"),
                                   {QStringLiteral("/select,") + QDir::toNativeSeparators(path)});
#else
    return QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(path).absolutePath()));
#endif
}

QString gpuName() {
    const auto profile = adaptive::HardwareProbe::probe();
    return QString::fromStdString(profile.gpu.name.empty() ? std::string("Unknown GPU") : profile.gpu.name);
}

QString operatingSystem() {
    const auto profile = adaptive::HardwareProbe::probe();
    return QString::fromStdString(profile.os);
}

double primaryRefreshRate() {
    if (auto* screen = QGuiApplication::primaryScreen()) return screen->refreshRate();
    return 0.0;
}

}  // namespace mss::platform
