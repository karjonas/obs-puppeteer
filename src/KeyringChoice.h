// Copyright (C) 2026 Jonas Karlsson
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QByteArray>
#include <QString>
#include <QStringList>

// Which keyring passwords go in on Linux, and what to call it, from what can
// be seen of the session. Kept apart from D-Bus so it can be tested with made-up
// sessions; PasswordStore gathers the facts.
//
// Our choice is the one used: it's passed on to QtKeychain as
// QTKEYCHAIN_BACKEND, so the two can't disagree.
namespace KeyringChoice {

enum class Keyring {
    None, // nothing usable: passwords are saved unencrypted
    SecretService, // through libsecret
    KWallet6, // KWallet's own D-Bus API
    KWallet5,
};

struct Session
{
    // Names on the session bus, running and startable on demand.
    QStringList running;
    QStringList startable;

    // The program behind org.freedesktop.secrets: the one running it, or
    // else the one its D-Bus service file starts. Empty if not known.
    QString secretServiceProgram;

    // KWallet: switched on in kwalletrc, and with a wallet created.
    bool kwalletEnabled = true;
    bool kwalletHasWallet = false;

    // The desktop is KDE Plasma, which would rather use KWallet.
    bool kdeDesktop = false;

    // libsecret, which the Secret Service is reached through, can be loaded.
    // QtKeychain loads it when it's needed, so it can be missing, or not load
    // because it needs a newer GLib than the one already loaded.
    bool libsecretLoads = true;

    // QTKEYCHAIN_BACKEND as the user set it, if they did.
    QByteArray backendOverride;
};

struct Choice
{
    Keyring keyring = Keyring::None;
    // For "Stored in %1" behind the (i), e.g. "GNOME Keyring". Empty for None.
    QString name;
};

Choice choose(const Session &session);

// The QTKEYCHAIN_BACKEND value for a keyring; empty for None.
QByteArray backendFor(Keyring keyring);

// A readable name for the program behind the Secret Service.
QString secretServiceName(const QString &program);

// Whether that program is KWallet's own Secret Service, which needs a wallet.
bool isKWalletProgram(const QString &program);

} // namespace KeyringChoice
