// Copyright (C) 2026 Jonas Karlsson
// SPDX-License-Identifier: GPL-3.0-or-later

#include "KeyringChoice.h"

#include <QTest>

using KeyringChoice::Keyring;
using KeyringChoice::Session;

Q_DECLARE_METATYPE(KeyringChoice::Session)
Q_DECLARE_METATYPE(KeyringChoice::Keyring)

namespace {

const QString secrets = QStringLiteral("org.freedesktop.secrets");
const QString kwalletd6 = QStringLiteral("org.kde.kwalletd6");
const QString kwalletd5 = QStringLiteral("org.kde.kwalletd5");

// A session with these names running and startable, and the rest as given.
Session session(QStringList running, QStringList startable = {})
{
    Session s;
    s.running = std::move(running);
    s.startable = std::move(startable);
    return s;
}

Session withProgram(Session s, const QString &program)
{
    s.secretServiceProgram = program;
    return s;
}

Session withWallet(Session s, bool enabled = true)
{
    s.kwalletHasWallet = true;
    s.kwalletEnabled = enabled;
    return s;
}

Session onKde(Session s)
{
    s.kdeDesktop = true;
    return s;
}

// libsecret missing, or not loading next to an older GLib (an AppImage's).
Session withoutLibsecret(Session s)
{
    s.libsecretLoads = false;
    return s;
}

Session overridden(Session s, QByteArray backend)
{
    s.backendOverride = std::move(backend);
    return s;
}

} // namespace

// Which keyring is picked for sessions as they're found in the wild. The names
// are what the form shows behind the (i): "Stored in %1".
class KeyringChoiceTest : public QObject
{
    Q_OBJECT

private slots:
    void choose_data()
    {
        QTest::addColumn<Session>("session");
        QTest::addColumn<Keyring>("keyring");
        QTest::addColumn<QString>("name");

        const QString none;

        QTest::newRow("no keyring at all") << session({}) << Keyring::None << none;

        // GNOME and most other desktops.
        QTest::newRow("GNOME Keyring running")
                << withProgram(session({ secrets }), "gnome-keyring-daemon")
                << Keyring::SecretService << "GNOME Keyring";
        QTest::newRow("GNOME Keyring startable")
                << withProgram(session({}, { secrets }), "gnome-keyring-daemon")
                << Keyring::SecretService << "GNOME Keyring";
        QTest::newRow("KeePassXC") << withProgram(session({ secrets }), "keepassxc")
                                   << Keyring::SecretService << "KeePassXC";
        QTest::newRow("oo7") << withProgram(session({ secrets }), "oo7-daemon")
                             << Keyring::SecretService << "oo7";
        QTest::newRow("pass") << withProgram(session({ secrets }), "pass-secret-service")
                              << Keyring::SecretService << "pass";
        QTest::newRow("some other Secret Service")
                << withProgram(session({ secrets }), "my-own-vault") << Keyring::SecretService
                << "system keyring";
        QTest::newRow("Secret Service, program unknown")
                << session({ secrets }) << Keyring::SecretService << "system keyring";

        // KWallet installed as a dependency, never set up: it would pop up its
        // "create a new wallet" dialog on the first save.
        QTest::newRow("KWallet startable, no wallet")
                << session({}, { kwalletd6 }) << Keyring::None << none;
        QTest::newRow("KWallet running, no wallet")
                << session({ kwalletd6 }) << Keyring::None << none;
        QTest::newRow("KWallet's Secret Service running, no wallet")
                << withProgram(session({ secrets, kwalletd6 }), "ksecretd") << Keyring::None
                << none;
        QTest::newRow("old KWallet's Secret Service running, no wallet")
                << withProgram(session({ secrets, kwalletd5 }), "kwalletd5") << Keyring::None
                << none;

        // KWallet with a wallet.
        QTest::newRow("KWallet 6 startable, with a wallet")
                << withWallet(session({}, { kwalletd6 })) << Keyring::KWallet6 << "KWallet";
        QTest::newRow("KWallet 5 only, with a wallet")
                << withWallet(session({ kwalletd5 })) << Keyring::KWallet5 << "KWallet";
        QTest::newRow("KWallet 6 and 5 names, with a wallet")
                << withWallet(session({ kwalletd6, kwalletd5 })) << Keyring::KWallet6
                << "KWallet";
        QTest::newRow("KWallet switched off")
                << withWallet(session({ kwalletd6 }), false) << Keyring::None << none;
        QTest::newRow("KWallet's Secret Service, switched off")
                << withWallet(withProgram(session({ secrets, kwalletd6 }), "ksecretd"), false)
                << Keyring::None << none;

        // Outside Plasma the Secret Service comes first, as in QtKeychain; on
        // Plasma, KWallet.
        QTest::newRow("KWallet's Secret Service with a wallet, not on Plasma")
                << withWallet(withProgram(session({ secrets, kwalletd6 }), "ksecretd"))
                << Keyring::SecretService << "KWallet";
        QTest::newRow("KWallet's Secret Service with a wallet, on Plasma")
                << onKde(withWallet(withProgram(session({ secrets, kwalletd6 }), "ksecretd")))
                << Keyring::KWallet6 << "KWallet";
        QTest::newRow("GNOME Keyring and a KWallet wallet, not on Plasma")
                << withWallet(withProgram(session({ secrets, kwalletd6 }), "gnome-keyring-daemon"))
                << Keyring::SecretService << "GNOME Keyring";
        QTest::newRow("GNOME Keyring and a KWallet wallet, on Plasma")
                << onKde(withWallet(
                           withProgram(session({ secrets, kwalletd6 }), "gnome-keyring-daemon")))
                << Keyring::KWallet6 << "KWallet";
        QTest::newRow("GNOME Keyring on Plasma, KWallet never set up")
                << onKde(withProgram(session({ secrets }, { kwalletd6 }), "gnome-keyring-daemon"))
                << Keyring::SecretService << "GNOME Keyring";

        // Without libsecret the Secret Service can't be reached, but KWallet's
        // own API still can.
        QTest::newRow("GNOME Keyring, no libsecret")
                << withoutLibsecret(withProgram(session({ secrets }), "gnome-keyring-daemon"))
                << Keyring::None << none;
        QTest::newRow("KWallet's Secret Service with a wallet, no libsecret")
                << withoutLibsecret(
                           withWallet(withProgram(session({ secrets, kwalletd6 }), "ksecretd")))
                << Keyring::KWallet6 << "KWallet";
        QTest::newRow("GNOME Keyring and a KWallet wallet, no libsecret")
                << withoutLibsecret(withWallet(
                           withProgram(session({ secrets, kwalletd6 }), "gnome-keyring-daemon")))
                << Keyring::KWallet6 << "KWallet";
        QTest::newRow("override libsecret, no libsecret")
                << withoutLibsecret(
                           overridden(withProgram(session({ secrets }), "keepassxc"), "libsecret"))
                << Keyring::None << none;

        // QTKEYCHAIN_BACKEND set by the user wins.
        QTest::newRow("override libsecret")
                << overridden(withProgram(session({ secrets }), "keepassxc"), "libsecret")
                << Keyring::SecretService << "KeePassXC";
        QTest::newRow("override kwallet6, no wallet")
                << overridden(session({}), "kwallet6") << Keyring::KWallet6 << "KWallet";
        QTest::newRow("override kwallet5")
                << overridden(withWallet(session({ kwalletd6 })), "kwallet5")
                << Keyring::KWallet5 << "KWallet";
        QTest::newRow("override nonsense")
                << overridden(withProgram(session({ secrets }), "gnome-keyring-daemon"), "foo")
                << Keyring::SecretService << "GNOME Keyring";
    }

    void choose()
    {
        QFETCH(Session, session);
        QFETCH(Keyring, keyring);
        QFETCH(QString, name);

        const KeyringChoice::Choice choice = KeyringChoice::choose(session);
        QCOMPARE(choice.keyring, keyring);
        QCOMPARE(choice.name, name);
    }

    void backendFor()
    {
        QCOMPARE(KeyringChoice::backendFor(Keyring::None), QByteArray());
        QCOMPARE(KeyringChoice::backendFor(Keyring::SecretService), QByteArray("libsecret"));
        QCOMPARE(KeyringChoice::backendFor(Keyring::KWallet6), QByteArray("kwallet6"));
        QCOMPARE(KeyringChoice::backendFor(Keyring::KWallet5), QByteArray("kwallet5"));
    }

    // /proc/<pid>/comm is cut to 15 characters.
    void secretServiceName_cutShort()
    {
        QCOMPARE(KeyringChoice::secretServiceName("gnome-keyring-d"), QString("GNOME Keyring"));
    }
};

QTEST_GUILESS_MAIN(KeyringChoiceTest)
#include "tst_KeyringChoice.moc"
