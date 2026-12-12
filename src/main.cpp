#include "MainWindow.h"
#include "NotionTheme.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QFileInfo>
#include <QFont>
#include <QGuiApplication>
#include <QIcon>
#include <QSettings>

int main(int argc, char* argv[])
{
    // Razor-sharp fractional HiDPI scaling on Fedora KDE Plasma 6 (Wayland & X11).
    QGuiApplication::setHighDpiScaleFactorRoundingPolicy(
        Qt::HighDpiScaleFactorRoundingPolicy::PassThrough);

    QApplication app(argc, argv);

    QCoreApplication::setOrganizationName(QStringLiteral("FolioPKM"));
    QCoreApplication::setOrganizationDomain(QStringLiteral("foliopkm.local"));
    QCoreApplication::setApplicationName(QStringLiteral("Folio"));
    QCoreApplication::setApplicationVersion(QStringLiteral("0.7.0"));
    QGuiApplication::setDesktopFileName(QStringLiteral("folio"));
    QApplication::setWindowIcon(QIcon(QStringLiteral(":/icons/app_icon.svg")));

    const QString savedTheme = QSettings().value(QStringLiteral("appearance/themeMode"), QStringLiteral("system")).toString();
    if (savedTheme == QStringLiteral("light")) {
        NotionTheme::setThemeMode(NotionTheme::ThemeMode::Light);
    } else if (savedTheme == QStringLiteral("dark")) {
        NotionTheme::setThemeMode(NotionTheme::ThemeMode::Dark);
    } else {
        NotionTheme::setThemeMode(NotionTheme::ThemeMode::System);
    }

    QFont uiFont(NotionTheme::preferredProseFontFamily());
    if (uiFont.pointSizeF() <= 0.0) {
        uiFont.setPointSizeF(10.0);
    }
    app.setFont(uiFont);
    NotionTheme::loadSavedThemeMode();
    NotionTheme::applyToApplication(app);

    QCommandLineParser parser;
    parser.setApplicationDescription(
        QStringLiteral("Offline-first Notion-style C++20 & Qt 6 personal knowledge workspace"));
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addPositionalArgument(
        QStringLiteral("path"),
        QStringLiteral("Optional vault directory, Markdown note, or spreadsheet (.csv/.xlsx) to open on startup."));
    parser.process(app);

    MainWindow window;

    const QStringList args = parser.positionalArguments();
    if (!args.isEmpty()) {
        const QFileInfo targetInfo(args.first());
        if (targetInfo.exists()) {
            if (targetInfo.isDir()) {
                window.openVaultPath(targetInfo.canonicalFilePath());
            } else if (targetInfo.isFile()) {
                window.openVaultPath(targetInfo.absolutePath());
                window.openNotePath(targetInfo.canonicalFilePath());
            }
        }
    } else {
        window.restoreLastSessionIfIdle();
    }

    window.show();
    return app.exec();
}
