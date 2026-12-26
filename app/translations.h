// SPDX-FileCopyrightText: 2026 BigScreen-Clean contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <QObject>
#include <QQmlEngine>
#include <QVariantList>

// Translations people can drop in, and the language the app shows.
//
// A translation is a .po file (as translators make them) or a compiled .mo file, named for its language,
// such as de.po or pt_BR.po, in a "translations" folder under the app's name in the data folders:
// ~/.local/share/APP/translations for one person, /usr/share/APP/translations for everyone. At start-up
// each .po file is compiled into the cache, where KI18n finds it ahead of the system's translations, so
// a dropped-in file also corrects an installed translation. The language chosen in the app's settings,
// or the system's, applies from the next start.
class Translations : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    // The languages there are translations for, as { code, name } with the name in its own language,
    // English first, then by name
    Q_PROPERTY(QVariantList languages READ languages CONSTANT)
    // The chosen language's code, or empty for the system's
    Q_PROPERTY(QString language READ language WRITE setLanguage NOTIFY languageChanged)
    // Whether the chosen language differs from the one shown now, so a restart is needed
    Q_PROPERTY(bool restartNeeded READ restartNeeded NOTIFY languageChanged)
    // Where one person drops in translations
    Q_PROPERTY(QString folder READ folder CONSTANT)

public:
    // Compiles the dropped-in translations and applies the chosen language. Call before anything is
    // translated, right after the application object is made and its translation domain set.
    static void setup(const QByteArray &domain);

    static Translations *create(QQmlEngine *qmlEngine, QJSEngine *jsEngine);

    QVariantList languages() const;
    QString language() const;
    void setLanguage(const QString &language);
    bool restartNeeded() const;
    QString folder() const;

    // Starts the app again with the same arguments, to show the chosen language
    Q_INVOKABLE void restart();

    // Turns a .po file's text into a .mo file's; empty if it has nothing translated. Entries marked fuzzy
    // are left out, as gettext does.
    static QByteArray compile(const QByteArray &po);

Q_SIGNALS:
    void languageChanged();

private:
    explicit Translations(const QByteArray &domain, QObject *parent = nullptr);

    QString settingsPath() const;

    QByteArray m_domain;
    QString m_appName;
    QString m_language;
    QString m_startLanguage;
    QStringList m_codes;
};
