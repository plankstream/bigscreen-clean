// SPDX-FileCopyrightText: 2026 BigScreen-Clean contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <QJSValue>
#include <QObject>
#include <QQmlEngine>
#include <QVariant>

// What the pages need from the computer: settings files, commands, the list of apps, the distribution
// profile, and the privileged helper. Commands run without blocking; their callbacks get the result.
class System : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    // Whether this runs inside Plasma Bigscreen, where the TV settings take effect
    Q_PROPERTY(bool bigscreenSession READ bigscreenSession CONSTANT)
    Q_PROPERTY(QString userName READ userName CONSTANT)
    // The distribution profile: services, package commands, protected packages and TV apps
    Q_PROPERTY(QVariantMap profile READ profile CONSTANT)
    // Whether the privileged helper is installed, so system changes can be made
    Q_PROPERTY(bool helperAvailable READ helperAvailable CONSTANT)
    // Whether the computer has a lid, as laptops do
    Q_PROPERTY(bool hasLid READ hasLid CONSTANT)

public:
    explicit System(QObject *parent = nullptr);

    bool bigscreenSession() const;
    QString userName() const;
    QVariantMap profile() const;
    bool helperAvailable() const;
    bool hasLid() const;

    // Runs a program; callback(exitCode, output) where output has stdout then stderr
    Q_INVOKABLE void run(const QString &program, const QStringList &arguments, const QJSValue &callback);
    // Runs the helper through pkexec with the given actions; callback(exitCode, output)
    Q_INVOKABLE void runPrivileged(const QStringList &actions, const QJSValue &callback);

    // A value from a settings file as the session sees it (with the Bigscreen settings folder)
    Q_INVOKABLE QVariant readConfig(const QString &file, const QStringList &groups, const QString &key, const QVariant &fallback) const;
    // Writes a value to the user's own settings file, telling running programs about it
    Q_INVOKABLE void writeConfig(const QString &file, const QStringList &groups, const QString &key, const QVariant &value);
    // Removes a value from the user's own settings file
    Q_INVOKABLE void deleteConfig(const QString &file, const QStringList &groups, const QString &key);

    // Text files under the user's config and state folders; a null text removes the file.
    // Paths are relative to ~/.config ("config/…") or ~/.local/state ("state/…").
    Q_INVOKABLE QVariant readText(const QString &path) const;
    Q_INVOKABLE bool writeText(const QString &path, const QVariant &text);

    // Applications shown in menus: [{ id, name, comment, icon, categories, path }], by name
    Q_INVOKABLE QVariantList applications() const;

    // Asks Plasma's power management to read its settings again
    Q_INVOKABLE void reloadPowerSettings();

    // Starts the part that turns a laptop's screen off while a TV is plugged in, unless it runs already
    Q_INVOKABLE void startDisplayWatcher();

private:
    QString resolve(const QString &path) const;
    void finish(int exitCode, const QString &output, QJSValue callback);

    QVariantMap m_profile;
};
