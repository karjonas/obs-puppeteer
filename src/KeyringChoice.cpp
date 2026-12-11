// Copyright (C) 2026 Jonas Karlsson
// SPDX-License-Identifier: GPL-3.0-or-later

#include "KeyringChoice.h"

#include <QCoreApplication>

namespace KeyringChoice {

namespace {

const QString secrets = QStringLiteral("org.freedesktop.secrets");
const QString kwalletd6 = QStringLiteral("org.kde.kwalletd6");
const QString kwalletd5 = QStringLiteral("org.kde.kwalletd5");

QString kwalletName()
{
    return QStringLiteral("KWallet");
}

bool onBus(const Session &session, const QString &name)
{
    return session.running.contains(name) || session.startable.contains(name);
}

// KWallet comes along as a dependency of KDE libraries on many systems that
// never use it, and starts when anything asks for it. With no wallet it pops up
// its "create a new wallet" dialog on the first save, so it only counts with a
// wallet created, and not if it's been switched off.
bool kwalletUsable(const Session &session)
{
    return session.kwalletEnabled && session.kwalletHasWallet;
}

} // namespace

QString secretServiceName(const QString &program)
{
    if (program.startsWith(QLatin1String("gnome-keyring")))
        return QStringLiteral("GNOME Keyring");
    if (isKWalletProgram(program))
        return kwalletName();
    if (program.startsWith(QLatin1String("keepassxc"), Qt::CaseInsensitive))
        return QStringLiteral("KeePassXC");
    if (program.startsWith(QLatin1String("oo7")))
        return QStringLiteral("oo7");
    if (program.startsWith(QLatin1String("pass-secret-service")))
        return QStringLiteral("pass");
    return QCoreApplication::translate("KeyringChoice", "system keyring");
}

bool isKWalletProgram(const QString &program)
{
    return program == QLatin1String("ksecretd") || program.startsWith(QLatin1String("kwalletd"));
}

QByteArray backendFor(Keyring keyring)
{
    switch (keyring) {
    case Keyring::SecretService:
        return "libsecret";
    case Keyring::KWallet6:
        return "kwallet6";
    case Keyring::KWallet5:
        return "kwallet5";
    case Keyring::None:
        break;
    }
    return {};
}

Choice choose(const Session &session)
{
    const bool kwallet = kwalletUsable(session);

    // The user picked one: trust it, and only work out the name. The Secret
    // Service still needs libsecret.
    const QByteArray &override = session.backendOverride;
    if (override == "libsecret" || override == "gnome") {
        if (!session.libsecretLoads)
            return {};
        return { Keyring::SecretService, secretServiceName(session.secretServiceProgram) };
    }
    if (override == "kwallet6")
        return { Keyring::KWallet6, kwalletName() };
    if (override == "kwallet5")
        return { Keyring::KWallet5, kwalletName() };

    // The Secret Service, unless it's KWallet's own and there's no wallet, or
    // libsecret won't load. KWallet's own API below doesn't need libsecret.
    const QString &program = session.secretServiceProgram;
    const bool secretService = session.libsecretLoads && onBus(session, secrets)
            && (!isKWalletProgram(program) || kwallet);

    // KWallet by its own API.
    Keyring kwalletApi = Keyring::None;
    if (kwallet && onBus(session, kwalletd6))
        kwalletApi = Keyring::KWallet6;
    else if (kwallet && onBus(session, kwalletd5))
        kwalletApi = Keyring::KWallet5;

    // Plasma prefers KWallet, as QtKeychain does, so a GNOME Keyring that came
    // along with some program doesn't take over from the wallet in use.
    // Elsewhere the Secret Service comes first.
    if (kwalletApi != Keyring::None && (session.kdeDesktop || !secretService))
        return { kwalletApi, kwalletName() };
    if (secretService)
        return { Keyring::SecretService, secretServiceName(program) };
    return {};
}

} // namespace KeyringChoice
