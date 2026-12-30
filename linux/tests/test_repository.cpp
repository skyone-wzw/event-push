// SPDX-FileCopyrightText: 2026 skyone-wzw
// SPDX-License-Identifier: AGPL-3.0-only

#include "data/db/MessageRepository.h"
#include "data/db/RetentionCleaner.h"
#include "data/prefs/AppPreferences.h"

#include <QFileDevice>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QtTest>

using namespace EventPush;

class TestRepository : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void crudOrderingSummariesAndDeduplication()
    {
        MessageRepository repo(QStringLiteral(":memory:"));
        QVERIFY(repo.isOpen());

        MessageRecord r1{QStringLiteral("1"), 1, QStringLiteral("T1"),
                         QStringLiteral("B1"), QStringLiteral("src"), QStringLiteral("{}"),
                         1000, 1000, false};
        MessageRecord r2{QStringLiteral("2"), 1, QStringLiteral("T2"),
                         QStringLiteral("B2"), std::nullopt, QStringLiteral("{}"),
                         2000, 2000, false};
        MessageRecord b1{QStringLiteral("3"), 2, QStringLiteral("host · 备份成功"),
                         QStringLiteral("1 项全部成功"), QStringLiteral("cron"), QStringLiteral("{}"),
                         1500, 1500, true};

        QVERIFY(repo.insertIgnore(r1));
        QVERIFY(!repo.insertIgnore(r1)); // duplicate
        QVERIFY(repo.insertIgnore(r2));
        QVERIFY(repo.insertIgnore(b1));

        const auto plainList = repo.listByType(1);
        QCOMPARE(plainList.size(), 2);
        QCOMPARE(plainList.at(0).id, QStringLiteral("2")); // DESC order
        QCOMPARE(plainList.at(1).id, QStringLiteral("1"));

        QCOMPARE(repo.totalUnreadCount(), 2);

        const auto summaries = repo.listTypeSummaries();
        QCOMPARE(summaries.size(), 2);

        QVERIFY(repo.markAsRead(QStringLiteral("2")));
        QVERIFY(!repo.markAsRead(QStringLiteral("2"))); // already read
        QCOMPARE(repo.totalUnreadCount(), 1);

        QCOMPARE(repo.markAllReadByType(1), 1);
        QCOMPARE(repo.totalUnreadCount(), 0);

        QVERIFY(repo.deleteById(QStringLiteral("1")));
        QCOMPARE(repo.listByType(1).size(), 1);

        QCOMPARE(repo.deleteAllByType(1), 1);
        QCOMPARE(repo.listByType(1).size(), 0);
    }

    void retentionCleanerComputesCutoffAndDeletesExpired()
    {
        const qint64 now = 1'700'000'000'000LL;
        QCOMPARE(RetentionCleaner::cutoffEpochMs(now, 7).value_or(-1), now - 7 * 86'400'000LL);
        QCOMPARE(RetentionCleaner::cutoffEpochMs(now, 1).value_or(-1), now - 86'400'000LL);
        QVERIFY(!RetentionCleaner::cutoffEpochMs(now, 0).has_value());
        QVERIFY(!RetentionCleaner::cutoffEpochMs(now, -3).has_value());

        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        AppPreferences prefs(dir.filePath(QStringLiteral("prefs.conf")));
        prefs.setRetentionDays(7);

        MessageRepository repo(QStringLiteral(":memory:"));
        QVERIFY(repo.isOpen());
        RetentionCleaner cleaner(&repo, &prefs);

        const qint64 oldTs = now - 8 * 86'400'000LL;
        const qint64 recentTs = now - 2 * 86'400'000LL;

        repo.insertIgnore({QStringLiteral("old"), 1, QStringLiteral("Old"),
                           QStringLiteral("body"), std::nullopt, QStringLiteral("{}"), oldTs, oldTs, false});
        repo.insertIgnore({QStringLiteral("new"), 1, QStringLiteral("New"),
                           QStringLiteral("body"), std::nullopt, QStringLiteral("{}"), recentTs, recentTs, false});

        // Retention disabled (0) deletes nothing
        prefs.setRetentionDays(0);
        QCOMPARE(cleaner.cleanupIfNeeded(now), 0);
        QCOMPARE(repo.listByType(1).size(), 2);

        // Retention enabled (7 days) removes only the 8-day-old message
        prefs.setRetentionDays(7);
        QCOMPARE(cleaner.cleanupIfNeeded(now), 1);
        const auto remaining = repo.listByType(1);
        QCOMPARE(remaining.size(), 1);
        QCOMPARE(remaining.at(0).id, QStringLiteral("new"));
    }

    void restrictsPreferencesAndDatabasePermissions()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());

        const QString cfgDir = dir.filePath(QStringLiteral("cfg"));
        const QString cfgFile = cfgDir + QStringLiteral("/prefs.conf");
        AppPreferences prefs(cfgFile);
        prefs.saveRegistration(QStringLiteral("https://gw.example"),
                               QStringLiteral("dev-1"),
                               QStringLiteral("desktop"),
                               QStringLiteral("dist"),
                               QStringLiteral("https://push.example/ep"),
                               QStringLiteral("p256dh"),
                               QStringLiteral("priv"),
                               QStringLiteral("auth"),
                               QStringLiteral("idpub"),
                               QStringLiteral("idpriv"),
                               true);

        const auto forbiddenGroupOther =
            QFileDevice::ReadGroup | QFileDevice::WriteGroup | QFileDevice::ExeGroup
            | QFileDevice::ReadOther | QFileDevice::WriteOther | QFileDevice::ExeOther;

        QCOMPARE(QFileInfo(cfgDir).permissions() & forbiddenGroupOther,
                 QFileDevice::Permissions{});
        QCOMPARE(QFileInfo(cfgFile).permissions() & (forbiddenGroupOther | QFileDevice::ExeOwner),
                 QFileDevice::Permissions{});

        const QString dbDir = dir.filePath(QStringLiteral("db"));
        const QString dbFile = dbDir + QStringLiteral("/eventpush.db");
        MessageRepository repo(dbFile);
        QVERIFY(repo.isOpen());
        repo.insertIgnore({QStringLiteral("p1"), 1, QStringLiteral("T"),
                           QStringLiteral("B"), std::nullopt, QStringLiteral("{}"),
                           1000, 1000, false});

        QCOMPARE(QFileInfo(dbDir).permissions() & forbiddenGroupOther,
                 QFileDevice::Permissions{});
        for (const QString &suffix : {QString(), QStringLiteral("-wal"), QStringLiteral("-shm")}) {
            const QString candidate = dbFile + suffix;
            if (QFileInfo::exists(candidate)) {
                QCOMPARE(QFileInfo(candidate).permissions()
                             & (forbiddenGroupOther | QFileDevice::ExeOwner),
                         QFileDevice::Permissions{});
            }
        }
    }
};

QTEST_MAIN(TestRepository)
#include "test_repository.moc"
