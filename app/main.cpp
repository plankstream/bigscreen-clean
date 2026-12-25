// SPDX-FileCopyrightText: 2026 BigScreen-Clean contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include <KAboutData>
#include <KLocalizedQmlContext>
#include <KLocalizedString>

#include <QCommandLineParser>
#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QSettings>

using namespace Qt::StringLiterals;

int main(int argc, char *argv[])
{
    if (qEnvironmentVariableIsEmpty("QT_QUICK_CONTROLS_STYLE")) {
        qputenv("QT_QUICK_CONTROLS_STYLE", "org.kde.desktop");
    }

    QGuiApplication application(argc, argv);

    KLocalizedString::setApplicationDomain("bigscreen-clean");
    KAboutData aboutData(u"bigscreen-clean"_s,
                         i18n("BigScreen-Clean"),
                         QStringLiteral(PROJECT_VERSION),
                         i18n("Get a computer ready for Plasma Bigscreen: screen and sleep, remote control, services and apps"),
                         KAboutLicense::GPL_V2,
                         i18n("© 2026 BigScreen-Clean contributors"),
                         i18n("Not made by KDE."),
                         u"https://github.com/plankstream/bigscreen-clean"_s);
    aboutData.setBugAddress("https://github.com/plankstream/bigscreen-clean/issues");
    aboutData.setLicense(KAboutLicense::GPL_V2, KAboutLicense::OrLaterVersions);
    aboutData.setDesktopFileName(u"io.github.plankstream.BigscreenClean"_s);
    KAboutData::setApplicationData(aboutData);
    QGuiApplication::setWindowIcon(QIcon::fromTheme(u"io.github.plankstream.BigscreenClean"_s, QIcon(u":/io.github.plankstream.BigscreenClean.svg"_s)));

    QCommandLineParser parser;
    aboutData.setupCommandLine(&parser);
    const QCommandLineOption firstRun(u"first-run"_s, i18n("Start only the first time, and only in Plasma Bigscreen"));
    parser.addOption(firstRun);
    parser.process(application);
    aboutData.processCommandLine(&parser);

    if (parser.isSet(firstRun)) {
        // Started at sign-in: only once, and never in the desktop session
        const QSettings settings;
        if (!qEnvironmentVariable("PLASMA_PLATFORM").contains(u"mediacenter"_s) || settings.value(u"General/firstRunDone"_s, false).toBool()) {
            return 0;
        }
    }

    QQmlApplicationEngine engine;
    KLocalization::setupLocalizedContext(&engine);
    engine.loadFromModule("io.github.plankstream.bigscreenclean", "Main");

    if (engine.rootObjects().isEmpty()) {
        return 1;
    }

    return application.exec();
}
