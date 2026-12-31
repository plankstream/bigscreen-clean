// SPDX-FileCopyrightText: 2026 BigScreen-Clean contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "translations.h"
#include "displaywatcher.h"
#include "mediawatcher.h"
#include "system.h"

#include <KAboutData>
#include <KLocalizedQmlContext>
#include <KLocalizedString>

#include <QCommandLineParser>
#include <QGuiApplication>
#include <QIcon>
#include <QLockFile>
#include <QQmlApplicationEngine>
#include <QSettings>
#include <QStandardPaths>
#include <QTextStream>
#include <QFile>

using namespace Qt::StringLiterals;

namespace
{
// The command line's modes, which need no screen
const QStringList CliModes{u"status"_s, u"apply"_s, u"system-done"_s, u"undo"_s, u"undo-done"_s};

bool isCli(int argc, char *argv[])
{
    for (int i = 1; i < argc; ++i) {
        const QString arg = QString::fromLocal8Bit(argv[i]);
        for (const QString &mode : CliModes) {
            if (arg == u"--"_s + mode || arg.startsWith(u"--"_s + mode + u'=')) {
                return true;
            }
        }
    }
    return false;
}

// A file's text, or standard input's for "-"
QString readInput(const QString &path, QString *error)
{
    QFile file;
    const bool opened = path == u"-"_s ? file.open(stdin, QIODevice::ReadOnly) : (file.setFileName(path), file.open(QIODevice::ReadOnly));
    if (!opened) {
        *error = u"can't read "_s + path;
        return {};
    }
    return QString::fromUtf8(file.readAll());
}
}

int main(int argc, char *argv[])
{
    // The command line runs without a screen, such as from a Cockpit page
    if (isCli(argc, argv) && qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM")) {
        qputenv("QT_QPA_PLATFORM", "offscreen");
    }
    if (qEnvironmentVariableIsEmpty("QT_QUICK_CONTROLS_STYLE")) {
        qputenv("QT_QUICK_CONTROLS_STYLE", "org.kde.desktop");
    }

    QGuiApplication application(argc, argv);

    KLocalizedString::setApplicationDomain("bigscreen-clean");
    // Dropped-in translations and the chosen language, before anything is translated
    Translations::setup("bigscreen-clean");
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
    const QCommandLineOption displays(u"displays"_s, i18n("Stay in the background, turning a laptop's screen off while a TV is plugged in"));
    parser.addOption(displays);
    const QCommandLineOption media(u"media"_s, i18n("Stay in the background, pausing other apps when one starts playing, in Plasma Bigscreen"));
    parser.addOption(media);
    const QCommandLineOption statusPlain(u"status"_s, i18n("Print the choices, what this computer has now and what applying would do, as JSON"));
    const QCommandLineOption apply(u"apply"_s, i18n("Apply the choices in FILE (- for standard input), as JSON like --status prints"), u"FILE"_s);
    const QCommandLineOption systemDone(u"system-done"_s, i18n("Note in the record, for Undo, that the system actions in FILE (a JSON list) were done"), u"FILE"_s);
    const QCommandLineOption undo(u"undo"_s, i18n("Undo all changes"));
    const QCommandLineOption undoDone(u"undo-done"_s, i18n("Forget the record, after its system actions were undone"));
    const QCommandLineOption choices(u"choices"_s, i18n("With --status: use the choices in FILE (- for standard input)"), u"FILE"_s);
    const QCommandLineOption deferSystem(u"defer-system"_s, i18n("With --apply or --undo: print the system actions for the caller to do, rather than asking for the password"));
    parser.addOptions({statusPlain, apply, systemDone, undo, undoDone, choices, deferSystem});
    parser.process(application);
    aboutData.processCommandLine(&parser);

    const bool bigscreenSession = qEnvironmentVariable("PLASMA_PLATFORM").contains(u"mediacenter"_s);

    QString mode;
    QString input;
    QString inputError;
    if (parser.isSet(statusPlain)) {
        mode = u"status"_s;
        if (parser.isSet(choices)) input = readInput(parser.value(choices), &inputError);
    } else if (parser.isSet(apply)) {
        mode = u"apply"_s;
        input = readInput(parser.value(apply), &inputError);
    } else if (parser.isSet(systemDone)) {
        mode = u"system-done"_s;
        input = readInput(parser.value(systemDone), &inputError);
    } else if (parser.isSet(undo)) {
        mode = u"undo"_s;
    } else if (parser.isSet(undoDone)) {
        mode = u"undo-done"_s;
    }
    if (!inputError.isEmpty()) {
        QTextStream(stderr) << inputError << Qt::endl;
        return 2;
    }
    if (!mode.isEmpty()) {
        QQmlApplicationEngine engine;
        KLocalization::setupLocalizedContext(&engine);
        engine.setInitialProperties({{u"mode"_s, mode}, {u"input"_s, input}, {u"deferSystem"_s, parser.isSet(deferSystem)}});
        engine.loadFromModule("io.github.plankstream.bigscreenclean", "Cli");
        if (engine.rootObjects().isEmpty()) {
            return 1;
        }
        return application.exec();
    }

    if (parser.isSet(displays)) {
        // One at a time; another start just leaves, as the running one sees changes to the choice itself
        QLockFile lock(QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation) + u"/bigscreen-clean-displays.lock"_s);
        lock.setStaleLockTime(0);
        if (!lock.tryLock()) {
            return 0;
        }
        DisplayWatcher watcher(bigscreenSession);
        if (!watcher.needed()) {
            return 0;
        }
        return application.exec();
    }

    if (parser.isSet(media)) {
        // One at a time, and only while the choice is on; it quits by itself once it's turned off
        QLockFile lock(QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation) + u"/bigscreen-clean-media.lock"_s);
        lock.setStaleLockTime(0);
        if (!bigscreenSession || !MediaWatcher::wanted() || !lock.tryLock()) {
            return 0;
        }
        MediaWatcher watcher;
        return application.exec();
    }

    if (parser.isSet(firstRun)) {
        // A theme's wallpaper chosen while Bigscreen wasn't running goes on its home screen once it's there
        if (bigscreenSession) {
            System::applyLaterWallpaper(120);
        }
        // Started at sign-in: only once, and never in the desktop session
        const QSettings settings;
        if (!bigscreenSession || settings.value(u"General/firstRunDone"_s, false).toBool()) {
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
