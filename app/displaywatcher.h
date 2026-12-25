// SPDX-FileCopyrightText: 2026 BigScreen-Clean contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <QFileSystemWatcher>
#include <QObject>
#include <QStringList>
#include <QTimer>

// Turns a laptop's own screen off while a TV is plugged in, in Plasma Bigscreen only.
//
// KWin remembers screen layouts for each set of connected screens, in one file both sessions share. So
// each set this turned the laptop screen off for is kept in a list: in the desktop session, or once the
// choice is turned off, the laptop screen is turned back on for those sets and they leave the list.
// The screens are read and changed with kscreen-doctor; it looks again whenever screens come or go,
// and when the choice changes.
class DisplayWatcher : public QObject
{
    Q_OBJECT

public:
    explicit DisplayWatcher(bool bigscreenSession, QObject *parent = nullptr);

    // Whether there is anything to do on this computer: it has a lid, or the list has sets in it
    bool needed() const;

    // The settings file and key for the choice: true keeps the laptop screen on with a TV
    static QString configFile();
    static QString configGroup();
    static QString configKey();

private:
    void check();
    void handle(const QByteArray &json);
    void watchConfig();

    QStringList readList() const;
    void writeList(const QStringList &list) const;
    static QString listPath();

    bool m_bigscreenSession;
    bool m_busy = false;
    bool m_again = false;
    QTimer m_settle;
    QFileSystemWatcher m_configWatcher;
};
