#include <QApplication>
#include <QCommandLineParser>
#include <QFontDatabase>
#include <QIcon>
#include <QStyleFactory>

#include "Application.h"
#include "mss/Version.h"
#include "mss/core/Fs.h"
#include "mss/core/I18n.h"
#include "mss/core/Log.h"
#include "ui/Icons.h"
#include "ui/MainWindow.h"
#include "ui/Theme.h"

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("MSS Player"));
    QApplication::setApplicationVersion(QStringLiteral(MSS_VERSION_STRING));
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
    parser.addOption(portable);
    parser.addOption(safeMode);
    parser.process(app);

    auto& core = mss::app::Application::instance();
    QString error;
    if (!core.initialize(app.arguments(), error)) {
        qCritical("%s", qPrintable(error));
        return 1;
    }

    mss::ui::Theme::instance().setHighContrast(core.settings().highContrast);
    mss::ui::Theme::instance().setRtl(core.settings().language == mss::Language::Arabic);
    QApplication::setLayoutDirection(core.settings().language == mss::Language::Arabic ? Qt::RightToLeft
                                                                                     : Qt::LeftToRight);
    QApplication::setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
    QApplication::setFont(mss::ui::Theme::instance().uiFont(12));

    mss::ui::MainWindow window(core);
    window.show();

    const QStringList files = parser.positionalArguments();
    if (!files.isEmpty()) window.openPath(files.first());
    else if (!core.settings().lastFile.empty() && mss::fs::isRegularFile(core.settings().lastFile)) {
        // Restoring the last session is a suggestion, never an autoplay.
        mss::logInfo("app", "last session: " + core.settings().lastFile);
    }

    const int result = app.exec();
    core.shutdown();
    return result;
}
