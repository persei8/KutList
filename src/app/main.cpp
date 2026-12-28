// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KutList contributors

#include "kutlist-version.h"

#include <KAboutData>
#include <KLocalizedQmlContext>
#include <KLocalizedString>

#ifdef HAVE_KCRASH
#include <KCrash>
#endif
#ifdef HAVE_KICONTHEMES
#include <KIconTheme>
#endif

#include <QApplication>
#include <QCommandLineParser>
#include <QDir>
#include <QFileInfo>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQuickStyle>
#include <QUrl>

int main(int argc, char *argv[])
{
#ifdef HAVE_KICONTHEMES
    KIconTheme::initTheme();
#endif
    QApplication app(argc, argv);

    KLocalizedString::setApplicationDomain("kutlist");

    KAboutData about(QStringLiteral("kutlist"),
                     i18nc("@title application name", "KutList"),
                     QStringLiteral(KUTLIST_VERSION_STRING),
                     i18n("Cut list optimizer for sheet goods"),
                     KAboutLicense::GPL_V3,
                     i18n("© 2026 KutList contributors"));
    about.setHomepage(QStringLiteral("https://persei8.github.io/KutList/"));
    about.setBugAddress("https://github.com/persei8/KutList/issues");
    about.setDesktopFileName(QStringLiteral("io.github.persei8.KutList"));
    KAboutData::setApplicationData(about);
    // The theme icon is only found when KutList is installed; otherwise use the built-in copy.
    QApplication::setWindowIcon(QIcon::fromTheme(QStringLiteral("io.github.persei8.KutList"),
                                                 QIcon(QStringLiteral(":/icons/io.github.persei8.KutList.svg"))));

#ifdef HAVE_KCRASH
    KCrash::initialize();
#endif

    QCommandLineParser parser;
    about.setupCommandLine(&parser);
    parser.addPositionalArgument(QStringLiteral("file"), i18n("Project file to open"), QStringLiteral("[file]"));
    parser.process(app);
    about.processCommandLine(&parser);

    QQmlApplicationEngine engine;
#ifdef Q_OS_WIN
    // The Windows package has the QML modules in the qml folder next to the
    // executable, which is not in the default import path of the MSYS2 Qt.
    engine.addImportPath(QApplication::applicationDirPath() + QStringLiteral("/qml"));
#endif
    KLocalization::setupLocalizedContext(&engine);

    // Use the KDE desktop style when it is installed, otherwise Fusion.
    if (qEnvironmentVariableIsEmpty("QT_QUICK_CONTROLS_STYLE")) {
        bool haveDesktopStyle = false;
        for (const QString &path : engine.importPathList()) {
            haveDesktopStyle = haveDesktopStyle || QFileInfo::exists(path + QStringLiteral("/org/kde/desktop/qmldir"));
        }
        QQuickStyle::setStyle(haveDesktopStyle ? QStringLiteral("org.kde.desktop") : QStringLiteral("Fusion"));
    }

    const QStringList args = parser.positionalArguments();
    engine.setInitialProperties({{QStringLiteral("initialFile"), args.isEmpty() ? QUrl() : QUrl::fromUserInput(args.first(), QDir::currentPath(), QUrl::AssumeLocalFile)}});
    engine.loadFromModule("io.github.persei8.kutlist", "Main");
    if (engine.rootObjects().isEmpty()) {
        return -1;
    }
    return app.exec();
}
