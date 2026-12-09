// Copyright (C) 2026 Jonas Karlsson
// SPDX-License-Identifier: GPL-3.0-or-later

#include <QtQuickTest/quicktest.h>
#include <QQmlEngine>
#include <QCoreApplication>
#include <QQuickStyle>

#include "MockObsServerQml.h"
#include "PasswordStore.h"

// Swaps the keychain for one in memory, so the tests never touch the real one,
// and lets them make it unavailable.
class KeychainControl : public QObject
{
    Q_OBJECT

public:
    using QObject::QObject;

    Q_INVOKABLE void setAvailable(bool available)
    {
        PasswordStore::setKeychainForTesting(available);
    }
};

class Setup : public QObject
{
    Q_OBJECT

public slots:
    // The app's style; platform defaults (e.g. Windows' native style) ignore the
    // customised controls.
    void applicationAvailable() { QQuickStyle::setStyle(QStringLiteral("Material")); }

    void qmlEngineAvailable(QQmlEngine *)
    {
        qmlRegisterType<MockObsServerQml>("ObsPuppeteerTest", 1, 0, "MockObsServerQml");

        // Each test file gets a fresh, available, empty one.
        PasswordStore::setKeychainForTesting(true);
        static KeychainControl *keychain = [] {
            auto *control = new KeychainControl(QCoreApplication::instance());
            qmlRegisterSingletonInstance("ObsPuppeteerTest", 1, 0, "Keychain", control);
            return control;
        }();
        Q_UNUSED(keychain)

        // Settings needs these to find its file. XDG_CONFIG_HOME points at the build
        // directory, so tests never touch the real config.
        QCoreApplication::setOrganizationName(QStringLiteral("obs-puppeteer"));
        QCoreApplication::setApplicationName(QStringLiteral("obs-puppeteer-tests"));
    }
};

QUICK_TEST_MAIN_WITH_SETUP(obs_puppeteer_qml_tests, Setup)

#include "main.moc"
