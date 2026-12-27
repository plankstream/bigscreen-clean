// SPDX-FileCopyrightText: 2026 BigScreen-Clean contributors
// SPDX-License-Identifier: GPL-2.0-or-later

// KDE's wallet with no password. Its service opens such a wallet without asking, so a TV that starts
// without a sign-in never stops for a password box. No program sets a wallet's password without asking for
// it on the screen, so the new wallet is made the way the login screen opens one: the wallet service is
// started with the key for the password, here an empty one, and makes the wallet with it.

#include "system.h"

#include <KConfig>
#include <KConfigGroup>
#include <KLocalizedString>

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QMessageAuthenticationCode>
#include <QProcessEnvironment>
#include <QRandomGenerator>
#include <QStandardPaths>
#include <QThread>

#include <csignal>
#include <fcntl.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <unistd.h>

using namespace Qt::StringLiterals;

namespace
{
// The wallet everything uses, unless set otherwise
const QString walletName = u"kdewallet"_s;
const QString appId = u"BigScreen-Clean"_s;
const QString walletService = u"org.kde.kwalletd6"_s;
const QString walletPath = u"/modules/kwalletd6"_s;
const QString walletInterface = u"org.kde.KWallet"_s;
// The service that keeps the wallets, and the one older programs talk to, which passes their requests on
const QStringList walletProcesses = {u"org.kde.ksecretd"_s, walletService};

// As the wallet service has them for the key
constexpr int keySize = 56;
constexpr int saltSize = 56;
constexpr int iterations = 50000;

QString walletFolder()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + u"/kwalletd"_s;
}

QString walletFile(const QString &folder, const QString &suffix)
{
    return folder + u'/' + walletName + suffix;
}

// The wallet's own files; the attributes others look items up by stay with whichever wallet is in place
const QStringList walletSuffixes = {u".kwl"_s, u".salt"_s};

QDBusMessage callWallet(const QString &method, const QVariantList &arguments, int timeout = 10000)
{
    QDBusMessage message = QDBusMessage::createMethodCall(walletService, walletPath, walletInterface, method);
    message.setArguments(arguments);
    return QDBusConnection::sessionBus().call(message, QDBus::Block, timeout);
}

QVariant walletAnswer(const QDBusMessage &reply)
{
    return reply.type() == QDBusMessage::ReplyMessage && !reply.arguments().isEmpty() ? reply.arguments().constFirst() : QVariant();
}

// PBKDF2 with HMAC-SHA512, one block, as the key is shorter than the hash
QByteArray deriveKey(const QByteArray &password, const QByteArray &salt)
{
    QMessageAuthenticationCode mac(QCryptographicHash::Sha512, password);
    mac.addData(salt);
    mac.addData(QByteArrayView("\0\0\0\1", 4));
    QByteArray block = mac.result();
    QByteArray key = block;
    for (int i = 1; i < iterations; ++i) {
        mac.reset();
        mac.addData(block);
        block = mac.result();
        for (int j = 0; j < key.size(); ++j) {
            key[j] = char(key[j] ^ block[j]);
        }
    }
    return key.left(keySize);
}

bool registered(const QString &name)
{
    return QDBusConnection::sessionBus().interface()->isServiceRegistered(name);
}

// Asks the wallet services to quit and waits until they have; they start again when next asked for
void stopWalletServices()
{
    for (const QString &name : walletProcesses) {
        if (!registered(name)) {
            continue;
        }
        QDBusMessage message = QDBusMessage::createMethodCall(name, u"/MainApplication"_s, u"org.qtproject.Qt.QCoreApplication"_s, u"quit"_s);
        QDBusConnection::sessionBus().call(message, QDBus::Block, 3000);
        QElapsedTimer timer;
        timer.start();
        while (registered(name) && timer.elapsed() < 5000) {
            QThread::msleep(100);
        }
    }
}

QString walletProgram()
{
    QString program = QStandardPaths::findExecutable(u"ksecretd"_s);
    for (const QString &candidate : {u"/usr/libexec/ksecretd"_s, u"/usr/lib/ksecretd"_s}) {
        if (program.isEmpty() && QFileInfo(candidate).isExecutable()) {
            program = candidate;
        }
    }
    return program;
}

// Starts the wallet service as the login screen does, handing it the key for an empty password, so it makes
// the wallet with it, then stops it again. False if no wallet was made
bool makeEmptyWallet(QString *error)
{
    const QString program = walletProgram();
    if (program.isEmpty()) {
        *error = i18n("KDE's wallet service isn't installed.");
        return false;
    }
    const QString folder = walletFolder();
    QDir().mkpath(folder);

    QByteArray salt(saltSize, Qt::Uninitialized);
    QRandomGenerator::system()->generate(salt.begin(), salt.end());
    QFile saltFile(walletFile(folder, u".salt"_s));
    if (!saltFile.open(QIODevice::WriteOnly | QIODevice::Truncate) || saltFile.write(salt) != salt.size()) {
        *error = i18n("The wallet's folder can't be written to.");
        return false;
    }
    saltFile.setPermissions(QFile::ReadOwner | QFile::WriteOwner);
    saltFile.close();
    const QByteArray key = deriveKey(QByteArray(), salt);

    // The key comes through a pipe, then the service waits for the session's settings on a socket; it
    // has them already, so the socket is only connected to and closed
    int keyPipe[2];
    if (pipe(keyPipe) != 0) {
        *error = i18n("The wallet service couldn't be started.");
        return false;
    }
    const QString runtime = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
    const QByteArray socketPath = QFile::encodeName(runtime + u"/bigscreen-clean-wallet-"_s + QString::number(getpid()));
    sockaddr_un address{};
    address.sun_family = AF_UNIX;
    const int listener = socket(AF_UNIX, SOCK_STREAM, 0);
    if (listener < 0 || socketPath.size() >= int(sizeof(address.sun_path))) {
        close(keyPipe[0]);
        close(keyPipe[1]);
        if (listener >= 0) {
            close(listener);
        }
        *error = i18n("The wallet service couldn't be started.");
        return false;
    }
    memcpy(address.sun_path, socketPath.constData(), socketPath.size());
    unlink(socketPath.constData());
    if (bind(listener, reinterpret_cast<sockaddr *>(&address), sizeof(address)) != 0 || listen(listener, 1) != 0) {
        close(keyPipe[0]);
        close(keyPipe[1]);
        close(listener);
        *error = i18n("The wallet service couldn't be started.");
        return false;
    }
    const bool keySent = write(keyPipe[1], key.constData(), key.size()) == key.size();
    close(keyPipe[1]);

    // Everything for the new process is made before it starts
    const QByteArray programPath = QFile::encodeName(program);
    QList<QByteArray> arguments = {programPath, "--pam-login", QByteArray::number(keyPipe[0]), QByteArray::number(listener)};
    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    environment.insert(u"PAM_KWALLET5_LOGIN"_s, u"1"_s);
    // It only makes the wallet, so it shows nothing
    environment.insert(u"QT_QPA_PLATFORM"_s, u"offscreen"_s);
    QList<QByteArray> environmentLines;
    for (const QString &line : environment.toStringList()) {
        environmentLines.append(line.toLocal8Bit());
    }
    std::vector<char *> argv;
    for (QByteArray &argument : arguments) {
        argv.push_back(argument.data());
    }
    argv.push_back(nullptr);
    std::vector<char *> envp;
    for (QByteArray &line : environmentLines) {
        envp.push_back(line.data());
    }
    envp.push_back(nullptr);

    pid_t pid = keySent ? fork() : -1;
    if (pid == 0) {
        execve(argv[0], argv.data(), envp.data());
        _exit(127);
    }
    close(keyPipe[0]);
    if (pid > 0) {
        const int client = socket(AF_UNIX, SOCK_STREAM, 0);
        if (client >= 0) {
            ::connect(client, reinterpret_cast<sockaddr *>(&address), sizeof(address));
            close(client);
        }
    }
    close(listener);
    unlink(socketPath.constData());
    if (pid < 0) {
        *error = i18n("The wallet service couldn't be started.");
        return false;
    }

    // The service writes the wallet as soon as it has the key
    const QString file = walletFile(folder, u".kwl"_s);
    QElapsedTimer timer;
    timer.start();
    bool exited = false;
    while (timer.elapsed() < 15000 && !(QFileInfo(file).exists() && QFileInfo(file).size() >= 60)) {
        if (waitpid(pid, nullptr, WNOHANG) == pid) {
            exited = true;
            break;
        }
        QThread::msleep(100);
    }
    const bool made = QFileInfo(file).exists() && QFileInfo(file).size() >= 60;
    if (!exited) {
        kill(pid, SIGTERM);
        timer.restart();
        while (waitpid(pid, nullptr, WNOHANG) != pid) {
            if (timer.elapsed() > 5000) {
                kill(pid, SIGKILL);
                waitpid(pid, nullptr, 0);
                break;
            }
            QThread::msleep(50);
        }
    }
    if (!made) {
        *error = i18n("The wallet service didn't make the new wallet.");
    }
    return made;
}

// Moves the wallet's own files from one folder to the other; false if one couldn't be moved
bool moveWallet(const QString &from, const QString &to)
{
    bool ok = true;
    for (const QString &suffix : walletSuffixes) {
        const QString source = walletFile(from, suffix);
        if (!QFile::exists(source)) {
            continue;
        }
        const QString target = walletFile(to, suffix);
        QFile::remove(target);
        ok = QFile::rename(source, target) && ok;
    }
    return ok;
}

struct WalletEntry {
    QString folder;
    QString key;
    QByteArray value;
    int type;
};
}

QVariantMap System::walletState() const
{
    KConfig config(u"kwalletrc"_s, KConfig::NoGlobals);
    const bool enabled = config.group(u"Wallet"_s).readEntry("Enabled", true) && !walletProgram().isEmpty();
    const bool exists = QFile::exists(walletFile(walletFolder(), u".kwl"_s));
    bool unlocked = false;
    if (enabled && exists) {
        unlocked = walletAnswer(callWallet(u"isOpen"_s, {walletName}, 3000)).toBool();
    }
    return {{u"enabled"_s, enabled}, {u"exists"_s, exists}, {u"unlocked"_s, unlocked}};
}

void System::unlockWallet()
{
    QDBusMessage message = QDBusMessage::createMethodCall(walletService, walletPath, walletInterface, u"openAsync"_s);
    message.setArguments({walletName, qlonglong(0), appId, true});
    QDBusConnection::sessionBus().asyncCall(message);
}

QVariantMap System::makeOpenWallet()
{
    QVariantMap result{{u"ok"_s, false}, {u"error"_s, QString()}, {u"backup"_s, QString()}, {u"copied"_s, 0}};
    const QString folder = walletFolder();

    // What's in the wallet now, when it's open, to copy over
    QList<WalletEntry> entries;
    bool readable = false;
    if (QFile::exists(walletFile(folder, u".kwl"_s)) && walletAnswer(callWallet(u"isOpen"_s, {walletName}, 3000)).toBool()) {
        const int handle = walletAnswer(callWallet(u"open"_s, {walletName, qlonglong(0), appId})).toInt();
        if (handle >= 0) {
            readable = true;
            const QStringList folders = walletAnswer(callWallet(u"folderList"_s, {handle, appId})).toStringList();
            for (const QString &name : folders) {
                const QStringList keys = walletAnswer(callWallet(u"entryList"_s, {handle, name, appId})).toStringList();
                for (const QString &key : keys) {
                    const QVariant value = walletAnswer(callWallet(u"readEntry"_s, {handle, name, key, appId}));
                    const QVariant type = walletAnswer(callWallet(u"entryType"_s, {handle, name, key, appId}));
                    if (!value.isValid() || !type.isValid()) {
                        readable = false;
                        continue;
                    }
                    entries.append({name, key, value.toByteArray(), type.toInt()});
                }
            }
            callWallet(u"close"_s, {handle, false, appId});
        }
        if (!readable) {
            result[u"error"_s] = i18n("The passwords in the wallet couldn't all be read, so it wasn't changed.");
            return result;
        }
    }

    // The old wallet moves aside, kept as it is
    const QString backup = folder + u"/bigscreen-clean-"_s + QDateTime::currentDateTime().toString(u"yyyyMMdd-HHmmss"_s);
    if (!QDir().mkpath(backup)) {
        result[u"error"_s] = i18n("The wallet's folder can't be written to.");
        return result;
    }
    stopWalletServices();
    if (!moveWallet(folder, backup)) {
        moveWallet(backup, folder);
        QDir(backup).removeRecursively();
        result[u"error"_s] = i18n("The old wallet couldn't be moved aside, so it wasn't changed.");
        return result;
    }

    QString error;
    if (!makeEmptyWallet(&error)) {
        // Back as it was
        stopWalletServices();
        for (const QString &suffix : walletSuffixes) {
            QFile::remove(walletFile(folder, suffix));
        }
        moveWallet(backup, folder);
        QDir(backup).removeRecursively();
        result[u"error"_s] = error;
        return result;
    }

    // It opens without asking now; anything else would mean a password box, so it's only waited for briefly
    const int handle = walletAnswer(callWallet(u"open"_s, {walletName, qlonglong(0), appId}, 20000)).toInt();
    int copied = 0;
    if (handle >= 0) {
        for (const WalletEntry &entry : std::as_const(entries)) {
            if (!walletAnswer(callWallet(u"hasFolder"_s, {handle, entry.folder, appId})).toBool()) {
                callWallet(u"createFolder"_s, {handle, entry.folder, appId});
            }
            if (walletAnswer(callWallet(u"writeEntry"_s, {handle, entry.folder, entry.key, entry.value, entry.type, appId})).toInt() == 0) {
                copied++;
            }
        }
        callWallet(u"sync"_s, {handle, appId});
        callWallet(u"close"_s, {handle, false, appId});
    }
    result[u"ok"_s] = handle >= 0;
    result[u"backup"_s] = backup;
    result[u"copied"_s] = copied;
    if (handle < 0) {
        result[u"error"_s] = i18n("The new wallet didn't open by itself.");
    } else if (copied < entries.size()) {
        result[u"error"_s] = i18np("%1 password couldn't be copied to the new wallet; the old one is kept.",
                                   "%1 passwords couldn't be copied to the new wallet; the old one is kept.", entries.size() - copied);
    }
    return result;
}

bool System::restoreWallet(const QString &backup)
{
    const QString folder = walletFolder();
    // Only a folder made by makeOpenWallet()
    if (QFileInfo(backup).absolutePath() != folder || !QFileInfo(backup).fileName().startsWith(u"bigscreen-clean-"_s) || !QFileInfo(backup).isDir()) {
        return false;
    }
    stopWalletServices();
    // The wallet made with no password is kept in the folder too
    const QString made = backup + u"/no-password"_s;
    QDir().mkpath(made);
    moveWallet(folder, made);
    return moveWallet(backup, folder);
}
