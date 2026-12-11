// Copyright (C) 2026 Jonas Karlsson
// SPDX-License-Identifier: GPL-3.0-or-later

#include "PasswordStore.h"

#include <qtkeychain/keychain.h>

#include "KeyringChoice.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSettings>
#include <QStandardPaths>
#include <QTimer>

#if defined(Q_OS_UNIX) && !defined(Q_OS_APPLE)
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QLibrary>
#endif

namespace {

const QString keychainService = QStringLiteral("obs-puppeteer");
const QString settingsGroup = QStringLiteral("passwords");
const QString savedKey = QStringLiteral("saved");
const QString plaintextGroup = QStringLiteral("plaintext");

#if defined(Q_OS_UNIX) && !defined(Q_OS_APPLE)
// The program at the other end of a running bus name, as /proc has it.
QString programOf(QDBusConnectionInterface *bus, const QString &name)
{
    const uint pid = bus->servicePid(name).value();
    if (pid == 0)
        return {};
    const QString proc = QStringLiteral("/proc/%1/").arg(pid);
    const QString exe = QFileInfo(proc + QStringLiteral("exe")).symLinkTarget();
    if (!exe.isEmpty())
        return QFileInfo(exe).fileName();
    QFile comm(proc + QStringLiteral("comm"));
    if (comm.open(QIODevice::ReadOnly))
        return QString::fromLocal8Bit(comm.readAll()).trimmed();
    return {};
}

// The program the D-Bus service file for a name would start.
QString programStartedFor(const QString &name)
{
    const QStringList dirs = QStandardPaths::locateAll(QStandardPaths::GenericDataLocation,
                                                       QStringLiteral("dbus-1/services"),
                                                       QStandardPaths::LocateDirectory);
    for (const QString &dir : dirs) {
        const QStringList files = QDir(dir).entryList({ QStringLiteral("*.service") }, QDir::Files);
        for (const QString &file : files) {
            QSettings service(dir + QLatin1Char('/') + file, QSettings::IniFormat);
            service.beginGroup(QStringLiteral("D-BUS Service"));
            if (service.value(QStringLiteral("Name")).toString() != name)
                continue;
            const QString exec = service.value(QStringLiteral("Exec")).toString();
            return QFileInfo(exec.section(QLatin1Char(' '), 0, 0)).fileName();
        }
    }
    return {};
}

// Whether QtKeychain can reach the Secret Service: it was built with libsecret,
// and loads it by this name when first asked, needing these functions. Loading
// fails if it isn't installed, or if it needs a newer GLib than the one already
// loaded, as in an AppImage that brings its own GLib but not libsecret.
bool libsecretLoads()
{
#if defined(QTKEYCHAIN_HAS_LIBSECRET)
    QLibrary libsecret(QStringLiteral("secret-1"), 0);
    if (!libsecret.load())
        return false;
    for (const char *function :
         { "secret_password_lookup", "secret_password_lookup_finish", "secret_password_store",
           "secret_password_store_finish", "secret_password_clear",
           "secret_password_clear_finish", "secret_password_free", "secret_error_get_quark" }) {
        if (!libsecret.resolve(function))
            return false;
    }
    return true;
#else
    return false;
#endif
}

KeyringChoice::Session linuxSession()
{
    KeyringChoice::Session session;
    session.backendOverride = qgetenv("QTKEYCHAIN_BACKEND");
    session.libsecretLoads = libsecretLoads();
    session.kdeDesktop = qEnvironmentVariable("XDG_CURRENT_DESKTOP")
                                 .split(QLatin1Char(':'))
                                 .contains(QLatin1String("KDE"), Qt::CaseInsensitive);

    const QString config = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation);
    QSettings kwalletrc(config + QStringLiteral("/kwalletrc"), QSettings::IniFormat);
    session.kwalletEnabled = kwalletrc.value(QStringLiteral("Wallet/Enabled"), true).toBool();
    const QString data = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    session.kwalletHasWallet = !QDir(data + QStringLiteral("/kwalletd"))
                                        .entryList({ QStringLiteral("*.kwl") }, QDir::Files)
                                        .isEmpty();

    QDBusConnectionInterface *bus = QDBusConnection::sessionBus().interface();
    if (!bus)
        return session;
    session.running = bus->registeredServiceNames().value();
    session.startable = bus->activatableServiceNames().value();

    const QString secrets = QStringLiteral("org.freedesktop.secrets");
    if (session.running.contains(secrets))
        session.secretServiceProgram = programOf(bus, secrets);
    else if (session.startable.contains(secrets))
        session.secretServiceProgram = programStartedFor(secrets);
    return session;
}
#endif

struct Keychain
{
    bool available = false;
    QString name;
};

// Checked once: QtKeychain reads QTKEYCHAIN_BACKEND as each job starts, so
// it's set here before any.
Keychain detectKeychain()
{
#if defined(Q_OS_WIN)
    return { QKeychain::isAvailable(), QStringLiteral("Credential Manager") };
#elif defined(Q_OS_APPLE)
    return { QKeychain::isAvailable(), QStringLiteral("Keychain") };
#elif defined(Q_OS_UNIX)
    // Not QKeychain::isAvailable(): it's true if any of its backends answers,
    // such as KWallet with no wallet, even when the one it would use can't.
    const KeyringChoice::Choice choice = KeyringChoice::choose(linuxSession());
    if (choice.keyring == KeyringChoice::Keyring::None)
        return {};
    if (qEnvironmentVariableIsEmpty("QTKEYCHAIN_BACKEND"))
        qputenv("QTKEYCHAIN_BACKEND", KeyringChoice::backendFor(choice.keyring));
    return { true, choice.name };
#else
    return {};
#endif
}

const Keychain &keychain()
{
    static const Keychain detected = detectKeychain();
    return detected;
}

} // namespace

std::optional<bool> PasswordStore::s_testKeychainAvailable;
QHash<QString, QString> PasswordStore::s_testKeychain;
PasswordStore *PasswordStore::s_instance = nullptr;

PasswordStore::PasswordStore(QObject *parent) : QObject(parent)
{
    s_instance = this;
}

PasswordStore::~PasswordStore()
{
    if (s_instance == this)
        s_instance = nullptr;
}

void PasswordStore::setKeychainForTesting(std::optional<bool> available)
{
    s_testKeychainAvailable = available;
    s_testKeychain.clear();
    if (s_instance)
        emit s_instance->secureChanged();
}

bool PasswordStore::secure() const
{
    if (s_testKeychainAvailable)
        return *s_testKeychainAvailable;

    return keychain().available;
}

QString PasswordStore::keychainName() const
{
    if (s_testKeychainAvailable)
        return *s_testKeychainAvailable ? QStringLiteral("test keychain") : QString();
    return keychain().available ? keychain().name : QString();
}

QString PasswordStore::settingsLocation() const
{
    return QSettings().fileName();
}

QString PasswordStore::keyFor(const QString &host, int port)
{
    return host + QLatin1Char(':') + QString::number(port);
}

bool PasswordStore::has(const QString &host, int port) const
{
    return savedKeys().contains(keyFor(host, port));
}

void PasswordStore::load(const QString &host, int port)
{
    const QString key = keyFor(host, port);
    if (!savedKeys().contains(key))
        return;

    // Saved in plain text, because there was no keychain then or still isn't.
    if (const std::optional<QString> password = plaintext(key)) {
        QTimer::singleShot(0, this, [this, host, port, password = *password] {
            emit loaded(host, port, password);
        });
        return;
    }

    if (secure())
        keychainRead(host, port);
}

void PasswordStore::save(const QString &host, int port, const QString &password)
{
    const QString key = keyFor(host, port);
    if (!secure()) {
        setPlaintext(key, password);
        setSaved(key, true);
        return;
    }

    keychainWrite(key, password);
}

void PasswordStore::remove(const QString &host, int port)
{
    const QString key = keyFor(host, port);
    if (!savedKeys().contains(key))
        return;

    setSaved(key, false);
    setPlaintext(key, std::nullopt);
    if (secure())
        keychainDelete(key);
}

void PasswordStore::removeAll()
{
    const QStringList keys = savedKeys();
    for (const QString &key : keys) {
        setSaved(key, false);
        setPlaintext(key, std::nullopt);
        if (secure())
            keychainDelete(key);
    }
}

QStringList PasswordStore::savedKeys() const
{
    QSettings settings;
    settings.beginGroup(settingsGroup);
    return settings.value(savedKey).toStringList();
}

void PasswordStore::setSaved(const QString &key, bool saved)
{
    QStringList keys = savedKeys();
    keys.removeAll(key);
    if (saved)
        keys.append(key);

    QSettings settings;
    settings.beginGroup(settingsGroup);
    if (keys.isEmpty())
        settings.remove(savedKey);
    else
        settings.setValue(savedKey, keys);
}

std::optional<QString> PasswordStore::plaintext(const QString &key) const
{
    QSettings settings;
    settings.beginGroup(settingsGroup);
    settings.beginGroup(plaintextGroup);
    if (!settings.contains(key))
        return std::nullopt;
    return settings.value(key).toString();
}

void PasswordStore::setPlaintext(const QString &key, const std::optional<QString> &password)
{
    QSettings settings;
    settings.beginGroup(settingsGroup);
    settings.beginGroup(plaintextGroup);
    if (password)
        settings.setValue(key, *password);
    else
        settings.remove(key);
}

void PasswordStore::keychainRead(const QString &host, int port)
{
    const QString key = keyFor(host, port);

    if (s_testKeychainAvailable) {
        QTimer::singleShot(0, this, [this, host, port, key] {
            if (s_testKeychain.contains(key))
                emit loaded(host, port, s_testKeychain.value(key));
            else
                setSaved(key, false);
        });
        return;
    }

    auto *job = new QKeychain::ReadPasswordJob(keychainService, this);
    job->setKey(key);
    connect(job, &QKeychain::Job::finished, this, [this, host, port, key](QKeychain::Job *job) {
        if (job->error() == QKeychain::NoError) {
            emit loaded(host, port, static_cast<QKeychain::ReadPasswordJob *>(job)->textData());
        } else if (job->error() == QKeychain::EntryNotFound) {
            // Removed from the keychain by hand: stop asking for it.
            setSaved(key, false);
        } else {
            emit failed(tr("Couldn't read the saved password: %1").arg(job->errorString()));
        }
    });
    job->start();
}

void PasswordStore::keychainWrite(const QString &key, const QString &password)
{
    // Only marked saved once the keychain has it. Any plain-text copy from
    // before there was a keychain goes then.
    const auto stored = [this, key] {
        setSaved(key, true);
        setPlaintext(key, std::nullopt);
    };

    if (s_testKeychainAvailable) {
        QTimer::singleShot(0, this, [key, password, stored] {
            s_testKeychain.insert(key, password);
            stored();
        });
        return;
    }

    auto *job = new QKeychain::WritePasswordJob(keychainService, this);
    job->setKey(key);
    job->setTextData(password);
    connect(job, &QKeychain::Job::finished, this, [this, stored](QKeychain::Job *job) {
        if (job->error() == QKeychain::NoError)
            stored();
        else
            emit failed(tr("Couldn't save the password: %1").arg(job->errorString()));
    });
    job->start();
}

void PasswordStore::keychainDelete(const QString &key)
{
    if (s_testKeychainAvailable) {
        s_testKeychain.remove(key);
        return;
    }

    auto *job = new QKeychain::DeletePasswordJob(keychainService, this);
    job->setKey(key);
    connect(job, &QKeychain::Job::finished, this, [this](QKeychain::Job *job) {
        if (job->error() != QKeychain::NoError && job->error() != QKeychain::EntryNotFound)
            emit failed(tr("Couldn't remove the saved password: %1").arg(job->errorString()));
    });
    job->start();
}
