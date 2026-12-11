#include "MainWindow.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QFileInfo>
#include <QGuiApplication>

int main(int argc, char* argv[])
{
    QApplication app(argc, argv);

    QCoreApplication::setOrganizationName(QStringLiteral("FolioPKM"));
    QCoreApplication::setOrganizationDomain(QStringLiteral("foliopkm.local"));
    QCoreApplication::setApplicationName(QStringLiteral("Folio"));
    QCoreApplication::setApplicationVersion(QStringLiteral("0.3.0"));
    QGuiApplication::setDesktopFileName(QStringLiteral("folio"));

    QCommandLineParser parser;
    parser.setApplicationDescription(
        QStringLiteral("Offline-first C++20 & Qt 6 personal knowledge manager"));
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
    }

    window.show();
    return app.exec();
}
