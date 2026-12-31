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
    // Where the privileged helper is
    Q_PROPERTY(QString helperPath READ helperPath CONSTANT)
    // Whether the computer has a lid, as laptops do
    Q_PROPERTY(bool hasLid READ hasLid CONSTANT)
    // Commands started with run() that haven't finished
    Q_PROPERTY(int running READ running NOTIFY runningChanged)

public:
    explicit System(QObject *parent = nullptr);

    bool bigscreenSession() const;
    QString userName() const;
    QVariantMap profile() const;
    bool helperAvailable() const;
    bool hasLid() const;
    QString helperPath() const;
    int running() const;

    // Writes a line to standard output, for the command line
    Q_INVOKABLE void print(const QString &text);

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

    // A battery that can stop charging at a limit: { supported, limit (now, in percent), kept (set again at
    // each start-up by BigScreen-Clean's rule) }
    Q_INVOKABLE QVariantMap batteryLimit() const;
    // Common video and sound formats the media players can't play, by name for people; FFmpeg's own
    // decoders are looked up in the FFmpeg that Qt's media plugin uses
    Q_INVOKABLE QStringList missingCodecs() const;

    // Starts the part that turns a laptop's screen off while a TV is plugged in, unless it runs already
    Q_INVOKABLE void startDisplayWatcher();
    // Starts the part that lets only one app play at a time, unless it runs already
    Q_INVOKABLE void startMediaWatcher();

    // The streaming services, one YAML file each in the "bigscreen-clean/streaming" data folders (one
    // person's own replace everyone's of the same name), as { id, title, url, picture, on }, by title.
    // A tile whose file was taken away is listed too, with missing set, so it can be removed
    Q_INVOKABLE QVariantList streamingServices();
    // The folder where one person adds streaming services
    Q_INVOKABLE QString streamingFolder() const;
    // The streaming services that have a tile in the user's apps, by id
    Q_INVOKABLE QStringList streamingTiles();
    // Adds or removes the tile for a streaming service; it opens the service's website full screen in
    // the profile's streaming browser; with arrows, the remote's arrows move between the website's buttons
    // (the browser's spatial navigation). False if it couldn't be done
    Q_INVOKABLE bool setStreamingTile(const QString &id, bool on, bool arrows = true, bool aura = false);

    // Puts apps on the Bigscreen home screen's Favorites row, after the ones there, by desktop file name
    // without ".desktop"; returns the ones added. The home screen reads the row when it starts
    Q_INVOKABLE QStringList addFavorites(const QStringList &desktopIds);
    // The apps on the Favorites row now, by desktop file name without ".desktop"
    Q_INVOKABLE QStringList favorites() const;
    // Takes apps added that way off the row again
    Q_INVOKABLE void removeFavorites(const QStringList &desktopIds);

    // KDE's wallet, where Wi-Fi and app passwords are kept: { enabled, exists, unlocked (open now, so what's
    // in it can be read) }
    Q_INVOKABLE QVariantMap walletState() const;
    // Asks for the wallet's password on the screen, without waiting for it
    Q_INVOKABLE void unlockWallet();
    // Puts a new wallet with no password in place of the user's, so it opens without asking, as the login
    // screen opens one whose password is the user's own. The old wallet's files move to a folder beside it,
    // and what's in it is copied over when it's open now. { ok, error, backup (that folder), copied }
    Q_INVOKABLE QVariantMap makeOpenWallet();
    // Puts the wallet kept in that folder back; the one made above moves into the folder
    Q_INVOKABLE bool restoreWallet(const QString &backup);

    // Themes: one folder each in the "bigscreen-clean/themes" data folders (one person's own replace
    // everyone's of the same name), with a theme.yaml and the parts it changes: colours, wallpaper,
    // navigation sounds, icons. As { id, title, description, preview, swatches, parts }, by title
    Q_INVOKABLE QVariantList themes();
    // The folder where one person adds themes
    Q_INVOKABLE QString themesFolder() const;
    // The look now, as a theme changes it, for Undo: { colorScheme, icons, wallpaper { plugin, config } }
    Q_INVOKABLE QVariantMap currentLook();
    // Applies a theme's parts. { ok, wallpaperLater (Bigscreen isn't running: it changes at its next start),
    // schemes and wallpapers (files copied for it), soundsKept (the user's own sounds were put aside) }
    Q_INVOKABLE QVariantMap applyTheme(const QString &id);
    // Puts the look back as currentLook() gave it, and takes away what applyTheme() copied
    Q_INVOKABLE void restoreLook(const QVariantMap &before, const QVariantMap &applied);
    // A wallpaper chosen while Bigscreen wasn't running, applied once its home screen is there; waits for it
    // up to the given seconds. False if there's none or it didn't come
    static bool applyLaterWallpaper(int waitSeconds);

Q_SIGNALS:
    void runningChanged();

private:
    int m_running = 0;

    // Brings an app's entry on the Favorites row up to date with its desktop file, if it's there
    void refreshFavorite(const QString &desktopId);
    QString streamingTilePath(const QString &id) const;
    // The picture for a service's tile: its own, copied beside the tiles, an icon name, or a name tile
    // made from its colours
    QString tilePicture(const QVariantMap &service) const;
    QVariantList m_streaming;
    bool m_streamingRead = false;
    QVariantList m_themes;
    bool m_themesRead = false;

    QString resolve(const QString &path) const;
    void finish(int exitCode, const QString &output, QJSValue callback);

    QVariantMap m_profile;
};
