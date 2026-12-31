// SPDX-FileCopyrightText: 2026 BigScreen-Clean contributors
// SPDX-License-Identifier: GPL-2.0-or-later

// Themes: a folder with a theme.yaml and the parts it changes. Colours and icons go through Plasma's own
// commands, as Bigscreen's settings do. The wallpaper is Bigscreen's own (its home screen keeps it apart
// from the desktop's), set through Plasma's scripting while Bigscreen runs, or at its next start. The
// navigation sounds are files Bigscreen looks for in the user's data folder before its own.

#include "system.h"

#include <KConfig>
#include <KConfigGroup>
#include <KSharedConfig>

#include <QCollator>
#include <QColor>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QThread>
#include <QUrl>

#include <algorithm>

using namespace Qt::StringLiterals;

QVariantMap readThemeYaml(const QString &path);

namespace
{
const QRegularExpression safeThemeId(u"^[a-z0-9][a-z0-9-]*$"_s);
// A colour scheme's or icon theme's name, as it goes on a command line
const QRegularExpression safeLookName(u"^[A-Za-z0-9][A-Za-z0-9._+-]*$"_s);
const QStringList pictureSuffixes{u"png"_s, u"jpg"_s, u"jpeg"_s, u"webp"_s, u"svg"_s};
const QStringList soundFiles{u"moving.wav"_s, u"clicked.wav"_s};
// Bigscreen's look before any theme: its look-and-feel package sets Breeze Dark and Breeze icons
const QString standardScheme = u"BreezeDark"_s;
const QString standardIcons = u"breeze"_s;
const QString homeScreen = u"org.kde.bigscreen.homescreen"_s;
const QString appletsFile = u"plasma-org.kde.plasma.bigscreen-appletsrc"_s;
// BigScreen-Clean's own wallpaper, for a picture in layers that move
const QString movingPlugin = u"io.github.plankstream.bigscreenclean.moving"_s;
const QStringList layerEffects{u"still"_s, u"drift"_s, u"across"_s, u"twinkle"_s, u"glow"_s};

QString dataHome()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
}

// Bigscreen plays sounds/plasma-bigscreen/moving.wav and clicked.wav, the user's own first
QString soundsFolder()
{
    return dataHome() + u"/sounds/plasma-bigscreen"_s;
}

// Where the user's own sounds wait while a theme's are in their place
QString soundsKeptFolder()
{
    return dataHome() + u"/bigscreen-clean/sounds-before"_s;
}

// A file beside theme.yaml, by its plain name, with one of the suffixes
QString fileBeside(const QDir &dir, const QString &name, const QStringList &suffixes)
{
    if (name.isEmpty() || name.contains(u'/') || name.startsWith(u'.')) {
        return {};
    }
    const QFileInfo info(dir, name);
    if (!info.isFile() || !suffixes.contains(info.suffix().toLower())) {
        return {};
    }
    return info.absoluteFilePath();
}

QString schemeFile(const QString &name)
{
    return QStandardPaths::locate(QStandardPaths::GenericDataLocation, u"color-schemes/"_s + name + u".colors"_s);
}

// A few of a scheme's colours, to show it: the window, the lists, the highlight and the text
QStringList swatches(const QString &file)
{
    QStringList out;
    if (file.isEmpty()) {
        return out;
    }
    const KConfig config(file, KConfig::SimpleConfig);
    const QList<std::pair<QString, QString>> wanted{{u"Colors:Window"_s, u"BackgroundNormal"_s},
                                                    {u"Colors:View"_s, u"BackgroundNormal"_s},
                                                    {u"Colors:Selection"_s, u"BackgroundNormal"_s},
                                                    {u"Colors:View"_s, u"ForegroundNormal"_s}};
    for (const auto &[group, key] : wanted) {
        const QList<int> rgb = config.group(group).readEntry(key, QList<int>());
        if (rgb.size() >= 3) {
            out.append(QColor(rgb.at(0), rgb.at(1), rgb.at(2)).name());
        }
    }
    return out;
}

// Runs one of Plasma's own commands and waits for it
bool runPlasmaCommand(const QString &program, const QStringList &arguments)
{
    QProcess process;
    process.start(program, arguments);
    if (!process.waitForStarted() || !process.waitForFinished(30000)) {
        qWarning().noquote() << "Couldn't run" << program << process.errorString();
        return false;
    }
    if (process.exitCode() != 0) {
        // It says so when the scheme or icons are in use already, which is fine
        qInfo().noquote() << program << arguments.join(u' ') << ":" << QString::fromUtf8(process.readAllStandardOutput() + process.readAllStandardError()).trimmed();
    }
    return true;
}

QString changeIconsCommand()
{
    return QStandardPaths::findExecutable(u"plasma-changeicons"_s,
                                          {u"/usr/libexec"_s, u"/usr/lib/libexec"_s, u"/usr/lib64/libexec"_s, u"/usr/lib/x86_64-linux-gnu/libexec"_s,
                                           u"/usr/lib/aarch64-linux-gnu/libexec"_s});
}

QString currentScheme()
{
    return KSharedConfig::openConfig(u"kdeglobals"_s)->group(u"General"_s).readEntry("ColorScheme", QString());
}

QString currentIcons()
{
    return KSharedConfig::openConfig(u"kdeglobals"_s)->group(u"Icons"_s).readEntry("Theme", QString());
}

void useScheme(const QString &name)
{
    if (safeLookName.match(name).hasMatch() && currentScheme() != name) {
        runPlasmaCommand(u"plasma-apply-colorscheme"_s, {name});
    }
}

void useIcons(const QString &name)
{
    const QString command = changeIconsCommand();
    if (safeLookName.match(name).hasMatch() && currentIcons() != name && !command.isEmpty()) {
        runPlasmaCommand(command, {name});
    }
}

// Whether Bigscreen's home screen is running for this user now (it offers this name on the session bus)
bool bigscreenRunning()
{
    const QDBusConnectionInterface *bus = QDBusConnection::sessionBus().interface();
    return bus && bus->isServiceRegistered(u"org.kde.biglauncher"_s).value();
}

// Runs a script in Plasma's shell, as plasma-apply-wallpaperimage does; what it prints comes back
QString evaluate(const QString &script, bool *ok)
{
    QDBusMessage call = QDBusMessage::createMethodCall(u"org.kde.plasmashell"_s, u"/PlasmaShell"_s, u"org.kde.PlasmaShell"_s, u"evaluateScript"_s);
    call << script;
    const QDBusMessage reply = QDBusConnection::sessionBus().call(call, QDBus::Block, 20000);
    *ok = reply.type() == QDBusMessage::ReplyMessage;
    if (!*ok) {
        qWarning().noquote() << "Plasma didn't run the wallpaper script:" << reply.errorMessage();
        return {};
    }
    return reply.arguments().value(0).toString();
}

// The wallpaper of the running home screen, as Plasma has it
QVariantMap runningWallpaper()
{
    bool ok = false;
    const QString printed = evaluate(u"var d = desktops()[0];\n"
                                     "var p = d.wallpaperPlugin;\n"
                                     "d.currentConfigGroup = [\"Wallpaper\", p, \"General\"];\n"
                                     "var c = {};\n"
                                     "var keys = d.configKeys;\n"
                                     "for (var i = 0; i < keys.length; i++) c[keys[i]] = d.readConfig(keys[i]);\n"
                                     "print(JSON.stringify({plugin: p, config: c}));\n"_s,
                                     &ok);
    const QJsonObject object = QJsonDocument::fromJson(printed.trimmed().toUtf8()).object();
    if (!ok || object.value(u"plugin"_s).toString().isEmpty()) {
        return {};
    }
    return object.toVariantMap();
}

// The wallpaper in Bigscreen's own file, while it isn't running
QVariantMap savedWallpaper()
{
    const KSharedConfig::Ptr applets = KSharedConfig::openConfig(appletsFile, KConfig::SimpleConfig);
    const KConfigGroup containments = applets->group(u"Containments"_s);
    for (const QString &name : containments.groupList()) {
        const KConfigGroup containment = containments.group(name);
        if (containment.readEntry("plugin", QString()) != homeScreen) {
            continue;
        }
        const QString plugin = containment.readEntry("wallpaperplugin", QString());
        if (plugin.isEmpty()) {
            continue;
        }
        // Plasma keeps it under Wallpaper; Bigscreen's first layout writes it under Configuration
        for (const QStringList &path : {QStringList{u"Wallpaper"_s, plugin, u"General"_s}, QStringList{u"Configuration"_s, u"Wallpaper"_s, plugin, u"General"_s}}) {
            KConfigGroup group = containment;
            for (const QString &step : path) {
                group = group.group(step);
            }
            if (group.exists()) {
                QVariantMap config;
                const QMap<QString, QString> entries = group.entryMap();
                for (auto it = entries.cbegin(); it != entries.cend(); ++it) {
                    config.insert(it.key(), it.value());
                }
                return {{u"plugin"_s, plugin}, {u"config"_s, config}};
            }
        }
        return {{u"plugin"_s, plugin}, {u"config"_s, QVariantMap()}};
    }
    return {};
}

// Sets the wallpaper of every screen of the running home screen
bool setRunningWallpaper(const QVariantMap &wallpaper)
{
    const QJsonObject object{{u"plugin"_s, wallpaper.value(u"plugin"_s).toString()},
                             {u"config"_s, QJsonObject::fromVariantMap(wallpaper.value(u"config"_s).toMap())}};
    // JSON is a JavaScript value as it is, so nothing in it can break out of the script
    const QString script = u"var w = "_s + QString::fromUtf8(QJsonDocument(object).toJson(QJsonDocument::Compact))
        + u";\n"
          "var all = desktops();\n"
          "for (var i = 0; i < all.length; i++) {\n"
          "    var d = all[i];\n"
          "    d.wallpaperPlugin = w.plugin;\n"
          "    d.currentConfigGroup = [\"Wallpaper\", w.plugin, \"General\"];\n"
          "    for (var k in w.config) d.writeConfig(k, w.config[k]);\n"
          "    d.reloadConfig();\n"
          "}\n"_s;
    bool ok = false;
    evaluate(script, &ok);
    return ok;
}

KConfigGroup themeState()
{
    return KSharedConfig::openConfig(u"bigscreencleanrc"_s)->group(u"Theme"_s);
}

// Now if Bigscreen runs, else at its next start; true when it's done now
bool setWallpaper(const QVariantMap &wallpaper)
{
    if (wallpaper.value(u"plugin"_s).toString().isEmpty()) {
        return true;
    }
    KConfigGroup state = themeState();
    if (bigscreenRunning() && setRunningWallpaper(wallpaper)) {
        state.deleteEntry("LaterWallpaper");
        state.sync();
        return true;
    }
    state.writeEntry("LaterWallpaper", QString::fromUtf8(QJsonDocument(QJsonObject::fromVariantMap(wallpaper)).toJson(QJsonDocument::Compact)));
    state.sync();
    return false;
}

// Bigscreen's own: a slideshow of the wallpapers installed for everyone
QVariantMap standardWallpaper()
{
    QStringList paths;
    for (const QString &dir : QStandardPaths::locateAll(QStandardPaths::GenericDataLocation, u"wallpapers"_s, QStandardPaths::LocateDirectory)) {
        if (!dir.startsWith(dataHome())) {
            paths.append(dir.endsWith(u'/') ? dir : dir + u'/');
        }
    }
    return {{u"plugin"_s, u"org.kde.slideshow"_s}, {u"config"_s, QVariantMap{{u"SlidePaths"_s, paths}, {u"SlideInterval"_s, 480}}}};
}

bool movingPluginInstalled()
{
    return !QStandardPaths::locate(QStandardPaths::GenericDataLocation, u"plasma/wallpapers/"_s + movingPlugin + u"/metadata.json"_s).isEmpty();
}

// "sky.svg, clouds.svg across, hills.svg drift": the files beside it, back to front, each with how it moves
QVariantList readLayers(const QDir &dir, const QString &line)
{
    QVariantList layers;
    for (const QString &item : line.split(u',', Qt::SkipEmptyParts)) {
        const QStringList words = item.simplified().split(u' ');
        const QString file = fileBeside(dir, words.value(0), pictureSuffixes);
        if (file.isEmpty()) {
            qWarning().noquote() << "Theme" << dir.path() << ": no picture" << words.value(0) << "for a layer";
            return {};
        }
        const QString effect = words.value(1, u"still"_s).toLower();
        layers.append(QVariantMap{{u"file"_s, file}, {u"effect"_s, layerEffects.contains(effect) ? effect : u"still"_s}});
    }
    return layers;
}

// Moves a file, replacing what's there
bool moveFile(const QString &from, const QString &to)
{
    QFile::remove(to);
    return QFile::rename(from, to);
}
}

QString System::themesFolder() const
{
    return dataHome() + u"/bigscreen-clean/themes"_s;
}

QVariantList System::themes()
{
    if (m_themesRead) {
        return m_themes;
    }
    m_themesRead = true;
    QStringList folders = QStandardPaths::locateAll(QStandardPaths::GenericDataLocation, u"bigscreen-clean/themes"_s, QStandardPaths::LocateDirectory);
    if (qEnvironmentVariableIsSet("BIGSCREEN_CLEAN_THEMES_DIR")) {
        folders.append(qEnvironmentVariable("BIGSCREEN_CLEAN_THEMES_DIR"));
    }
    // Everyone's first, so one person's own of the same name replace them
    std::reverse(folders.begin(), folders.end());
    QMap<QString, QVariantMap> byId;
    for (const QString &folder : std::as_const(folders)) {
        const QFileInfoList dirs = QDir(folder).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::Readable, QDir::Name);
        for (const QFileInfo &info : dirs) {
            const QString id = info.fileName();
            const QDir dir(info.absoluteFilePath());
            const QString yamlFile = dir.filePath(u"theme.yaml"_s);
            if (!QFileInfo::exists(yamlFile)) {
                continue;
            }
            const QVariantMap yaml = readThemeYaml(yamlFile);
            const QString hidden = yaml.value(u"hidden"_s).toString().toLower();
            if (hidden == u"true"_s || hidden == u"yes"_s) {
                byId.remove(id);
                continue;
            }
            const QString name = yaml.value(u"name"_s).toString().simplified();
            if (!safeThemeId.match(id).hasMatch() || name.isEmpty() || name.size() > 40) {
                qWarning().noquote() << "Skipping theme" << dir.path() << ": it needs a name, and a folder name of small letters, digits and -";
                continue;
            }
            QVariantMap theme{{u"id"_s, id}, {u"title"_s, name}, {u"folder"_s, dir.absolutePath()},
                              {u"description"_s, yaml.value(u"description"_s).toString().simplified().left(240)},
                              {u"order"_s, yaml.value(u"order"_s, 100).toInt()}};
            QStringList parts;

            // Colours: a scheme file beside it, or the name of one installed
            const QString colors = yaml.value(u"colors"_s).toString();
            const QString colorsFile = fileBeside(dir, colors, {u"colors"_s});
            if (!colorsFile.isEmpty()) {
                theme.insert(u"colorsFile"_s, colorsFile);
                theme.insert(u"swatches"_s, swatches(colorsFile));
                parts.append(u"colors"_s);
            } else if (safeLookName.match(colors).hasMatch() && !schemeFile(colors).isEmpty()) {
                theme.insert(u"colorScheme"_s, colors);
                theme.insert(u"swatches"_s, swatches(schemeFile(colors)));
                parts.append(u"colors"_s);
            }

            // The wallpaper: a picture beside it, or "standard" for Bigscreen's own slideshow
            const QString wallpaper = yaml.value(u"wallpaper"_s).toString();
            const QString wallpaperFile = fileBeside(dir, wallpaper, pictureSuffixes);
            // Or a picture in layers that move, with BigScreen-Clean's own wallpaper
            const QString layersLine = yaml.value(u"layers"_s).toString();
            const QVariantList layers = layersLine.isEmpty() ? QVariantList() : readLayers(dir, layersLine);
            if (!layersLine.isEmpty() && (layers.isEmpty() || !movingPluginInstalled())) {
                qWarning().noquote() << "Skipping theme" << dir.path()
                                     << (layers.isEmpty() ? ": a picture its layers name is missing" : ": the moving wallpaper isn't installed");
                continue;
            }
            if (!layers.isEmpty()) {
                theme.insert(u"layers"_s, layers);
                parts.append(u"movingWallpaper"_s);
            } else if (!wallpaperFile.isEmpty()) {
                theme.insert(u"wallpaperFile"_s, wallpaperFile);
                parts.append(u"wallpaper"_s);
            } else if (wallpaper == u"standard"_s) {
                theme.insert(u"wallpaperStandard"_s, true);
                parts.append(u"wallpaper"_s);
            }

            // The navigation sounds: moving.wav and clicked.wav beside it, or "standard" for Bigscreen's own
            QStringList sounds;
            for (const QString &sound : soundFiles) {
                if (!fileBeside(dir, sound, {u"wav"_s}).isEmpty()) {
                    sounds.append(sound);
                }
            }
            if (!sounds.isEmpty()) {
                theme.insert(u"sounds"_s, sounds);
                parts.append(u"sounds"_s);
            } else if (yaml.value(u"sounds"_s).toString() == u"standard"_s) {
                theme.insert(u"soundsStandard"_s, true);
                parts.append(u"sounds"_s);
            }

            const QString icons = yaml.value(u"icons"_s).toString();
            if (safeLookName.match(icons).hasMatch()
                && !QStandardPaths::locate(QStandardPaths::GenericDataLocation, u"icons/"_s + icons + u"/index.theme"_s).isEmpty()) {
                theme.insert(u"icons"_s, icons);
                parts.append(u"icons"_s);
            }

            if (parts.isEmpty()) {
                qWarning().noquote() << "Skipping theme" << dir.path() << ": it changes nothing (colors, wallpaper, sounds or icons)";
                continue;
            }
            theme.insert(u"parts"_s, parts);
            // The picture shown for it: its own preview, or its wallpaper
            const QString preview = fileBeside(dir, yaml.value(u"preview"_s).toString(), pictureSuffixes);
            const QString firstLayer = layers.isEmpty() ? QString() : layers.constFirst().toMap().value(u"file"_s).toString();
            theme.insert(u"preview"_s, !preview.isEmpty() ? preview : !wallpaperFile.isEmpty() ? wallpaperFile : firstLayer);
            byId.insert(id, theme);
        }
    }

    QList<QVariantMap> list = byId.values();
    QCollator collator;
    std::sort(list.begin(), list.end(), [&collator](const QVariantMap &a, const QVariantMap &b) {
        const int orderA = a.value(u"order"_s).toInt();
        const int orderB = b.value(u"order"_s).toInt();
        return orderA != orderB ? orderA < orderB : collator.compare(a.value(u"title"_s).toString(), b.value(u"title"_s).toString()) < 0;
    });
    for (const QVariantMap &theme : std::as_const(list)) {
        m_themes.append(theme);
    }
    return m_themes;
}

QVariantMap System::currentLook()
{
    QVariantMap wallpaper = bigscreenRunning() ? runningWallpaper() : QVariantMap();
    if (wallpaper.isEmpty()) {
        wallpaper = savedWallpaper();
    }
    return {{u"colorScheme"_s, currentScheme()}, {u"icons"_s, currentIcons()}, {u"wallpaper"_s, wallpaper}};
}

QVariantMap System::applyTheme(const QString &id)
{
    QVariantMap theme;
    for (const QVariant &entry : themes()) {
        if (entry.toMap().value(u"id"_s).toString() == id) {
            theme = entry.toMap();
        }
    }
    QVariantMap result{{u"ok"_s, false}, {u"wallpaperLater"_s, false}, {u"schemes"_s, QStringList()}, {u"wallpapers"_s, QStringList()}, {u"soundsKept"_s, false}};
    if (theme.isEmpty()) {
        return result;
    }

    // Colours: a scheme file of its own goes where Plasma looks for them, unless one of that name is there
    const QString colorsFile = theme.value(u"colorsFile"_s).toString();
    if (!colorsFile.isEmpty()) {
        const QString name = QFileInfo(colorsFile).completeBaseName();
        const QString target = dataHome() + u"/color-schemes/"_s + name + u".colors"_s;
        if (!QFileInfo::exists(target)) {
            QDir().mkpath(QFileInfo(target).absolutePath());
            if (QFile::copy(colorsFile, target)) {
                result.insert(u"schemes"_s, QStringList{target});
            }
        }
        useScheme(name);
    } else if (theme.contains(u"colorScheme"_s)) {
        useScheme(theme.value(u"colorScheme"_s).toString());
    }

    if (theme.contains(u"icons"_s)) {
        useIcons(theme.value(u"icons"_s).toString());
    }

    // The wallpaper: a copy beside the tiles, so the theme's folder can change
    const QString wallpaperFile = theme.value(u"wallpaperFile"_s).toString();
    if (!wallpaperFile.isEmpty()) {
        const QString folder = dataHome() + u"/bigscreen-clean/wallpapers"_s;
        QDir().mkpath(folder);
        const QString copy = folder + u'/' + id + u'.' + QFileInfo(wallpaperFile).suffix().toLower();
        QFile::remove(copy);
        if (QFile::copy(wallpaperFile, copy)) {
            result.insert(u"wallpapers"_s, QStringList{copy});
            const QVariantMap wallpaper{{u"plugin"_s, u"org.kde.image"_s}, {u"config"_s, QVariantMap{{u"Image"_s, QUrl::fromLocalFile(copy).toString()}}}};
            result.insert(u"wallpaperLater"_s, !setWallpaper(wallpaper));
        }
    } else if (theme.contains(u"layers"_s)) {
        // Each layer copied into a folder of its own, and the wallpaper told which, back to front
        const QString folder = dataHome() + u"/bigscreen-clean/wallpapers/"_s + id;
        QDir(folder).removeRecursively();
        QDir().mkpath(folder);
        QStringList copies;
        QJsonArray layers;
        for (const QVariant &entry : theme.value(u"layers"_s).toList()) {
            const QVariantMap layer = entry.toMap();
            const QString file = layer.value(u"file"_s).toString();
            const QString copy = folder + u'/' + QFileInfo(file).fileName();
            if (!QFileInfo::exists(copy) && !QFile::copy(file, copy)) {
                continue;
            }
            if (!copies.contains(copy)) {
                copies.append(copy);
            }
            layers.append(QJsonObject{{u"source"_s, QUrl::fromLocalFile(copy).toString()}, {u"effect"_s, layer.value(u"effect"_s).toString()}});
        }
        result.insert(u"wallpapers"_s, copies);
        const QVariantMap wallpaper{{u"plugin"_s, movingPlugin},
                                    {u"config"_s, QVariantMap{{u"Layers"_s, QString::fromUtf8(QJsonDocument(layers).toJson(QJsonDocument::Compact))}}}};
        result.insert(u"wallpaperLater"_s, !setWallpaper(wallpaper));
    } else if (theme.value(u"wallpaperStandard"_s).toBool()) {
        result.insert(u"wallpaperLater"_s, !setWallpaper(standardWallpaper()));
    }

    // The sounds: the user's own wait aside (once) while a theme's are in their place
    const QStringList sounds = theme.value(u"sounds"_s).toStringList();
    if (!sounds.isEmpty() || theme.value(u"soundsStandard"_s).toBool()) {
        const QString kept = soundsKeptFolder();
        if (!QFileInfo::exists(kept)) {
            QDir().mkpath(kept);
            for (const QString &sound : soundFiles) {
                if (QFileInfo::exists(soundsFolder() + u'/' + sound)) {
                    moveFile(soundsFolder() + u'/' + sound, kept + u'/' + sound);
                }
            }
            result.insert(u"soundsKept"_s, true);
        }
        for (const QString &sound : soundFiles) {
            QFile::remove(soundsFolder() + u'/' + sound);
        }
        if (!sounds.isEmpty()) {
            QDir().mkpath(soundsFolder());
        }
        const QString themeFolder = theme.value(u"folder"_s).toString();
        for (const QString &sound : sounds) {
            QFile::copy(themeFolder + u'/' + sound, soundsFolder() + u'/' + sound);
        }
    }

    result.insert(u"ok"_s, true);
    return result;
}

void System::restoreLook(const QVariantMap &before, const QVariantMap &applied)
{
    const QString scheme = before.value(u"colorScheme"_s).toString();
    useScheme(scheme.isEmpty() ? standardScheme : scheme);
    const QString icons = before.value(u"icons"_s).toString();
    useIcons(icons.isEmpty() ? standardIcons : icons);
    const QVariantMap wallpaper = before.value(u"wallpaper"_s).toMap();
    if (wallpaper.value(u"plugin"_s).toString().isEmpty()) {
        // Nothing was known of it before: at least no theme's wallpaper waits for the next start any more
        KConfigGroup state = themeState();
        state.deleteEntry("LaterWallpaper");
        state.sync();
    } else {
        setWallpaper(wallpaper);
    }

    if (applied.value(u"soundsKept"_s).toBool()) {
        const QString kept = soundsKeptFolder();
        for (const QString &sound : soundFiles) {
            QFile::remove(soundsFolder() + u'/' + sound);
            if (QFileInfo::exists(kept + u'/' + sound)) {
                QDir().mkpath(soundsFolder());
                moveFile(kept + u'/' + sound, soundsFolder() + u'/' + sound);
            }
        }
        QDir(kept).removeRecursively();
    }

    // Only files BigScreen-Clean put there itself
    const QString ours = dataHome() + u'/';
    for (const QString &key : {u"schemes"_s, u"wallpapers"_s}) {
        for (const QString &file : applied.value(key).toStringList()) {
            if (file.startsWith(ours) && !file.contains(u"/../"_s)) {
                QFile::remove(file);
                // A moving wallpaper's folder, once its layers are gone
                const QString folder = QFileInfo(file).absolutePath();
                if (folder.startsWith(dataHome() + u"/bigscreen-clean/wallpapers/"_s)) {
                    QDir().rmdir(folder);
                }
            }
        }
    }
}

bool System::applyLaterWallpaper(int waitSeconds)
{
    const QString saved = themeState().readEntry("LaterWallpaper", QString());
    if (saved.isEmpty()) {
        return false;
    }
    const QVariantMap wallpaper = QJsonDocument::fromJson(saved.toUtf8()).object().toVariantMap();
    for (int waited = 0; waited < waitSeconds; ++waited) {
        if (bigscreenRunning()) {
            // The home screen offers its name before every screen has its wallpaper
            QThread::sleep(2);
            if (setRunningWallpaper(wallpaper)) {
                KConfigGroup state = themeState();
                state.deleteEntry("LaterWallpaper");
                state.sync();
                return true;
            }
            return false;
        }
        QThread::sleep(1);
    }
    return false;
}
