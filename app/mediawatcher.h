// SPDX-FileCopyrightText: 2026 BigScreen-Clean contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <QDBusMessage>
#include <QFileSystemWatcher>
#include <QHash>
#include <QObject>

// Lets only one app play at a time, in Plasma Bigscreen: when an app starts playing, the others that were
// playing are paused. Apps are seen through the desktop's media controls (MPRIS), which media players and
// web browsers offer. It quits once the choice is turned off.
//
// An app counts as playing only once it has played for a moment, so a browser and the desktop's copy of
// its controls, which start together, don't pause each other. Players mirrored from phones by KDE Connect
// are left alone, as they don't play on the TV.
class MediaWatcher : public QObject
{
    Q_OBJECT

public:
    explicit MediaWatcher(QObject *parent = nullptr);

    // Whether the choice is on
    static bool wanted();

    // The settings file, group and key for the choice: true pauses other apps
    static QString configFile();
    static QString configGroup();
    static QString configKey();

private Q_SLOTS:
    void propertiesChanged(const QDBusMessage &message);

private:
    struct Player {
        QString name;
        bool playing = false;
        qint64 since = 0;
    };

    void add(const QString &name, const QString &owner);
    void setPlaying(const QString &owner, bool playing);
    void watchConfig();

    // By the player's unique bus address, which signals come from
    QHash<QString, Player> m_players;
    QFileSystemWatcher m_configWatcher;
};
