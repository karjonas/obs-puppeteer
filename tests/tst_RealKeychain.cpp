// Copyright (C) 2026 Jonas Karlsson
// SPDX-License-Identifier: GPL-3.0-or-later

#include "PasswordStore.h"

#include <qtkeychain/keychain.h>

#include <QRandomGenerator>
#include <QSettings>
#include <QSignalSpy>
#include <QTest>

// Saves, reads and removes a password through the real system keychain.
//
// Skipped unless OBS_PUPPETEER_REAL_KEYCHAIN names the keychain expected, as
// the form would show it: "GNOME Keyring", "Credential Manager"... CI
// sets it, with a throwaway keyring on Linux (see .github/workflows/build.yml),
// so a normal test run never writes to yours.
class RealKeychainTest : public QObject
{
    Q_OBJECT

private:
    const QString host = QStringLiteral("keychain-test.invalid");
    const int port = 1024 + QRandomGenerator::global()->bounded(60000);
    QString expected;

    // What's in the keychain for our address, read directly with QtKeychain.
    QKeychain::Error keychainEntry(QString *password = nullptr)
    {
        QKeychain::ReadPasswordJob job(QStringLiteral("obs-puppeteer"));
        job.setAutoDelete(false);
        job.setKey(host + QLatin1Char(':') + QString::number(port));
        QSignalSpy done(&job, &QKeychain::Job::finished);
        job.start();
        if (!done.wait(10000))
            return QKeychain::OtherError;
        if (password)
            *password = job.textData();
        return job.error();
    }

    bool savedAsPlainText()
    {
        QSettings settings;
        return !settings.value(QStringLiteral("passwords/plaintext/%1:%2").arg(host).arg(port))
                        .isNull();
    }

private slots:
    void initTestCase()
    {
        expected = qEnvironmentVariable("OBS_PUPPETEER_REAL_KEYCHAIN");
        if (expected.isEmpty())
            QSKIP("Set OBS_PUPPETEER_REAL_KEYCHAIN to run against the system keychain");
        QCoreApplication::setOrganizationName(QStringLiteral("obs-puppeteer-tests"));
        QCoreApplication::setApplicationName(QStringLiteral("obs-puppeteer-keychain-test"));
    }

    void detectsTheKeychain()
    {
        PasswordStore store;
        QVERIFY(store.secure());
        QCOMPARE(store.keychainName(), expected);
    }

    void savesReadsAndRemoves()
    {
        PasswordStore store;
        QSignalSpy failed(&store, &PasswordStore::failed);
        QSignalSpy loaded(&store, &PasswordStore::loaded);
        const QString password = QStringLiteral("hunter2 ✓ %1").arg(port);

        store.save(host, port, password);
        QTRY_VERIFY_WITH_TIMEOUT(store.has(host, port) || !failed.isEmpty(), 10000);
        QVERIFY2(failed.isEmpty(), qPrintable(failed.value(0).value(0).toString()));

        // In the keychain, and nowhere in the settings.
        QString stored;
        QCOMPARE(keychainEntry(&stored), QKeychain::NoError);
        QCOMPARE(stored, password);
        QVERIFY(!savedAsPlainText());

        store.load(host, port);
        QTRY_COMPARE_WITH_TIMEOUT(loaded.count(), 1, 10000);
        QCOMPARE(loaded.at(0).at(2).toString(), password);

        store.remove(host, port);
        QVERIFY(!store.has(host, port));
        QTRY_COMPARE_WITH_TIMEOUT(keychainEntry(), QKeychain::EntryNotFound, 10000);
        QVERIFY(failed.isEmpty());
    }

    // Removed from the keychain by hand: the address stops being marked saved.
    void forgetsAPasswordRemovedOutside()
    {
        PasswordStore store;
        QSignalSpy failed(&store, &PasswordStore::failed);
        store.save(host, port, QStringLiteral("gone soon"));
        QTRY_VERIFY_WITH_TIMEOUT(store.has(host, port), 10000);

        QKeychain::DeletePasswordJob job(QStringLiteral("obs-puppeteer"));
        job.setAutoDelete(false);
        job.setKey(host + QLatin1Char(':') + QString::number(port));
        QSignalSpy done(&job, &QKeychain::Job::finished);
        job.start();
        QVERIFY(done.wait(10000));

        store.load(host, port);
        QTRY_VERIFY_WITH_TIMEOUT(!store.has(host, port), 10000);
        QVERIFY(failed.isEmpty());
    }
};

QTEST_GUILESS_MAIN(RealKeychainTest)
#include "tst_RealKeychain.moc"
