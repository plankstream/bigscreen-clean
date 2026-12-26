// SPDX-FileCopyrightText: 2026 BigScreen-Clean contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "translations.h"

#include <KLocalizedString>

#include <QCollator>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLocale>
#include <QMap>
#include <QProcess>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>

using namespace Qt::StringLiterals;

namespace
{
Translations *s_instance = nullptr;

// A language code as files are named: de, pt_BR, sr@latin
const QRegularExpression languageCode(u"^[a-z]{2,3}(_[A-Z]{2})?(@[a-z]+)?$"_s);

// Unescapes a quoted .po string: "text" without its quotes, with \n, \t, \" and \\ turned into characters
QByteArray unquote(const QByteArray &quoted)
{
    const qsizetype start = quoted.indexOf('"');
    const qsizetype end = quoted.lastIndexOf('"');
    if (start < 0 || end <= start) {
        return {};
    }
    QByteArray result;
    result.reserve(end - start);
    for (qsizetype i = start + 1; i < end; ++i) {
        char c = quoted.at(i);
        if (c == '\\' && i + 1 < end) {
            c = quoted.at(++i);
            switch (c) {
            case 'n': c = '\n'; break;
            case 't': c = '\t'; break;
            case 'r': c = '\r'; break;
            case 'a': c = '\a'; break;
            default: break; // \" and \\ and anything else: the character itself
            }
        }
        result.append(c);
    }
    return result;
}

struct Entry {
    QByteArray context;
    QByteArray id;
    QByteArray plural;
    QMap<int, QByteArray> strings;
    bool hasContext = false;
    bool fuzzy = false;
};

QString languageName(const QString &code)
{
    if (code == "en"_L1) {
        return u"English"_s;
    }
    const QString base = code.section(u'@', 0, 0);
    const QString variant = code.section(u'@', 1);
    const QLocale locale(base);
    QString name = locale.language() == QLocale::C ? code : locale.nativeLanguageName();
    if (base.contains(u'_') && locale.language() != QLocale::C) {
        name += u" (%1)"_s.arg(locale.nativeTerritoryName());
    }
    if (!variant.isEmpty()) {
        name += u" (%1)"_s.arg(variant);
    }
    if (!name.isEmpty()) {
        name[0] = name.at(0).toUpper();
    }
    return name;
}
}

QByteArray Translations::compile(const QByteArray &po)
{
    QList<Entry> entries;
    Entry entry;
    bool inEntry = false;
    bool pendingFuzzy = false;
    QByteArray *target = nullptr;

    const auto finish = [&] {
        if (inEntry) {
            entries.append(entry);
        }
        entry = Entry();
        inEntry = false;
        target = nullptr;
    };

    const QList<QByteArray> lines = po.split('\n');
    for (QByteArray line : lines) {
        line = line.trimmed();
        // Obsolete entries ("#~") are kept by tools but never used
        if (line.isEmpty() || line.startsWith("#~")) {
            continue;
        }
        // Comments and flags come before the entry they're for
        if (line.startsWith('#')) {
            if (!entry.strings.isEmpty()) {
                finish();
            }
            if (line.startsWith("#,") && line.contains("fuzzy")) {
                pendingFuzzy = true;
            }
            continue;
        }
        if (line.startsWith('"')) {
            if (target) {
                target->append(unquote(line));
            }
            continue;
        }
        const bool starts = line.startsWith("msgctxt ") || line.startsWith("msgid ");
        if (starts && !entry.strings.isEmpty()) {
            finish();
        }
        if (!inEntry) {
            inEntry = true;
            entry.fuzzy = pendingFuzzy;
            pendingFuzzy = false;
        }
        if (line.startsWith("msgctxt ")) {
            entry.hasContext = true;
            entry.context = unquote(line);
            target = &entry.context;
        } else if (line.startsWith("msgid_plural ")) {
            entry.plural = unquote(line);
            target = &entry.plural;
        } else if (line.startsWith("msgid ")) {
            entry.id = unquote(line);
            target = &entry.id;
        } else if (line.startsWith("msgstr[")) {
            const int index = line.mid(7, line.indexOf(']') - 7).toInt();
            entry.strings[index] = unquote(line);
            target = &entry.strings[index];
        } else if (line.startsWith("msgstr ")) {
            entry.strings[0] = unquote(line);
            target = &entry.strings[0];
        }
    }
    finish();

    // Original → translation, both as gettext keeps them
    QMap<QByteArray, QByteArray> catalog;
    bool hasHeader = false;
    int translated = 0;
    for (const Entry &e : std::as_const(entries)) {
        if (e.strings.isEmpty()) {
            continue;
        }
        const bool header = e.id.isEmpty() && !e.hasContext;
        if (e.fuzzy && !header) {
            continue;
        }
        QList<QByteArray> strings = e.strings.values();
        if (std::any_of(strings.cbegin(), strings.cend(), [](const QByteArray &s) { return s.isEmpty(); })) {
            continue;
        }
        QByteArray key = e.hasContext ? e.context + '\x04' + e.id : e.id;
        if (!e.plural.isNull()) {
            key += '\0' + e.plural;
        }
        catalog.insert(key, strings.join('\0'));
        if (header) {
            hasHeader = true;
        } else {
            ++translated;
        }
    }
    if (translated == 0) {
        return {};
    }
    if (!hasHeader) {
        catalog.insert(QByteArray(), "Content-Type: text/plain; charset=UTF-8\nPlural-Forms: nplurals=2; plural=(n != 1);\n");
    }

    // The .mo layout: a header, a table of originals and one of translations (length, offset), then the
    // strings, each ending in a NUL; sorted by original, as gettext looks them up by bisection
    const quint32 count = catalog.size();
    const quint32 originalsAt = 28;
    const quint32 translationsAt = originalsAt + 8 * count;
    quint32 stringsAt = translationsAt + 8 * count;
    QByteArray tables;
    QByteArray originals;
    QByteArray translations;
    QByteArray strings;
    const auto put = [](QByteArray &to, quint32 value) {
        to.append(char(value & 0xff)).append(char((value >> 8) & 0xff)).append(char((value >> 16) & 0xff)).append(char((value >> 24) & 0xff));
    };
    for (auto it = catalog.cbegin(); it != catalog.cend(); ++it) {
        put(originals, it.key().size());
        put(originals, stringsAt + strings.size());
        strings.append(it.key()).append('\0');
    }
    for (auto it = catalog.cbegin(); it != catalog.cend(); ++it) {
        put(translations, it.value().size());
        put(translations, stringsAt + strings.size());
        strings.append(it.value()).append('\0');
    }
    QByteArray mo;
    put(mo, 0x950412de);
    put(mo, 0);
    put(mo, count);
    put(mo, originalsAt);
    put(mo, translationsAt);
    put(mo, 0); // no hash table
    put(mo, stringsAt);
    return mo + originals + translations + strings;
}

Translations::Translations(const QByteArray &domain, QObject *parent)
    : QObject(parent)
    , m_domain(domain)
    , m_appName(QString::fromLatin1(domain))
{
}

void Translations::setup(const QByteArray &domain)
{
    if (s_instance) {
        return;
    }
    s_instance = new Translations(domain, QCoreApplication::instance());
    Translations *self = s_instance;

    // Dropped-in translations, everyone's first so one person's own replace them
    QStringList folders = QStandardPaths::locateAll(QStandardPaths::GenericDataLocation, self->m_appName + u"/translations"_s, QStandardPaths::LocateDirectory);
    std::reverse(folders.begin(), folders.end());
    QMap<QString, QFileInfo> files;
    for (const QString &folder : std::as_const(folders)) {
        const QFileInfoList found = QDir(folder).entryInfoList({u"*.po"_s, u"*.mo"_s}, QDir::Files | QDir::Readable, QDir::Name);
        for (const QFileInfo &file : found) {
            const QString code = file.completeBaseName();
            if (languageCode.match(code).hasMatch()) {
                files.insert(code, file);
            }
        }
    }

    const QString cache = QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + u'/' + self->m_appName + u"/locale"_s;
    for (auto it = files.cbegin(); it != files.cend(); ++it) {
        const QString target = cache + u'/' + it.key() + u"/LC_MESSAGES/"_s + QString::fromLatin1(domain) + u".mo"_s;
        const QFileInfo targetInfo(target);
        if (!targetInfo.exists() || targetInfo.lastModified() < it.value().lastModified() || targetInfo.size() == 0) {
            QFile source(it.value().filePath());
            if (!source.open(QIODevice::ReadOnly)) {
                continue;
            }
            const QByteArray data = source.readAll();
            const QByteArray mo = it.value().suffix() == "po"_L1 ? compile(data) : data;
            if (mo.isEmpty()) {
                continue;
            }
            QDir().mkpath(QFileInfo(target).path());
            QSaveFile out(target);
            if (!out.open(QIODevice::WriteOnly) || out.write(mo) != mo.size() || !out.commit()) {
                continue;
            }
        }
        self->m_codes << it.key();
    }
    // Translations dropped in before but taken away again are taken out of the cache too
    const QStringList cached = QDir(cache).entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QString &code : cached) {
        if (!files.contains(code)) {
            QFile::remove(cache + u'/' + code + u"/LC_MESSAGES/"_s + QString::fromLatin1(domain) + u".mo"_s);
        }
    }
    KLocalizedString::addDomainLocaleDir(domain, cache);

    // Installed translations too
    const QSet<QString> installed = KLocalizedString::availableDomainTranslations(domain);
    for (const QString &code : installed) {
        if (!self->m_codes.contains(code) && code != "en_US"_L1) {
            self->m_codes << code;
        }
    }
    if (!self->m_codes.contains(u"en"_s)) {
        self->m_codes << u"en"_s;
    }

    const QSettings settings(self->settingsPath(), QSettings::IniFormat);
    self->m_language = settings.value(u"Language"_s).toString();
    if (!self->m_language.isEmpty() && !self->m_codes.contains(self->m_language)) {
        self->m_language.clear();
    }
    self->m_startLanguage = self->m_language;
    if (!self->m_language.isEmpty()) {
        KLocalizedString::setLanguages({self->m_language});
    }
}

Translations *Translations::create(QQmlEngine *qmlEngine, QJSEngine *jsEngine)
{
    Q_UNUSED(qmlEngine)
    Q_UNUSED(jsEngine)
    if (!s_instance) {
        setup(KLocalizedString::applicationDomain());
    }
    QJSEngine::setObjectOwnership(s_instance, QJSEngine::CppOwnership);
    return s_instance;
}

QString Translations::settingsPath() const
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + u'/' + m_appName + u"-language.conf"_s;
}

QVariantList Translations::languages() const
{
    QList<std::pair<QString, QString>> list;
    for (const QString &code : m_codes) {
        list.append({code, languageName(code)});
    }
    QCollator collator;
    std::sort(list.begin(), list.end(), [&collator](const auto &a, const auto &b) {
        if ((a.first == "en"_L1) != (b.first == "en"_L1)) {
            return a.first == "en"_L1;
        }
        return collator.compare(a.second, b.second) < 0;
    });
    QVariantList result;
    for (const auto &[code, name] : list) {
        result.append(QVariantMap{{u"code"_s, code}, {u"name"_s, name}});
    }
    return result;
}

QString Translations::language() const
{
    return m_language;
}

void Translations::setLanguage(const QString &language)
{
    if (m_language == language || (!language.isEmpty() && !m_codes.contains(language))) {
        return;
    }
    m_language = language;
    QSettings settings(settingsPath(), QSettings::IniFormat);
    if (language.isEmpty()) {
        settings.remove(u"Language"_s);
    } else {
        settings.setValue(u"Language"_s, language);
    }
    Q_EMIT languageChanged();
}

bool Translations::restartNeeded() const
{
    return m_language != m_startLanguage;
}

QString Translations::folder() const
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + u'/' + m_appName + u"/translations"_s;
}

void Translations::restart()
{
    QStringList arguments = QCoreApplication::arguments();
    const QString program = QCoreApplication::applicationFilePath();
    arguments.removeFirst();
    // Its windows close first, so a single-instance app's new copy doesn't find the old one
    connect(qApp, &QCoreApplication::aboutToQuit, qApp, [program, arguments] {
        QProcess::startDetached(program, arguments);
    });
    QCoreApplication::quit();
}
