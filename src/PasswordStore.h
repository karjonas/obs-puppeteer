// Copyright (C) 2026 Jonas Karlsson
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QHash>
#include <QObject>
#include <QQmlEngine>
#include <QString>
#include <QStringList>

#include <optional>

// Remembered passwords, one per "host:port". They go in the system keychain
// (Credential Manager, Keychain, or a Secret Service or KWallet keyring) through
// QtKeychain. Where there is none, as on Linux without a keyring running, they
// are saved in plain text in the settings file instead, and `secure` is false
// so the form can say so.
//
// Which addresses have a password is kept in the settings too, so the keychain
// is only asked about those: users who never tick the box never touch it.
class PasswordStore : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    // Whether passwords go in the system keychain. Checked once, on first use.
    // On Linux that's KeyringChoice's decision.
    Q_PROPERTY(bool secure READ secure NOTIFY secureChanged)
    // Which keychain, for "Stored in %1" behind the (i): "KWallet", "GNOME
    // Keyring", "Credential Manager"... Empty when not secure.
    Q_PROPERTY(QString keychainName READ keychainName NOTIFY secureChanged)
    // The settings file, where they go otherwise. For the warning.
    Q_PROPERTY(QString settingsLocation READ settingsLocation CONSTANT)

public:
    explicit PasswordStore(QObject *parent = nullptr);
    ~PasswordStore() override;

    bool secure() const;
    QString keychainName() const;
    QString settingsLocation() const;

    // Whether a password is saved for this address, without reading it.
    Q_INVOKABLE bool has(const QString &host, int port) const;

    // Asynchronous: answers with loaded() or failed(). An address with nothing
    // saved gets no answer.
    Q_INVOKABLE void load(const QString &host, int port);
    Q_INVOKABLE void save(const QString &host, int port, const QString &password);
    Q_INVOKABLE void remove(const QString &host, int port);
    Q_INVOKABLE void removeAll();

    // For the tests: true or false replaces the keychain with one in memory
    // that is, or isn't, available. std::nullopt goes back to the real one.
    static void setKeychainForTesting(std::optional<bool> available);

signals:
    void loaded(const QString &host, int port, const QString &password);
    void failed(const QString &message);
    void secureChanged();

private:
    static QString keyFor(const QString &host, int port);

    QStringList savedKeys() const;
    void setSaved(const QString &key, bool saved);
    std::optional<QString> plaintext(const QString &key) const;
    void setPlaintext(const QString &key, const std::optional<QString> &password);

    void keychainRead(const QString &host, int port);
    void keychainWrite(const QString &key, const QString &password);
    void keychainDelete(const QString &key);

    static std::optional<bool> s_testKeychainAvailable;
    static QHash<QString, QString> s_testKeychain;
    static PasswordStore *s_instance;
};
