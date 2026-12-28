// SPDX-FileCopyrightText: 2026 BigScreen-Clean contributors
// SPDX-License-Identifier: GPL-2.0-or-later

// The privileged half of BigScreen-Clean, started through pkexec. It does only the changes named in
// the distribution profile, and checks every argument against it, so polkit's password prompt can't be
// used to run anything else.
//
// Usage: bigscreen-clean-helper [--dry-run] [--user=NAME] ACTION...
// --user names the user the actions are for, when root starts it without pkexec (as a Cockpit page does);
// through pkexec, the user is always the one who asked.
// Each action is one argument, "verb" or "verb:arg,arg":
//   service-disable:UNIT,...    stop and disable units the profile lists
//   service-enable:UNIT,...     enable and start them again (undo)
//   logind-idle:on|off          let only the desktop act on idle (a logind drop-in), or remove it
//   autologin:SESSION|off       sign the calling user in to SESSION at start-up, or stop doing so
//   packages-preview:PKG,...    print what removing these packages would remove, changing nothing
//   packages-remove:PKG,...     remove them and lock them so updates don't bring them back
//   packages-restore:PKG,...    unlock and install them again (undo)
//   install-tv-apps:ID,...      install apps from the profile's list of TV apps, by their id there
//   uninstall-tv-apps:ID,...    remove apps from that list again (undo)
//   battery-limit:80|off        stop batteries charging at 80% (now, and at each start-up through a udev
//                               rule), or charge them full again (undo)
//   codecs:install              add the media formats the distribution leaves out, with the profile's
//                               command for it, installing its tool first if need be (not undone)
//   keyboard:install            install the profile's on-screen keyboard package (not undone)

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTextStream>

#include <pwd.h>
#include <unistd.h>

using namespace Qt::StringLiterals;

namespace
{
QTextStream out(stdout);
QTextStream err(stderr);
bool dryRun = false;
// While checking the actions first: nothing is printed or changed
bool checking = false;

const QString LOGIND_DROPIN = u"/etc/systemd/logind.conf.d/50-bigscreen-clean.conf"_s;
const QString SDDM_DROPIN = u"/etc/sddm.conf.d/50-bigscreen-clean-autologin.conf"_s;
// Plasma Login Manager, SDDM's successor in Plasma, reads the same settings from its own folder
const QString PLASMALOGIN_DROPIN = u"/etc/plasmalogin.conf.d/50-bigscreen-clean-autologin.conf"_s;
const QString BATTERY_RULE = u"/etc/udev/rules.d/90-bigscreen-clean-battery.rules"_s;
const int BATTERY_LIMIT = 80;

// The charge limit files of the batteries that have one
QStringList batteryLimitFiles()
{
    QStringList files;
    const QDir supplies(u"/sys/class/power_supply"_s);
    for (const QString &name : supplies.entryList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::System)) {
        QFile type(supplies.filePath(name + u"/type"_s));
        const QString limit = supplies.filePath(name + u"/charge_control_end_threshold"_s);
        if (type.open(QIODevice::ReadOnly) && type.readAll().trimmed() == "Battery" && QFile::exists(limit)) {
            files << limit;
        }
    }
    return files;
}

QJsonObject loadProfile()
{
    QString dir = QStringLiteral(PROFILE_DIR);
    // Tests may point at the source tree, but only when not running as root
    if (geteuid() != 0 && qEnvironmentVariableIsSet("BIGSCREEN_CLEAN_PROFILE_DIR")) {
        dir = qEnvironmentVariable("BIGSCREEN_CLEAN_PROFILE_DIR");
    }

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
    // openSUSE's read-only systems (Kalpa, Aeon, MicroOS) change packages through transactional-update
    const bool transactional = ids.contains(u"microos"_s) || ids.contains(u"opensuse-microos"_s);
    for (const QString &id : std::as_const(ids)) {
        QString name = id;
        if (name.startsWith(u"opensuse"_s) || name == u"suse"_s) {
            name = transactional ? u"opensuse-transactional"_s : u"opensuse"_s;
        }
        QFile file(dir + u'/' + name + u".json"_s);
        if (file.open(QIODevice::ReadOnly)) {
            return QJsonDocument::fromJson(file.readAll()).object();
        }
    }
    return {};
}

bool run(const QString &program, const QStringList &args, QString *output = nullptr)
{
    if (checking && !output) {
        return true;
    }
    if (dryRun && !output) {
        out << "would run: " << program << ' ' << args.join(u' ') << Qt::endl;
        return true;
    }
    QProcess process;
    process.setProcessChannelMode(output ? QProcess::SeparateChannels : QProcess::ForwardedChannels);
    process.start(program, args);
    if (!process.waitForFinished(30 * 60 * 1000)) {
        err << program << " didn't finish" << Qt::endl;
        return false;
    }
    if (output) {
        *output = QString::fromUtf8(process.readAllStandardOutput());
    }
    return process.exitStatus() == QProcess::NormalExit && process.exitCode() == 0;
}

bool writeFile(const QString &path, const QString &text)
{
    if (checking) {
        return true;
    }
    if (dryRun) {
        out << "would write " << path << ":\n" << text << Qt::endl;
        return true;
    }
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        err << "can't write " << path << Qt::endl;
        return false;
    }
    file.write(text.toUtf8());
    file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ReadGroup | QFileDevice::ReadOther);
    return true;
}

// A kernel setting under /sys: written as it is, its permissions left alone
bool writeSetting(const QString &path, const QString &value)
{
    if (checking) {
        return true;
    }
    if (dryRun) {
        out << "would set " << path << " to " << value << Qt::endl;
        return true;
    }
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(value.toUtf8()) < 0 || !file.flush()) {
        err << "can't set " << path << ": " << file.errorString() << Qt::endl;
        return false;
    }
    return true;
}

bool removeFile(const QString &path)
{
    if (checking) {
        return true;
    }
    if (dryRun) {
        out << "would remove " << path << Qt::endl;
        return true;
    }
    return !QFile::exists(path) || QFile::remove(path);
}

// Every unit any service entry of the profile names
QStringList allowedUnits(const QJsonObject &profile)
{
    QStringList units;
    const auto services = profile.value(u"services"_s).toArray();
    for (const auto &service : services) {
        const auto list = service.toObject().value(u"units"_s).toArray();
        for (const auto &unit : list) {
            units << unit.toString();
        }
    }
    return units;
}

// Named with --user by root, without pkexec
QString namedUser;

// The user who asked, from pkexec; actions for a user only ever act on that user
QString callingUser()
{
    if (!namedUser.isEmpty()) {
        const passwd *pw = getpwnam(namedUser.toLocal8Bit().constData());
        return pw && pw->pw_uid >= 1000 ? namedUser : QString();
    }
    bool ok = false;
    const uid_t uid = qEnvironmentVariable("PKEXEC_UID").toUInt(&ok);
    const passwd *pw = getpwuid(ok ? uid : getuid());
    return pw && pw->pw_uid >= 1000 ? QString::fromLocal8Bit(pw->pw_name) : QString();
}

// A package may be removed only if it's installed, puts an application in the menu, and isn't protected
bool packageAllowed(const QJsonObject &profile, const QString &package, bool mustBeInstalled)
{
    static const QRegularExpression name(u"^[A-Za-z0-9][A-Za-z0-9+._-]*$"_s);
    if (!name.match(package).hasMatch()) {
        return false;
    }
    const auto protectedList = profile.value(u"protectedPackages"_s).toArray();
    for (const auto &pattern : protectedList) {
        if (QRegularExpression(pattern.toString()).match(package).hasMatch()) {
            err << package << " is protected" << Qt::endl;
            return false;
        }
    }
    if (!mustBeInstalled) {
        return true;
    }
    QString files;
    if (!run(u"rpm"_s, {u"-ql"_s, u"--"_s, package}, &files)) {
        err << package << " isn't installed" << Qt::endl;
        return false;
    }
    const auto lines = files.split(u'\n');
    for (const QString &file : lines) {
        if (file.startsWith(u"/usr/share/applications/"_s) && file.endsWith(u".desktop"_s)) {
            return true;
        }
    }
    err << package << " has no application in the menu" << Qt::endl;
    return false;
}

QStringList packageCommand(const QJsonObject &profile, const QString &key)
{
    QStringList command;
    const auto list = profile.value(u"packageManager"_s).toObject().value(key).toArray();
    for (const auto &part : list) {
        command << part.toString();
    }
    return command;
}

bool runPackageCommand(const QJsonObject &profile, const QString &key, const QStringList &packages, bool preview = false)
{
    QStringList command = packageCommand(profile, key);
    if (command.isEmpty()) {
        err << "the profile has no " << key << " command" << Qt::endl;
        return false;
    }
    const QString program = command.takeFirst();
    command << u"--"_s << packages;
    if (preview) {
        if (checking) {
            return true;
        }
        QProcess process;
        process.setProcessChannelMode(QProcess::ForwardedChannels);
        process.start(program, command);
        process.waitForFinished(10 * 60 * 1000);
        return process.exitCode() == 0;
    }
    return run(program, command);
}

// An app from the profile's list of TV apps to install, or an empty object
QJsonObject tvAppEntry(const QJsonObject &profile, const QString &id)
{
    const auto list = profile.value(u"tvAppInstalls"_s).toArray();
    for (const auto &value : list) {
        const QJsonObject entry = value.toObject();
        if (entry.value(u"id"_s).toString() == id) {
            return entry;
        }
    }
    return {};
}

bool doAction(const QJsonObject &profile, const QString &action)
{
    const QString verb = action.section(u':', 0, 0);
    const QStringList args = action.section(u':', 1).split(u',', Qt::SkipEmptyParts);

    if (verb == u"service-disable"_s || verb == u"service-enable"_s) {
        const QStringList allowed = allowedUnits(profile);
        for (const QString &unit : args) {
            if (!allowed.contains(unit)) {
                err << unit << " isn't a service this tool changes" << Qt::endl;
                return false;
            }
        }
        const bool disable = verb == u"service-disable"_s;
        return run(u"systemctl"_s, QStringList{disable ? u"disable"_s : u"enable"_s, u"--now"_s, u"--"_s} + args);
    }

    if (verb == u"logind-idle"_s && args.size() == 1) {
        if (args.first() == u"on"_s) {
            // Read at the next start; restarting logind would end the running session
            return writeFile(LOGIND_DROPIN,
                             u"# Written by BigScreen-Clean: Plasma decides what happens when the computer is idle\n"
                             "[Login]\nIdleAction=ignore\n"_s);
        }
        if (args.first() == u"off"_s) {
            return removeFile(LOGIND_DROPIN);
        }
        return false;
    }

    if (verb == u"autologin"_s && args.size() == 1) {
        if (args.first() == u"off"_s) {
            return removeFile(SDDM_DROPIN) && removeFile(PLASMALOGIN_DROPIN);
        }
        const QString user = callingUser();
        const QString session = args.first();
        static const QRegularExpression sessionName(u"^[A-Za-z0-9._-]+$"_s);
        if (user.isEmpty() || !sessionName.match(session).hasMatch()
            || !QFile::exists(u"/usr/share/wayland-sessions/"_s + session + u".desktop"_s)) {
            err << "no such user or session" << Qt::endl;
            return false;
        }
        const QString text = u"# Written by BigScreen-Clean: start straight into the TV session\n"
                             "[Autologin]\nUser=%1\nSession=%2\nRelogin=false\n"_s.arg(user, session);
        // For whichever sign-in screen is installed; SDDM when neither can be found
        const bool plasmaLogin = QFile::exists(u"/usr/bin/plasmalogin"_s);
        const bool sddm = QFile::exists(u"/usr/bin/sddm"_s) || !plasmaLogin;
        return (!sddm || writeFile(SDDM_DROPIN, text)) && (!plasmaLogin || writeFile(PLASMALOGIN_DROPIN, text));
    }

    if (verb == u"battery-limit"_s && args.size() == 1) {
        const bool limit = args.first() == QString::number(BATTERY_LIMIT);
        if (!limit && args.first() != u"off"_s) {
            return false;
        }
        const QStringList files = batteryLimitFiles();
        if (files.isEmpty()) {
            err << "no battery here can stop charging at a limit" << Qt::endl;
            return !limit;
        }
        // The firmware or driver may forget the limit at start-up (LG's resets it), so a rule sets it again
        // whenever the battery reports in with another
        if (limit ? !writeFile(BATTERY_RULE,
                               u"# Written by BigScreen-Clean: batteries stop charging at %1 percent, as a TV computer stays plugged in\n"
                               "ACTION==\"add|change\", SUBSYSTEM==\"power_supply\", ATTR{type}==\"Battery\", "
                               "TEST==\"charge_control_end_threshold\", ATTR{charge_control_end_threshold}!=\"%1\", "
                               "ATTR{charge_control_end_threshold}=\"%1\"\n"_s.arg(BATTERY_LIMIT))
                  : !removeFile(BATTERY_RULE)) {
            return false;
        }
        for (const QString &file : files) {
            if (!writeSetting(file, QString::number(limit ? BATTERY_LIMIT : 100))) {
                return false;
            }
        }
        return true;
    }

    if (verb == u"codecs"_s) {
        const QJsonObject codecs = profile.value(u"codecs"_s).toObject();
        QStringList command;
        for (const auto &part : codecs.value(u"command"_s).toArray()) {
            command << part.toString();
        }
        if (args != QStringList{u"install"_s} || command.isEmpty()) {
            return false;
        }
        // A program shipped with this one is named by "@helperdir@/", for the folder this helper is in
        if (command.first().startsWith(u"@helperdir@/"_s)) {
            command.first().replace(0, 11, QCoreApplication::applicationDirPath());
        }
        const QString tool = codecs.value(u"package"_s).toString();
        if (QStandardPaths::findExecutable(command.first()).isEmpty() && (tool.isEmpty() || !runPackageCommand(profile, u"install"_s, {tool}))) {
            err << command.first() << " isn't installed" << Qt::endl;
            return false;
        }
        const QString program = command.takeFirst();
        return run(program, command);
    }

    if (verb == u"keyboard"_s) {
        static const QRegularExpression safeName(u"^[A-Za-z0-9][A-Za-z0-9+._-]*$"_s);
        const QString package = profile.value(u"keyboard"_s).toObject().value(u"package"_s).toString();
        if (args != QStringList{u"install"_s} || !safeName.match(package).hasMatch()) {
            return false;
        }
        return runPackageCommand(profile, u"install"_s, {package});
    }

    if (verb == u"packages-preview"_s || verb == u"packages-remove"_s || verb == u"packages-restore"_s) {
        if (args.isEmpty()) {
            return false;
        }
        const bool restore = verb == u"packages-restore"_s;
        for (const QString &package : args) {
            if (!packageAllowed(profile, package, !restore)) {
                return false;
            }
        }
        if (verb == u"packages-preview"_s) {
            return runPackageCommand(profile, u"previewRemove"_s, args, true);
        }
        if (restore) {
            // A package that was never locked can still be put back
            runPackageCommand(profile, u"unlock"_s, args);
            return runPackageCommand(profile, u"install"_s, args);
        }
        return runPackageCommand(profile, u"remove"_s, args) && runPackageCommand(profile, u"lock"_s, args);
    }

    if (verb == u"install-tv-apps"_s || verb == u"uninstall-tv-apps"_s) {
        if (args.isEmpty()) {
            return false;
        }
        static const QRegularExpression safeName(u"^[A-Za-z0-9][A-Za-z0-9+._-]*$"_s);
        static const QRegularExpression flathubUrl(u"^https://[A-Za-z0-9.-]+/[A-Za-z0-9./_-]+\\.flatpakrepo$"_s);
        const bool install = verb == u"install-tv-apps"_s;
        QStringList packages;
        QList<QJsonObject> flatpaks;
        for (const QString &id : args) {
            const QJsonObject entry = tvAppEntry(profile, id);
            const QString kind = entry.value(u"kind"_s).toString();
            if (kind == u"package"_s && safeName.match(entry.value(u"package"_s).toString()).hasMatch()) {
                packages << entry.value(u"package"_s).toString();
            } else if (kind == u"flatpak"_s && safeName.match(entry.value(u"app"_s).toString()).hasMatch()
                       && safeName.match(entry.value(u"remote"_s).toString()).hasMatch()
                       && flathubUrl.match(entry.value(u"remoteUrl"_s).toString()).hasMatch()) {
                flatpaks << entry;
            } else {
                err << id << " isn't an app this tool installs" << Qt::endl;
                return false;
            }
        }
        if (install) {
            if (!packages.isEmpty() && !runPackageCommand(profile, u"install"_s, packages)) {
                return false;
            }
            if (!flatpaks.isEmpty() && !checking && QStandardPaths::findExecutable(u"flatpak"_s).isEmpty()) {
                const QString flatpakPackage = profile.value(u"flatpakPackage"_s).toString();
                if (!safeName.match(flatpakPackage).hasMatch() || !runPackageCommand(profile, u"install"_s, {flatpakPackage})) {
                    err << "Flatpak couldn't be installed" << Qt::endl;
                    return false;
                }
            }
            // Flatpak takes no "--"; the names checked above can't start with a dash
            for (const QJsonObject &entry : std::as_const(flatpaks)) {
                const QString remote = entry.value(u"remote"_s).toString();
                if (!run(u"flatpak"_s, {u"remote-add"_s, u"--system"_s, u"--if-not-exists"_s, remote, entry.value(u"remoteUrl"_s).toString()})
                    || !run(u"flatpak"_s, {u"install"_s, u"--system"_s, u"--noninteractive"_s, u"-y"_s, remote, entry.value(u"app"_s).toString()})) {
                    return false;
                }
            }
            return true;
        }
        if (!packages.isEmpty() && !runPackageCommand(profile, u"remove"_s, packages)) {
            return false;
        }
        for (const QJsonObject &entry : std::as_const(flatpaks)) {
            if (!run(u"flatpak"_s, {u"uninstall"_s, u"--system"_s, u"--noninteractive"_s, u"-y"_s, entry.value(u"app"_s).toString()})) {
                return false;
            }
        }
        return true;
    }

    err << "unknown action " << action << Qt::endl;
    return false;
}
}

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    QStringList actions = app.arguments().mid(1);
    if (actions.value(0) == u"--dry-run"_s) {
        dryRun = true;
        actions.removeFirst();
    }
    if (actions.value(0).startsWith(u"--user="_s)) {
        // Only root itself may say whose the actions are; through pkexec it's always the caller
        if (getuid() != 0 || qEnvironmentVariableIsSet("PKEXEC_UID")) {
            err << "--user is only for root, without pkexec" << Qt::endl;
            return 2;
        }
        namedUser = actions.takeFirst().mid(7);
    }
    if (actions.isEmpty()) {
        err << "usage: bigscreen-clean-helper [--dry-run] ACTION..." << Qt::endl;
        return 2;
    }
    if (!dryRun && geteuid() != 0) {
        err << "run through pkexec" << Qt::endl;
        return 2;
    }

    const QJsonObject profile = loadProfile();
    if (profile.isEmpty()) {
        err << "no profile for this system" << Qt::endl;
        return 3;
    }

    // Check everything before changing anything, so a bad action leaves the system as it was
    checking = true;
    for (const QString &action : std::as_const(actions)) {
        if (!doAction(profile, action)) {
            return 4;
        }
    }
    checking = false;

    for (const QString &action : std::as_const(actions)) {
        out << "== " << action << Qt::endl;
        if (!doAction(profile, action)) {
            err << "failed: " << action << Qt::endl;
            return 1;
        }
    }
    return 0;
}
