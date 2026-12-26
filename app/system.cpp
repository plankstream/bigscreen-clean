// SPDX-FileCopyrightText: 2026 BigScreen-Clean contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "system.h"

#include <KApplicationTrader>
#include <KConfig>
#include <KConfigGroup>
#include <KDesktopFile>
#include <KLocalizedString>
#include <KSharedConfig>

#include <QCollator>
#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCall>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLibraryInfo>
#include <QProcess>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTextStream>

#include <dlfcn.h>
#include <pwd.h>
#include <unistd.h>

using namespace Qt::StringLiterals;

namespace
{
// sync() is deprecated from KDE Frameworks 6.33 for syncNow(), but builds made where syncNow() exists then
// fail to start on older systems such as openSUSE Slowroll, so sync() is kept until both have it
void syncConfig(KConfig &config)
{
    QT_WARNING_PUSH
    QT_WARNING_DISABLE_DEPRECATED
    config.sync();
    QT_WARNING_POP
}

KConfigGroup nestedGroup(KConfigGroup group, const QStringList &groups)
{
    for (const QString &name : groups.mid(1)) {
        group = group.group(name);
    }
    return group;
}

QVariantMap loadProfile()
{
    const QString dir = qEnvironmentVariableIsSet("BIGSCREEN_CLEAN_PROFILE_DIR") ? qEnvironmentVariable("BIGSCREEN_CLEAN_PROFILE_DIR")
                                                                                 : QStringLiteral(PROFILE_DIR);
    QStringList ids;
    QFile osRelease(u"/etc/os-release"_s);
    if (osRelease.open(QIODevice::ReadOnly)) {
        const auto lines = QString::fromUtf8(osRelease.readAll()).split(u'\n');
        for (const QString &line : lines) {
            if (line.startsWith(u"ID="_s) || line.startsWith(u"ID_LIKE="_s)) {
                QString value = line.section(u'=', 1);
                value.remove(u'"');
                ids << value.split(u' ', Qt::SkipEmptyParts);
            }
        }
    }
    for (QString id : std::as_const(ids)) {
        if (id.startsWith(u"opensuse"_s) || id == u"suse"_s) {
            id = u"opensuse"_s;
        }
        QFile file(dir + u'/' + id + u".json"_s);
        if (file.open(QIODevice::ReadOnly)) {
            return QJsonDocument::fromJson(file.readAll()).object().toVariantMap();
        }
    }
    return {};
}
}

System::System(QObject *parent)
    : QObject(parent)
    , m_profile(loadProfile())
{
}

bool System::bigscreenSession() const
{
    return qEnvironmentVariable("PLASMA_PLATFORM").contains(u"mediacenter"_s);
}

QString System::userName() const
{
    const passwd *pw = getpwuid(getuid());
    return pw ? QString::fromLocal8Bit(pw->pw_name) : QString();
}

QVariantMap System::profile() const
{
    return m_profile;
}

bool System::helperAvailable() const
{
    return QFileInfo(QStringLiteral(HELPER_PATH)).isExecutable() && !QStandardPaths::findExecutable(u"pkexec"_s).isEmpty();
}

bool System::hasLid() const
{
    const QDir lids(u"/proc/acpi/button/lid"_s);
    return lids.exists() && !lids.entryList(QDir::Dirs | QDir::NoDotAndDotDot).isEmpty();
}

QVariantMap System::batteryLimit() const
{
    const QDir supplies(u"/sys/class/power_supply"_s);
    for (const QString &name : supplies.entryList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::System)) {
        QFile type(supplies.filePath(name + u"/type"_s));
        QFile limit(supplies.filePath(name + u"/charge_control_end_threshold"_s));
        if (!type.open(QIODevice::ReadOnly) || type.readAll().trimmed() != "Battery" || !limit.open(QIODevice::ReadOnly)) {
            continue;
        }
        return {{u"supported"_s, true},
                {u"limit"_s, limit.readAll().trimmed().toInt()},
                {u"kept"_s, QFile::exists(u"/etc/udev/rules.d/90-bigscreen-clean-battery.rules"_s)}};
    }
    return {{u"supported"_s, false}, {u"limit"_s, 0}, {u"kept"_s, false}};
}

QStringList System::missingCodecs() const
{
    const QList<std::pair<const char *, QString>> wanted = {
        {"h264", i18nc("@info video format", "H.264")},
        {"hevc", i18nc("@info video format", "HEVC (H.265)")},
        {"eac3", i18nc("@info sound format", "Dolby Digital Plus")},
    };
    // Loading Qt's FFmpeg plugin brings in the libavcodec it uses, as several can be installed side by side
    const QString plugin = QLibraryInfo::path(QLibraryInfo::PluginsPath) + u"/multimedia/libffmpegmediaplugin.so"_s;
    dlopen(QFile::encodeName(plugin).constData(), RTLD_LAZY | RTLD_LOCAL);
    void *library = nullptr;
    for (int flags : {RTLD_NOLOAD, 0}) {
        for (int major = 64; major >= 58 && !library; --major) {
            library = dlopen(QByteArray("libavcodec.so." + QByteArray::number(major)).constData(), RTLD_LAZY | RTLD_LOCAL | flags);
        }
    }
    using FindDecoder = const void *(*)(const char *);
    const auto find = library ? reinterpret_cast<FindDecoder>(dlsym(library, "avcodec_find_decoder_by_name")) : nullptr;
    QStringList missing;
    for (const auto &[decoder, name] : wanted) {
        if (!find || !find(decoder)) {
            missing << name;
        }
    }
    return missing;
}

void System::startDisplayWatcher()
{
    QProcess::startDetached(QCoreApplication::applicationFilePath(), {u"--displays"_s});
}

void System::startMediaWatcher()
{
    QProcess::startDetached(QCoreApplication::applicationFilePath(), {u"--media"_s});
}

void System::finish(int exitCode, const QString &output, QJSValue callback)
{
    if (callback.isCallable()) {
        callback.call({exitCode, output});
    }
    // Counted down after the callback, which may start the next command of a chain
    m_running--;
    Q_EMIT runningChanged();
}

QString System::helperPath() const
{
    return QStringLiteral(HELPER_PATH);
}

int System::running() const
{
    return m_running;
}

void System::print(const QString &text)
{
    QTextStream(stdout) << text << Qt::endl;
}

void System::run(const QString &program, const QStringList &arguments, const QJSValue &callback)
{
    auto *process = new QProcess(this);
    m_running++;
    Q_EMIT runningChanged();
    process->setProcessChannelMode(QProcess::SeparateChannels);
    connect(process, &QProcess::finished, this, [this, process, callback](int exitCode, QProcess::ExitStatus status) {
        const QString output = QString::fromUtf8(process->readAllStandardOutput() + process->readAllStandardError());
        process->deleteLater();
        finish(status == QProcess::NormalExit ? exitCode : -1, output, callback);
    });
    connect(process, &QProcess::errorOccurred, this, [this, process, program, callback](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) {
            process->deleteLater();
            finish(-1, program + u" couldn't be started"_s, callback);
        }
    });
    process->start(program, arguments);
}

void System::runPrivileged(const QStringList &actions, const QJSValue &callback)
{
    run(u"pkexec"_s, QStringList{QStringLiteral(HELPER_PATH)} + actions, callback);
}

QVariant System::readConfig(const QString &file, const QStringList &groups, const QString &key, const QVariant &fallback) const
{
    if (groups.isEmpty()) {
        return fallback;
    }
    auto config = KSharedConfig::openConfig(file);
    config->reparseConfiguration();
    const KConfigGroup group = nestedGroup(config->group(groups.first()), groups);
    return group.readEntry(key, fallback);
}

void System::writeConfig(const QString &file, const QStringList &groups, const QString &key, const QVariant &value)
{
    if (groups.isEmpty()) {
        return;
    }
    KConfig config(file, KConfig::SimpleConfig);
    KConfigGroup group = nestedGroup(config.group(groups.first()), groups);
    group.writeEntry(key, value, KConfigGroup::Notify);
    syncConfig(config);
}

void System::deleteConfig(const QString &file, const QStringList &groups, const QString &key)
{
    if (groups.isEmpty()) {
        return;
    }
    KConfig config(file, KConfig::SimpleConfig);
    KConfigGroup group = nestedGroup(config.group(groups.first()), groups);
    group.deleteEntry(key, KConfigGroup::Notify);
    syncConfig(config);
}

QString System::resolve(const QString &path) const
{
    // Only plain names under the two folders, so a page can't reach anywhere else
    if (path.contains(u".."_s)) {
        return {};
    }
    if (path.startsWith(u"config/"_s)) {
        return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + path.mid(6);
    }
    if (path.startsWith(u"state/"_s)) {
        return QStandardPaths::writableLocation(QStandardPaths::GenericStateLocation) + u"/bigscreen-clean"_s + path.mid(5);
    }
    return {};
}

QVariant System::readText(const QString &path) const
{
    QFile file(resolve(path));
    if (file.fileName().isEmpty() || !file.open(QIODevice::ReadOnly)) {
        return QVariant::fromValue(nullptr);
    }
    return QString::fromUtf8(file.readAll());
}

bool System::writeText(const QString &path, const QVariant &text)
{
    const QString fileName = resolve(path);
    if (fileName.isEmpty()) {
        return false;
    }
    if (text.isNull() || !text.isValid()) {
        return !QFile::exists(fileName) || QFile::remove(fileName);
    }
    QDir().mkpath(QFileInfo(fileName).absolutePath());
    QFile file(fileName);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        return false;
    }
    return file.write(text.toString().toUtf8()) >= 0;
}

QVariantList System::applications() const
{
    // The same rules as the Bigscreen launcher, without its list of hidden apps
    const KService::List services = KApplicationTrader::query([](const KService::Ptr &service) {
        return !service->noDisplay() && service->showOnCurrentPlatform() && !service->property<bool>(u"Terminal"_s) && service->isApplication();
    });

    QVariantList apps;
    for (const KService::Ptr &service : services) {
        apps.append(QVariantMap{
            {u"id"_s, service->desktopEntryName()},
            {u"name"_s, service->name()},
            {u"comment"_s, service->comment().isEmpty() ? service->genericName() : service->comment()},
            {u"icon"_s, service->icon()},
            {u"categories"_s, service->categories()},
            {u"path"_s, service->entryPath()},
        });
    }
    QCollator collator;
    collator.setCaseSensitivity(Qt::CaseInsensitive);
    std::sort(apps.begin(), apps.end(), [&collator](const QVariant &a, const QVariant &b) {
        return collator.compare(a.toMap().value(u"name"_s).toString(), b.toMap().value(u"name"_s).toString()) < 0;
    });
    return apps;
}

void System::reloadPowerSettings()
{
    auto message = QDBusMessage::createMethodCall(u"org.kde.Solid.PowerManagement"_s,
                                                  u"/org/kde/Solid/PowerManagement"_s,
                                                  u"org.kde.Solid.PowerManagement"_s,
                                                  u"refreshStatus"_s);
    QDBusConnection::sessionBus().asyncCall(message);
}

QString System::streamingTilePath(const QString &id) const
{
    static const QRegularExpression safeId(u"^[a-z0-9][a-z0-9-]*$"_s);
    if (!safeId.match(id).hasMatch()) {
        return {};
    }
    // Named under the app's own id, so the TV launcher and the Apps step count them as TV apps
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + u"/applications/io.github.plankstream.BigscreenClean.stream-"_s + id
        + u".desktop"_s;
}

QStringList System::streamingTiles() const
{
    QStringList ids;
    const QVariantList services = m_profile.value(u"streamingServices"_s).toList();
    for (const QVariant &service : services) {
        const QString id = service.toMap().value(u"id"_s).toString();
        const QString path = streamingTilePath(id);
        if (!path.isEmpty() && QFile::exists(path)) {
            ids.append(id);
        }
    }
    return ids;
}

bool System::setStreamingTile(const QString &id, bool on)
{
    const QString path = streamingTilePath(id);
    QVariantMap service;
    const QVariantList services = m_profile.value(u"streamingServices"_s).toList();
    for (const QVariant &entry : services) {
        if (entry.toMap().value(u"id"_s).toString() == id) {
            service = entry.toMap();
        }
    }
    if (path.isEmpty() || service.isEmpty()) {
        return false;
    }

    bool done = true;
    if (!on) {
        done = !QFile::exists(path) || QFile::remove(path);
    } else {
        // Only what a desktop file can hold as it is: no field codes, quotes or line breaks
        static const QRegularExpression safeTitle(u"^[\\w][\\w +.&'!-]*$"_s);
        static const QRegularExpression safeUrl(u"^https://[A-Za-z0-9.-]+/[A-Za-z0-9./_-]*$"_s);
        static const QRegularExpression safeApp(u"^[A-Za-z0-9][A-Za-z0-9._-]*$"_s);
        const QString title = service.value(u"title"_s).toString();
        const QString url = service.value(u"url"_s).toString();
        const QString app = m_profile.value(u"streamingBrowser"_s).toMap().value(u"app"_s).toString();
        if (!safeTitle.match(title).hasMatch() || !safeUrl.match(url).hasMatch() || !safeApp.match(app).hasMatch()) {
            return false;
        }
        // The service's name tile, or a plain TV
        QString icon = service.value(u"icon"_s).toString();
        if (!safeApp.match(icon).hasMatch()) {
            icon = u"video-television"_s;
        }
        const QString text = u"[Desktop Entry]\n"
                             u"Type=Application\n"
                             u"Name=%1\n"
                             u"Comment=%2\n"
                             u"Exec=flatpak run %3 --app=%4 --start-fullscreen\n"
                             u"Icon=%6\n"
                             u"Categories=AudioVideo;Video;Player;\n"
                             u"X-BigscreenClean-Streaming=%5\n"_s.arg(title,
                                                                       i18n("%1 in its own full-screen window", title),
                                                                       app,
                                                                       url,
                                                                       id,
                                                                       icon);
        QDir().mkpath(QFileInfo(path).absolutePath());
        QSaveFile file(path);
        done = file.open(QIODevice::WriteOnly) && file.write(text.toUtf8()) >= 0 && file.commit();
        // A tile already on the Favorites row gets its new name and picture there too
        if (done) {
            refreshFavorite(QFileInfo(path).completeBaseName());
        }
    }
    // The launcher picks up new and removed apps once the app list is rebuilt
    QProcess::startDetached(u"kbuildsycoca6"_s, {});
    return done;
}

namespace
{
// The home screen's favorites, as it keeps them: groups "0", "1"… under [Favs] in ~/.config/bigscreen-favs,
// each with the fields of its app list. It reads them in group order and writes them all back on a change
const QString favoritesFile = u"bigscreen-favs"_s;
const QStringList favoriteKeys{u"storageId"_s, u"entryPath"_s, u"desktopPath"_s, u"name"_s, u"comment"_s, u"icon"_s, u"categories"_s, u"startupNotify"_s};

QList<QMap<QString, QString>> readFavorites(KConfigGroup &favs)
{
    QStringList groups = favs.groupList();
    std::sort(groups.begin(), groups.end(), [](const QString &a, const QString &b) {
        return a.toInt() < b.toInt();
    });
    QList<QMap<QString, QString>> list;
    for (const QString &name : std::as_const(groups)) {
        const KConfigGroup group = favs.group(name);
        QMap<QString, QString> fav;
        for (const QString &key : favoriteKeys) {
            fav.insert(key, group.readEntry(key, QString()));
        }
        list.append(fav);
    }
    return list;
}

void writeFavorites(KConfig &config, KConfigGroup &favs, const QList<QMap<QString, QString>> &list)
{
    favs.deleteGroup();
    for (int i = 0; i < list.size(); ++i) {
        KConfigGroup group = config.group(u"Favs"_s).group(QString::number(i));
        for (const QString &key : favoriteKeys) {
            group.writeEntry(key, list.at(i).value(key));
        }
    }
    config.sync();
}

// A favorite for an app, from its desktop file; empty if there's none
QMap<QString, QString> favoriteFor(const QString &desktopId)
{
    const QString storageId = desktopId + u".desktop"_s;
    const QString path = QStandardPaths::locate(QStandardPaths::ApplicationsLocation, storageId);
    if (path.isEmpty()) {
        return {};
    }
    KDesktopFile file(path);
    const KConfigGroup entry = file.desktopGroup();
    return {
        {u"storageId"_s, storageId},
        {u"entryPath"_s, entry.readEntry("Exec", QString())},
        {u"desktopPath"_s, path},
        {u"name"_s, file.readName()},
        {u"comment"_s, file.readComment()},
        {u"icon"_s, file.readIcon()},
        {u"categories"_s, entry.readXdgListEntry("Categories").join(u',')},
        {u"startupNotify"_s, entry.readEntry("StartupNotify", true) ? u"true"_s : u"false"_s},
    };
}
}

void System::refreshFavorite(const QString &desktopId)
{
    KConfig config(favoritesFile, KConfig::SimpleConfig);
    KConfigGroup favs = config.group(u"Favs"_s);
    QList<QMap<QString, QString>> list = readFavorites(favs);
    const QString storageId = desktopId + u".desktop"_s;
    for (auto &fav : list) {
        if (fav.value(u"storageId"_s) == storageId) {
            const auto fresh = favoriteFor(desktopId);
            if (!fresh.isEmpty() && fresh != fav) {
                fav = fresh;
                writeFavorites(config, favs, list);
            }
            return;
        }
    }
}

QStringList System::favorites() const
{
    KConfig config(favoritesFile, KConfig::SimpleConfig);
    KConfigGroup favs = config.group(u"Favs"_s);
    QStringList ids;
    const auto list = readFavorites(favs);
    for (const auto &fav : list) {
        QString id = fav.value(u"storageId"_s);
        if (id.endsWith(u".desktop"_s)) {
            id.chop(8);
        }
        ids.append(id);
    }
    return ids;
}

QStringList System::addFavorites(const QStringList &desktopIds)
{
    static const QRegularExpression safeId(u"^[A-Za-z0-9][A-Za-z0-9._-]*$"_s);
    KConfig config(favoritesFile, KConfig::SimpleConfig);
    KConfigGroup favs = config.group(u"Favs"_s);
    QList<QMap<QString, QString>> list = readFavorites(favs);

    QStringList added;
    for (const QString &id : desktopIds) {
        if (!safeId.match(id).hasMatch()) {
            continue;
        }
        const QString storageId = id + u".desktop"_s;
        const auto fav = favoriteFor(id);
        if (fav.isEmpty() || std::any_of(list.cbegin(), list.cend(), [&storageId](const auto &fav) {
                return fav.value(u"storageId"_s) == storageId;
            })) {
            continue;
        }
        list.append(fav);
        added.append(id);
    }
    if (!added.isEmpty()) {
        writeFavorites(config, favs, list);
    }
    return added;
}

void System::removeFavorites(const QStringList &desktopIds)
{
    KConfig config(favoritesFile, KConfig::SimpleConfig);
    KConfigGroup favs = config.group(u"Favs"_s);
    QList<QMap<QString, QString>> list = readFavorites(favs);
    const qsizetype before = list.size();
    list.removeIf([&desktopIds](const auto &fav) {
        QString id = fav.value(u"storageId"_s);
        if (id.endsWith(u".desktop"_s)) {
            id.chop(8);
        }
        return desktopIds.contains(id);
    });
    if (list.size() != before) {
        writeFavorites(config, favs, list);
    }
}
