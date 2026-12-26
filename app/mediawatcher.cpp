// SPDX-FileCopyrightText: 2026 BigScreen-Clean contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "mediawatcher.h"

#include <KConfig>
#include <KConfigGroup>

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusVariant>
#include <QDateTime>
#include <QFileInfo>
#include <QStandardPaths>

using namespace Qt::StringLiterals;

namespace
{
const QString prefix = u"org.mpris.MediaPlayer2."_s;
const QString path = u"/org/mpris/MediaPlayer2"_s;
const QString playerInterface = u"org.mpris.MediaPlayer2.Player"_s;
const QString propertiesInterface = u"org.freedesktop.DBus.Properties"_s;

// How long an app plays before it counts, and so can be paused for another
constexpr qint64 settleMs = 2000;

bool isPlayer(const QString &name)
{
    // KDE Connect's players are on a phone or another computer, not on the TV
    return name.startsWith(prefix) && !name.contains("kdeconnect"_L1);
}
}

MediaWatcher::MediaWatcher(QObject *parent)
    : QObject(parent)
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    // Every player's changes, sorted by where they come from
    bus.connect(QString(), path, propertiesInterface, u"PropertiesChanged"_s, this, SLOT(propertiesChanged(QDBusMessage)));

    QDBusConnectionInterface *names = bus.interface();
    connect(names, &QDBusConnectionInterface::serviceOwnerChanged, this, [this](const QString &name, const QString &oldOwner, const QString &newOwner) {
        if (!isPlayer(name)) {
            return;
        }
        if (!oldOwner.isEmpty()) {
            m_players.remove(oldOwner);
        }
        if (!newOwner.isEmpty()) {
            add(name, newOwner);
        }
    });
    const QStringList registered = names->registeredServiceNames().value();
    for (const QString &name : registered) {
        if (isPlayer(name)) {
            add(name, names->serviceOwner(name).value());
        }
    }

    connect(&m_configWatcher, &QFileSystemWatcher::fileChanged, this, [this] {
        watchConfig();
        if (!wanted()) {
            QCoreApplication::quit();
        }
    });
    connect(&m_configWatcher, &QFileSystemWatcher::directoryChanged, this, &MediaWatcher::watchConfig);
    watchConfig();
}

QString MediaWatcher::configFile()
{
    return u"bigscreencleanrc"_s;
}

QString MediaWatcher::configGroup()
{
    return u"Media"_s;
}

QString MediaWatcher::configKey()
{
    return u"OnePlayerAtATime"_s;
}

bool MediaWatcher::wanted()
{
    const KConfig config(configFile(), KConfig::SimpleConfig);
    return KConfigGroup(&config, configGroup()).readEntry(configKey(), false);
}

// The settings file is replaced, not written in place, so watch it again each time; until it exists, watch its folder
void MediaWatcher::watchConfig()
{
    const QString folder = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation);
    const QString file = folder + u'/' + configFile();
    if (QFileInfo::exists(file)) {
        if (!m_configWatcher.files().contains(file)) {
            m_configWatcher.addPath(file);
        }
        if (m_configWatcher.directories().contains(folder)) {
            m_configWatcher.removePath(folder);
        }
    } else if (!m_configWatcher.directories().contains(folder)) {
        m_configWatcher.addPath(folder);
    }
}

void MediaWatcher::add(const QString &name, const QString &owner)
{
    if (owner.isEmpty()) {
        return;
    }
    m_players.insert(owner, Player{name, false, 0});

    // Whether it plays already; one playing from before counts at once
    QDBusMessage get = QDBusMessage::createMethodCall(owner, path, propertiesInterface, u"Get"_s);
    get << playerInterface << u"PlaybackStatus"_s;
    auto *call = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(get), this);
    connect(call, &QDBusPendingCallWatcher::finished, this, [this, owner](QDBusPendingCallWatcher *call) {
        call->deleteLater();
        const QDBusPendingReply<QDBusVariant> reply = *call;
        auto player = m_players.find(owner);
        if (reply.isValid() && player != m_players.end() && player->since == 0 && reply.value().variant().toString() == "Playing"_L1) {
            player->playing = true;
            player->since = 1;
        }
    });
}

void MediaWatcher::propertiesChanged(const QDBusMessage &message)
{
    const QList<QVariant> arguments = message.arguments();
    if (arguments.size() < 2 || arguments.at(0).toString() != playerInterface) {
        return;
    }
    const QVariantMap changed = qdbus_cast<QVariantMap>(arguments.at(1));
    const auto status = changed.constFind(u"PlaybackStatus"_s);
    if (status != changed.constEnd()) {
        setPlaying(message.service(), status->toString() == "Playing"_L1);
    }
}

void MediaWatcher::setPlaying(const QString &owner, bool playing)
{
    auto player = m_players.find(owner);
    if (player == m_players.end() || player->playing == playing) {
        return;
    }
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    player->playing = playing;
    player->since = now;
    if (!playing) {
        return;
    }

    // The others that have been playing for a while are paused; one that started just now with it is left
    for (auto other = m_players.begin(); other != m_players.end(); ++other) {
        if (other.key() == owner || !other->playing || now - other->since < settleMs) {
            continue;
        }
        QDBusConnection::sessionBus().asyncCall(QDBusMessage::createMethodCall(other.key(), path, playerInterface, u"Pause"_s));
    }
}
