#include <QApplication>
#include <QByteArray>
#include <QColor>
#include <QCommandLineParser>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QIcon>
#include <QLibraryInfo>
#include <QPixmap>
#include <QStringList>
#include <QStyleFactory>
#include <QTimer>

#include <cstdio>
#include <cstring>
#include <fstream>
#include <string>

#include "Application.h"
#include "MpvProbe.h"
#include "Diagnostics.h"
#include "RenderCheck.h"
#include "mss/Version.h"
#include "mss/media/MediaProbe.h"
#include "mss/platform/DesktopShortcut.h"
#include "ui/Widgets.h"
#include "mss/core/Fs.h"
#include "mss/core/I18n.h"
#include "mss/core/Log.h"
#include "ui/Icons.h"
#include "ui/MainWindow.h"
#include "ui/Theme.h"

#if defined(_WIN32)
#include <windows.h>
#endif

namespace {

// The Qt platform plugin is what fails first on a machine that has no working
// graphics driver or a half-copied install. Everything below runs before the
// QApplication exists, so a failure here still lands in the diagnostic log.
void prepareQtPaths() {
    const std::string exeDir = mss::diag::exeDirectory();
    const std::string pluginDir = exeDir + "/plugins";
    // Read by Qt while the QApplication is being constructed.
    qputenv("QT_PLUGIN_PATH", QByteArray(pluginDir.c_str()));
    const bool pluginDirExists = QDir(QString::fromStdString(pluginDir)).exists();
    mss::diag::note("qt: exe dir " + exeDir + (pluginDirExists ? " (plugins/ present)" : " (plugins/ absent)"));
}

bool crashPointsAtGraphics() {
    const std::string module = mss::diag::lastCrashModule();
    if (module.empty()) return false;
    return module.find("Qt6Gui") != std::string::npos || module.find("Qt6Widgets") != std::string::npos ||
           module.find("Qt6OpenGL") != std::string::npos || module.find("opengl32") != std::string::npos ||
           module.find("d3d") != std::string::npos || module.find("ig") != std::string::npos;
}

void writeSelfTestResult(const QString& line) {
    const std::string path = mss::diag::logDirectory() + "/selftest.txt";
    std::ofstream out(path, std::ios::trunc);
    if (out) out << line.toStdString() << "\n";
    mss::diag::note("selftest: " + line.toStdString());
#if defined(_WIN32)
    // A GUI-subsystem binary has no console of its own; borrow the parent's so
    // the CI log shows the same line.
    if (AttachConsole(ATTACH_PARENT_PROCESS)) {
        std::FILE* stream = nullptr;
        freopen_s(&stream, "CONOUT$", "w", stdout);
    }
#endif
    std::fputs(line.toUtf8().constData(), stdout);
    std::fputc('\n', stdout);
    std::fflush(stdout);
}

}  // namespace

int main(int argc, char** argv) {
    // Scripted runs must never wait for someone to click a message box.
    bool unattended = false;
    for (int i = 1; i < argc; ++i) {
        const char* arg = argv[i];
        if (std::strcmp(arg, "--self-test") == 0 || std::strcmp(arg, "--self-test-play") == 0 ||
            std::strcmp(arg, "--self-test-verify") == 0 || std::strcmp(arg, "--capture") == 0 ||
            std::strcmp(arg, "--mpv-probe") == 0) {
            unattended = true;
        }
    }
    mss::diag::setSilent(unattended);
    mss::diag::install();
    prepareQtPaths();

    // A previous run that died inside Qt's graphics stack is retried on the
    // bundled software rasterizer instead of the broken driver.
    bool softwareGlFlag = false;
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--software-gl") == 0) softwareGlFlag = true;
    }
    if (softwareGlFlag || crashPointsAtGraphics()) {
        QCoreApplication::setAttribute(Qt::AA_UseSoftwareOpenGL, true);
        mss::diag::note(std::string("qt: software OpenGL requested (") +
                        (softwareGlFlag ? "command line" : "previous crash in the graphics stack") + ")");
    }

    QApplication app(argc, argv);
    QCoreApplication::addLibraryPath(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins"));

    QApplication::setApplicationName(QStringLiteral("MSS Player"));
    QApplication::setApplicationVersion(QStringLiteral(MSS_VERSION));
    QApplication::setOrganizationName(QStringLiteral("MSS"));
    QApplication::setOrganizationDomain(QStringLiteral("mss.player"));
    QApplication::setWindowIcon(QIcon(mss::ui::Icon::pixmap(QStringLiteral("mark"), 64, QColor("#e0a33e"))));

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("MSS Player - offline media engine"));
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addPositionalArgument(QStringLiteral("file"), QStringLiteral("Media file to open"));
    QCommandLineOption portable(QStringLiteral("portable"), QStringLiteral("Keep settings next to the executable"));
    QCommandLineOption safeMode(QStringLiteral("safe-mode"), QStringLiteral("Start with software decoding"));
    QCommandLineOption softwareGl(QStringLiteral("software-gl"),
                                  QStringLiteral("Draw with the bundled software OpenGL renderer"));
    QCommandLineOption selfTest(QStringLiteral("self-test"),
                                QStringLiteral("Start, paint one frame, write the result and exit"));
    QCommandLineOption mpvProbe(QStringLiteral("mpv-probe"),
                                QStringLiteral("Exercise libmpv alone: create, initialize, load and play a file"),
                                QStringLiteral("file"));
    QCommandLineOption probeLog(QStringLiteral("probe-log"), QStringLiteral("Also request mpv log messages"));
    QCommandLineOption probeWatch(QStringLiteral("probe-watch"), QStringLiteral("Also observe properties"));
    QCommandLineOption headless(QStringLiteral("headless"),
                                QStringLiteral("Decode without a video surface (machines with no GPU)"));
    QCommandLineOption minimal(QStringLiteral("minimal"),
                               QStringLiteral("Diagnostic: open and play with no settings applied"));
    QCommandLineOption selfTestPlay(QStringLiteral("self-test-play"),
                                    QStringLiteral("Scripted playback check; writes selftest.json in this folder"),
                                    QStringLiteral("dir"));
    QCommandLineOption selfTestVerify(QStringLiteral("self-test-verify"),
                                      QStringLiteral("Report the settings loaded on startup and exit"),
                                      QStringLiteral("dir"));
    QCommandLineOption capture(QStringLiteral("capture"),
                               QStringLiteral("Walk the screens and save one PNG per screen"),
                               QStringLiteral("dir"));
    QCommandLineOption captureVideo(QStringLiteral("capture-video"),
                                    QStringLiteral("Media file to open for the player screenshot"),
                                    QStringLiteral("file"));
    QCommandLineOption captureLibrary(QStringLiteral("capture-library"),
                                      QStringLiteral("Folder to index before the screenshots"),
                                      QStringLiteral("dir"));
    QCommandLineOption probeFile(QStringLiteral("probe"),
                                 QStringLiteral("Read a media file with the bundled probe and print the result"),
                                 QStringLiteral("file"));
    QCommandLineOption workingDir(QStringLiteral("working-dir"),
                                  QStringLiteral("Start with this working directory, the way Explorer does"),
                                  QStringLiteral("dir"));
    QCommandLineOption dialogCheck(QStringLiteral("dialog-check"),
                                   QStringLiteral("Build the file picker headlessly, print its filter and exit"));
    QCommandLineOption shortcutCheck(QStringLiteral("shortcut-check"),
                                     QStringLiteral("Create the desktop shortcut, report it and exit"));
    QCommandLineOption enhanceProof(QStringLiteral("enhance-proof"),
                                    QStringLiteral("Save a frame with the enhancement off and on, then exit"),
                                    QStringLiteral("dir"));
    QCommandLineOption shaderSwapProof(QStringLiteral("shader-swap-proof"),
                                       QStringLiteral("Press the enhancement button during playback and prove the "
                                                      "chain changes without a reload, then exit"),
                                       QStringLiteral("dir"));
    QCommandLineOption enhanceFpsProof(QStringLiteral("enhance-fps-proof"),
                                       QStringLiteral("Measure the frame rate with each enhancement mode on the same "
                                                      "clip, then exit"),
                                       QStringLiteral("dir"));
    QCommandLineOption compareProof(QStringLiteral("compare-proof"),
                                    QStringLiteral("Run the before/after comparison on a paused frame and capture it"),
                                    QStringLiteral("dir"));
    QCommandLineOption zoomProof(QStringLiteral("zoom-proof"),
                                  QStringLiteral("Tap the zoom buttons on the picture and capture before and after"),
                                  QStringLiteral("dir"));
    QCommandLineOption secondVideo(QStringLiteral("second-video"),
                                   QStringLiteral("Second file for a proof that needs two sizes"),
                                   QStringLiteral("path"));
    QCommandLineOption enhanceStateProof(QStringLiteral("enhance-state-proof"),
                                         QStringLiteral("Prove the enhancement control says when the chain is not running"),
                                         QStringLiteral("dir"));
    QCommandLineOption badFileProof(QStringLiteral("bad-file-proof"),
                                    QStringLiteral("Open a file the player cannot read and record what it says, then exit"),
                                    QStringLiteral("dir"));
    QCommandLineOption uiLatencyProof(QStringLiteral("ui-latency-proof"),
                                      QStringLiteral("Measure how long the interface thread stalls while a video plays, then exit"),
                                      QStringLiteral("dir"));
    QCommandLineOption optionsProof(QStringLiteral("options-proof"),
                                    QStringLiteral("Time opening the settings page and the player panel, then exit"),
                                    QStringLiteral("dir"));
    QCommandLineOption fullscreenProof(QStringLiteral("fullscreen-proof"),
                                       QStringLiteral("Go fullscreen with a subtitle on screen and capture it, then exit"),
                                       QStringLiteral("dir"));
    QCommandLineOption controlsProof(QStringLiteral("controls-proof"),
                                      QStringLiteral("Tap stop, the frame steps, A/B, the jumps and the chapter buttons, and record what each one did"),
                                      QStringLiteral("dir"));
    QCommandLineOption avsyncProof(QStringLiteral("avsync-proof"),
                                   QStringLiteral("Log mpv's avsync and frame counters over a playback, then exit"),
                                   QStringLiteral("dir"));
    QCommandLineOption avsyncSeconds(QStringLiteral("avsync-seconds"),
                                     QStringLiteral("Length of each avsync proof pass in seconds (default 120)"),
                                     QStringLiteral("seconds"), QStringLiteral("120"));
    QCommandLineOption avsyncPhase(QStringLiteral("avsync-phase"),
                                   QStringLiteral("Which drift pass to run: off, on, or both (default both)"),
                                   QStringLiteral("phase"), QStringLiteral("both"));
    QCommandLineOption stageCost(QStringLiteral("stage-cost"),
                                 QStringLiteral("Measure the drop counters for each enhancement stage, then exit"),
                                 QStringLiteral("dir"));
    QCommandLineOption stageSeconds(QStringLiteral("stage-seconds"),
                                    QStringLiteral("Length of each stage pass in seconds (default 20)"),
                                    QStringLiteral("seconds"), QStringLiteral("20"));
    QCommandLineOption openDialog(QStringLiteral("open-dialog"),
                                  QStringLiteral("Show the real file picker and stay open (screenshot pass)"));
    QCommandLineOption renderCheck(QStringLiteral("render-check"),
                                   QStringLiteral("Draw one video frame offscreen and read the pixels back"),
                                   QStringLiteral("file"));
    QCommandLineOption probeOut(QStringLiteral("probe-out"),
                                QStringLiteral("Also write the probe result to this file"),
                                QStringLiteral("file"));
    parser.addOption(portable);
    parser.addOption(safeMode);
    parser.addOption(softwareGl);
    parser.addOption(selfTest);
    parser.addOption(headless);
    parser.addOption(mpvProbe);
    parser.addOption(probeLog);
    parser.addOption(probeWatch);
    parser.addOption(minimal);
    parser.addOption(selfTestPlay);
    parser.addOption(selfTestVerify);
    parser.addOption(capture);
    parser.addOption(captureVideo);
    parser.addOption(captureLibrary);
    parser.addOption(probeFile);
    parser.addOption(probeOut);
    parser.addOption(dialogCheck);
    parser.addOption(shortcutCheck);
    parser.addOption(enhanceProof);
    parser.addOption(shaderSwapProof);
    parser.addOption(enhanceFpsProof);
    parser.addOption(compareProof);
    parser.addOption(zoomProof);
    parser.addOption(secondVideo);
    parser.addOption(enhanceStateProof);
    parser.addOption(badFileProof);
    parser.addOption(uiLatencyProof);
    parser.addOption(optionsProof);
    parser.addOption(fullscreenProof);
    parser.addOption(controlsProof);
    parser.addOption(avsyncProof);
    parser.addOption(avsyncSeconds);
    parser.addOption(avsyncPhase);
    parser.addOption(stageCost);
    parser.addOption(stageSeconds);
    parser.addOption(openDialog);
    parser.addOption(renderCheck);
    parser.addOption(workingDir);
    parser.process(app);

    mss::diag::note("qt: runtime " + QByteArray(qVersion()).toStdString() + " platform " +
                    QGuiApplication::platformName().toStdString() + " plugin path " +
                    QLibraryInfo::path(QLibraryInfo::PluginsPath).toStdString());

    if (parser.isSet(mpvProbe)) {
        const int mode = parser.isSet(probeLog) ? (parser.isSet(probeWatch) ? 3 : 1) : (parser.isSet(probeWatch) ? 2 : 0);
        return mss::app::runMpvProbe(parser.value(mpvProbe).toStdString(), mode);
    }

    // A double-click starts the app with the working directory set to
    // C:\Windows\System32. Pin it to the executable's folder so anything that
    // resolves a relative path - ours or a library's - means the same thing on
    // every launch.
    if (parser.isSet(workingDir)) {
        // Only for the CI check that reproduces a double-click, where Windows
        // starts the process in C:\Windows\System32.
        QDir::setCurrent(parser.value(workingDir));
        mss::diag::note("app: working directory forced to " + parser.value(workingDir).toStdString());
    }
    const QString exeDir = QString::fromStdString(mss::fs::executableDir());
    if (!exeDir.isEmpty()) QDir::setCurrent(exeDir);
    mss::diag::note("app: working directory pinned to " + exeDir.toStdString());

    auto& core = mss::app::Application::instance();
    QString error;
    if (!core.initialize(app.arguments(), error)) {
        mss::diag::note("app: initialize failed: " + error.toStdString());
        qCritical("%s", qPrintable(error));
        return 1;
    }

    if (parser.isSet(dialogCheck)) {
        // The picker is a real QFileDialog in existing-file mode, over the same
        // extension list the player accepts. This runs without a display.
        QFileDialog dialog(nullptr, core.text("openFile"), QDir::homePath(), mss::ui::mediaDialogFilter());
        dialog.setFileMode(QFileDialog::ExistingFile);
        dialog.setAcceptMode(QFileDialog::AcceptOpen);
        const QString filter = dialog.nameFilters().join(QStringLiteral(" | "));
        QStringList extensions;
        for (const auto& ext : mss::fs::videoExtensionList()) extensions << QString::fromStdString(ext);
        for (const auto& ext : mss::fs::audioExtensionList()) extensions << QString::fromStdString(ext);
        std::printf("dialog-mode=%d\n", dialog.fileMode() == QFileDialog::ExistingFile ? 1 : 0);
        std::printf("dialog-accept=%d\n", dialog.acceptMode() == QFileDialog::AcceptOpen ? 1 : 0);
        std::printf("dialog-filter=%s\n", filter.toUtf8().constData());
        std::printf("dialog-extensions=%d\n", static_cast<int>(extensions.size()));
        core.shutdown();
        return 0;
    }

    if (parser.isSet(openDialog)) {
        // The exact dialog the user gets, shown rather than waited on, so a CI
        // job can photograph it. Nothing here decides anything: the window is
        // closed by the job.
        auto* dialog = mss::ui::makeMediaDialog(nullptr, core.text("openFile"));
        dialog->setAttribute(Qt::WA_DeleteOnClose, false);
        // Shown once the main window is up: shown here, the window covered it and
        // the screenshot was of an app with no dialog on it.
        QTimer::singleShot(2500, dialog, [dialog] {
            dialog->show();
            dialog->raise();
            dialog->activateWindow();
        });
        mss::diag::note("dialog: scheduled for the screenshot pass");
        QTimer::singleShot(25000, &app, [&app] { app.exit(0); });
    }

    if (parser.isSet(renderCheck)) {
        // The one check that can fail the way the user's machine failed: sound
        // with no picture. Runs offscreen, so a CI runner can do it too.
        const int result = mss::app::runRenderCheck(parser.value(renderCheck).toStdString());
        core.shutdown();
        return result;
    }

    if (parser.isSet(shortcutCheck)) {
        // Runs the same call the first launch makes, so a Windows CI job can
        // prove the .lnk lands on the desktop with the exe as its target.
        std::string shortcutPath;
        std::string shortcutError;
        const bool made = core.createDesktopShortcutNow(shortcutPath, shortcutError);
        const bool exists = mss::platform::desktopShortcutExists(shortcutPath);
        std::printf("shortcut-exe=%s\n", QCoreApplication::applicationFilePath().toUtf8().constData());
        std::printf("shortcut-path=%s\n", shortcutPath.c_str());
        std::printf("shortcut-created=%d\n", made ? 1 : 0);
        std::printf("shortcut-exists=%d\n", exists ? 1 : 0);
        std::printf("shortcut-error=%s\n", shortcutError.c_str());
        core.shutdown();
        return made ? 0 : 1;
    }

    // Probe one file and leave: this is how the packaged build proves the
    // metadata path works with the helpers that actually shipped with it.
    if (parser.isSet(probeFile)) {
        const std::string target = parser.value(probeFile).toStdString();
        const mss::media::ProbeResult probed = core.probe().probe(target);
        QString shownPath = QString::fromStdString(target);
        shownPath.replace("\\", "/").replace("\"", "'");
        const char* tool = !core.probe().ffprobePath().empty() ? "ffprobe"
                           : !core.probe().ffmpegPath().empty() ? "ffmpeg"
                                                               : "none";
        QStringList json;
        json << QStringLiteral("{");
        json << QStringLiteral("  \"ok\": %1,").arg(probed.ok ? QStringLiteral("true") : QStringLiteral("false"));
        json << QStringLiteral("  \"file\": \"%1\",").arg(shownPath);
        json << QStringLiteral("  \"probeTool\": \"%1\",").arg(QString::fromLatin1(tool));
        json << QStringLiteral("  \"durationSec\": %1,").arg(probed.info.durationSec, 0, 'f', 2);
        json << QStringLiteral("  \"width\": %1,").arg(probed.info.width);
        json << QStringLiteral("  \"height\": %1,").arg(probed.info.height);
        json << QStringLiteral("  \"videoCodec\": \"%1\",").arg(QString::fromStdString(probed.info.videoCodec));
        json << QStringLiteral("  \"pixelFormat\": \"%1\",").arg(QString::fromStdString(probed.info.pixelFormat));
        json << QStringLiteral("  \"audioCodec\": \"%1\",").arg(QString::fromStdString(probed.info.audioCodec));
        json << QStringLiteral("  \"audioChannels\": %1,").arg(probed.info.audioChannels);
        json << QStringLiteral("  \"tracks\": %1,").arg(static_cast<int>(probed.info.tracks.size()));
        json << QStringLiteral("  \"error\": \"%1\"").arg(QString::fromStdString(probed.error));
        json << QStringLiteral("}");
        const QString text = json.join('\n');
        std::printf("%s\n", text.toUtf8().constData());
        if (parser.isSet(probeOut)) {
            QFile file(parser.value(probeOut));
            if (file.open(QIODevice::WriteOnly | QIODevice::Text)) {
                file.write(text.toUtf8());
                file.close();
            }
        }
        mss::diag::note(std::string("probe: ") + (probed.ok ? "ok" : "failed") + " tool=" + tool);
        core.shutdown();
        return probed.ok ? 0 : 2;
    }

    mss::ui::Theme::instance().setHighContrast(core.settings().highContrast);
    mss::ui::Theme::instance().setRtl(core.settings().language == mss::Language::Arabic);
    QApplication::setLayoutDirection(core.settings().language == mss::Language::Arabic ? Qt::RightToLeft
                                                                                     : Qt::LeftToRight);
    QApplication::setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
    QApplication::setFont(mss::ui::Theme::instance().uiFont(12));

    mss::ui::MainWindow window(core);
    window.show();

    if (parser.isSet(enhanceProof)) {
        window.runEnhanceProof(parser.value(enhanceProof), parser.value(captureVideo));
        QTimer::singleShot(30000, &app, [&app] { app.exit(2); });
    }

    if (parser.isSet(shaderSwapProof)) {
        window.runShaderSwapProof(parser.value(shaderSwapProof), parser.value(captureVideo));
        QTimer::singleShot(60000, &app, [&app] { app.exit(2); });
    }

    if (parser.isSet(enhanceFpsProof)) {
        window.runEnhanceFpsProof(parser.value(enhanceFpsProof), parser.value(captureVideo));
        QTimer::singleShot(90000, &app, [&app] { app.exit(2); });
    }

    if (parser.isSet(compareProof)) {
        window.runCompareProof(parser.value(compareProof), parser.value(captureVideo));
        QTimer::singleShot(40000, &app, [&app] { app.exit(2); });
    }

    if (parser.isSet(zoomProof)) {
        window.runZoomProof(parser.value(zoomProof), parser.value(captureVideo));
        QTimer::singleShot(40000, &app, [&app] { app.exit(2); });
    }

    if (parser.isSet(enhanceStateProof)) {
        window.runEnhanceStateProof(parser.value(enhanceStateProof), parser.value(captureVideo),
                                    parser.value(secondVideo));
        QTimer::singleShot(30000, &app, [&app] { app.exit(2); });
    }

    if (parser.isSet(badFileProof)) {
        window.runBadFileProof(parser.value(badFileProof), parser.value(captureVideo));
        QTimer::singleShot(45000, &app, [&app] { app.exit(2); });
    }

    if (parser.isSet(uiLatencyProof)) {
        window.runUiLatencyProof(parser.value(uiLatencyProof), parser.value(captureVideo));
        QTimer::singleShot(30000, &app, [&app] { app.exit(2); });
    }

    if (parser.isSet(optionsProof)) {
        window.runOptionsProof(parser.value(optionsProof), parser.value(captureVideo));
        QTimer::singleShot(45000, &app, [&app] { app.exit(2); });
    }

    if (parser.isSet(fullscreenProof)) {
        window.runFullscreenProof(parser.value(fullscreenProof), parser.value(captureVideo));
        QTimer::singleShot(45000, &app, [&app] { app.exit(2); });
    }

    if (parser.isSet(controlsProof)) {
        window.runControlsProof(parser.value(controlsProof), parser.value(captureVideo));
        QTimer::singleShot(60000, &app, [&app] { app.exit(2); });
    }

    if (parser.isSet(avsyncProof)) {
        int seconds = parser.value(avsyncSeconds).toInt();
        if (seconds <= 0) seconds = 120;
        window.runAvsyncProof(parser.value(avsyncProof), parser.value(captureVideo), seconds,
                              parser.value(avsyncPhase));
        // Two passes plus the opening settle, with a minute of slack: a proof
        // run that hangs must end itself rather than hang the job.
        QTimer::singleShot((seconds * 2 + 60) * 1000, &app, [&app] { app.exit(2); });
    }

    if (parser.isSet(stageCost)) {
        int seconds = parser.value(stageSeconds).toInt();
        if (seconds <= 0) seconds = 20;
        window.runStageCost(parser.value(stageCost), parser.value(captureVideo), seconds);
        QTimer::singleShot((seconds * 4 + 60) * 1000, &app, [&app] { app.exit(2); });
    }

    if (parser.isSet(selfTest)) {
        QTimer::singleShot(1500, &app, [&app, &window] {
            const QPixmap frame = window.grab();
            const QString shotPath =
                QString::fromStdString(mss::diag::logDirectory() + "/selftest.png");
            const bool saved = frame.save(shotPath);
            const QString line = QStringLiteral("SELFTEST ok platform=%1 qt=%2 window=%3x%4 frame=%5x%6 png=%7")
                                     .arg(QGuiApplication::platformName(), QString::fromLatin1(qVersion()))
                                     .arg(window.width())
                                     .arg(window.height())
                                     .arg(frame.width())
                                     .arg(frame.height())
                                     .arg(saved ? QStringLiteral("yes") : QStringLiteral("no"));
            writeSelfTestResult(line);
            app.exit(0);
        });
    }

    // The scripted checks leave through the same shutdown path as a normal run:
    // returning from the event loop without it left mpv's thread running and the
    // process never exited on the CI runner.
    if (parser.isSet(selfTestPlay)) {
        window.runSelfTest(parser.value(selfTestPlay), parser.value(captureVideo));
        const int result = app.exec();
        mss::diag::note("app: exit " + std::to_string(result));
        core.shutdown();
        return result;
    }
    if (parser.isSet(selfTestVerify)) {
        const QString dir = parser.value(selfTestVerify);
        QTimer::singleShot(0, &app, [&window, dir] { window.runSelfTestVerify(dir); });
        const int result = app.exec();
        mss::diag::note("app: exit " + std::to_string(result));
        core.shutdown();
        return result;
    }

    if (parser.isSet(capture)) {
        if (parser.isSet(captureLibrary)) {
            QString folderError;
            if (core.addFolder(parser.value(captureLibrary), true, folderError)) {
                mss::diag::note("capture: indexed " + parser.value(captureLibrary).toStdString());
            } else {
                mss::diag::note("capture: indexing failed: " + folderError.toStdString());
            }
        }
        window.captureScreens(parser.value(capture), parser.value(captureVideo));
        // Every step is timed; this is the backstop that keeps a stuck screen
        // from holding the job open.
        QTimer::singleShot(30000, &app, [&app] { app.exit(0); });
    }

    const QStringList files = parser.positionalArguments();
    if (!files.isEmpty()) {
        // Opening from the command line used to happen before the event loop
        // started, so every timer, layout and surface the player relies on was
        // still uninitialised - the path a double-click takes. Queue it instead
        // and it runs once the window is up, exactly like a manual open.
        mss::diag::note("cli: " + std::to_string(files.size()) + " path(s), opening the first");
        QTimer::singleShot(0, &window, [&window, files] { window.openPaths(files); });
    }
    else if (!core.settings().lastFile.empty() && mss::fs::isRegularFile(core.settings().lastFile)) {
        // Restoring the last session is a suggestion, never an autoplay.
        mss::logInfo("app", "last session: " + core.settings().lastFile);
    }

    const int result = app.exec();
    mss::diag::note("app: exit " + std::to_string(result));
    core.shutdown();
    return result;
}
