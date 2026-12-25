// SPDX-FileCopyrightText: 2026 BigScreen-Clean contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "displaywatcher.h"

#include <KConfig>
#include <KConfigGroup>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QScreen>
#include <QStandardPaths>

using namespace Qt::StringLiterals;

namespace
{
// KScreen's type for a built-in panel
constexpr int PanelType = 7;

bool isBuiltIn(const QJsonObject &output)
{
    const QString name = output.value("name"_L1).toString();
    return output.value("type"_L1).toInt() == PanelType || name.startsWith("eDP"_L1) || name.startsWith("LVDS"_L1) || name.startsWith("DSI"_L1);
}

bool hasLid()
{
    const QDir lids(u"/proc/acpi/button/lid"_s);
    return lids.exists() && !lids.entryList(QDir::Dirs | QDir::NoDotAndDotDot).isEmpty();
}
}

DisplayWatcher::DisplayWatcher(bool bigscreenSession, QObject *parent)
    : QObject(parent)
    , m_bigscreenSession(bigscreenSession)
{
    // Screens come and go in bursts, and a layout change shows as several of them, so wait for quiet
    m_settle.setSingleShot(true);
    m_settle.setInterval(1500);
    connect(&m_settle, &QTimer::timeout, this, &DisplayWatcher::check);

    connect(qGuiApp, &QGuiApplication::screenAdded, &m_settle, qOverload<>(&QTimer::start));
    connect(qGuiApp, &QGuiApplication::screenRemoved, &m_settle, qOverload<>(&QTimer::start));
    connect(&m_configWatcher, &QFileSystemWatcher::fileChanged, this, [this] {
        watchConfig();
        m_settle.start();
    });
    connect(&m_configWatcher, &QFileSystemWatcher::directoryChanged, this, [this] {
        watchConfig();
    });
    watchConfig();
    m_settle.start();
}

bool DisplayWatcher::needed() const
{
    return hasLid() || !readList().isEmpty();
}

QString DisplayWatcher::configFile()
{
    return u"bigscreencleanrc"_s;
}

QString DisplayWatcher::configGroup()
{
    return u"Displays"_s;
}

QString DisplayWatcher::configKey()
{
    return u"LaptopScreenWithTv"_s;
}

// The settings file is replaced, not written in place, so watch it again each time; until it exists, watch its folder
void DisplayWatcher::watchConfig()
{
    const QString folder = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation);
    const QString path = folder + u'/' + configFile();
    if (QFileInfo::exists(path)) {
        if (!m_configWatcher.files().contains(path)) {
            m_configWatcher.addPath(path);
        }
        if (m_configWatcher.directories().contains(folder)) {
            m_configWatcher.removePath(folder);
        }
    } else if (!m_configWatcher.directories().contains(folder)) {
        m_configWatcher.addPath(folder);
    }
}

void DisplayWatcher::check()
{
    if (m_busy) {
        m_again = true;
        return;
    }
    m_busy = true;
    auto *process = new QProcess(this);
    connect(process, &QProcess::finished, this, [this, process](int exitCode) {
        process->deleteLater();
        if (exitCode == 0) {
            handle(process->readAllStandardOutput());
        }
        m_busy = false;
        if (m_again) {
            m_again = false;
            m_settle.start();
        }
    });
    connect(process, &QProcess::errorOccurred, this, [this, process](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) {
            process->deleteLater();
            m_busy = false;
        }
    });
    process->start(u"kscreen-doctor"_s, {u"-j"_s});
}

void DisplayWatcher::handle(const QByteArray &json)
{
    const QJsonArray outputs = QJsonDocument::fromJson(json).object().value("outputs"_L1).toArray();
    QStringList connected;
    QStringList builtInOn;
    QStringList builtInOff;
    bool externalOn = false;
    for (const QJsonValue &value : outputs) {
        const QJsonObject output = value.toObject();
        if (!output.value("connected"_L1).toBool()) {
            continue;
        }
        const QString name = output.value("name"_L1).toString();
        const bool enabled = output.value("enabled"_L1).toBool();
        connected.append(name);
        if (isBuiltIn(output)) {
            (enabled ? builtInOn : builtInOff).append(name);
        } else if (enabled) {
            externalOn = true;
        }
    }
    // Only with a TV showing a picture, so there is never no screen at all
    if (!externalOn || (builtInOn.isEmpty() && builtInOff.isEmpty())) {
        return;
    }
    connected.sort();
    const QString setup = connected.join(u'+');

    const KConfig config(configFile(), KConfig::SimpleConfig);
    const bool keepOn = KConfigGroup(&config, configGroup()).readEntry(configKey(), true);
    const bool turnOff = m_bigscreenSession && !keepOn;

    QStringList list = readList();
    QStringList arguments;
    if (turnOff && !builtInOn.isEmpty()) {
        for (const QString &name : std::as_const(builtInOn)) {
            arguments.append(u"output.%1.disable"_s.arg(name));
        }
        if (!list.contains(setup)) {
            list.append(setup);
        }
    } else if (!turnOff && list.contains(setup)) {
        for (const QString &name : std::as_const(builtInOff)) {
            arguments.append(u"output.%1.enable"_s.arg(name));
        }
        list.removeAll(setup);
    }
    writeList(list);
    if (!arguments.isEmpty()) {
        QProcess::startDetached(u"kscreen-doctor"_s, arguments);
    }
}

QString DisplayWatcher::listPath()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericStateLocation) + u"/bigscreen-clean/laptop-screen-off.json"_s;
}

QStringList DisplayWatcher::readList() const
{
    QFile file(listPath());
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }
    QStringList list;
    for (const QJsonValue &value : QJsonDocument::fromJson(file.readAll()).array()) {
        list.append(value.toString());
    }
    return list;
}

void DisplayWatcher::writeList(const QStringList &list) const
{
    const QString path = listPath();
    if (list.isEmpty()) {
        QFile::remove(path);
        return;
    }
    QDir().mkpath(QFileInfo(path).path());
    QFile file(path);
    if (file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        file.write(QJsonDocument(QJsonArray::fromStringList(list)).toJson());
    }
}
