// SPDX-FileCopyrightText: 2026 BigScreen-Clean contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "system.h"

#include <KApplicationTrader>
#include <KConfig>
#include <KConfigGroup>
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
#include <QProcess>
#include <QStandardPaths>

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

void System::startDisplayWatcher()
{
    QProcess::startDetached(QCoreApplication::applicationFilePath(), {u"--displays"_s});
}

void System::finish(int exitCode, const QString &output, QJSValue callback)
{
    if (callback.isCallable()) {
        callback.call({exitCode, output});
    }
}

void System::run(const QString &program, const QStringList &arguments, const QJSValue &callback)
{
    auto *process = new QProcess(this);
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
