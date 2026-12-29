#include "data/db/MessageRepository.h"
#include "data/db/RetentionCleaner.h"
#include "data/prefs/AppPreferences.h"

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

        MessageRecord r1{QStringLiteral("1"), QStringLiteral("plain_text"), QStringLiteral("T1"),
                         QStringLiteral("B1"), QStringLiteral("src"), QStringLiteral("{}"),
                         1000, 1000, false};
        MessageRecord r2{QStringLiteral("2"), QStringLiteral("plain_text"), QStringLiteral("T2"),
                         QStringLiteral("B2"), std::nullopt, QStringLiteral("{}"),
                         2000, 2000, false};
        MessageRecord b1{QStringLiteral("3"), QStringLiteral("backup_report"), QStringLiteral("host · 备份成功"),
                         QStringLiteral("1 项全部成功"), QStringLiteral("cron"), QStringLiteral("{}"),
                         1500, 1500, true};

        QVERIFY(repo.insertIgnore(r1));
        QVERIFY(!repo.insertIgnore(r1)); // duplicate
        QVERIFY(repo.insertIgnore(r2));
        QVERIFY(repo.insertIgnore(b1));

        const auto plainList = repo.listByType(QStringLiteral("plain_text"));
        QCOMPARE(plainList.size(), 2);
        QCOMPARE(plainList.at(0).id, QStringLiteral("2")); // DESC order
        QCOMPARE(plainList.at(1).id, QStringLiteral("1"));

        QCOMPARE(repo.totalUnreadCount(), 2);

        const auto summaries = repo.listTypeSummaries();
        QCOMPARE(summaries.size(), 2);

        QVERIFY(repo.markAsRead(QStringLiteral("2")));
        QVERIFY(!repo.markAsRead(QStringLiteral("2"))); // already read
        QCOMPARE(repo.totalUnreadCount(), 1);

        QCOMPARE(repo.markAllReadByType(QStringLiteral("plain_text")), 1);
        QCOMPARE(repo.totalUnreadCount(), 0);

        QVERIFY(repo.deleteById(QStringLiteral("1")));
        QCOMPARE(repo.listByType(QStringLiteral("plain_text")).size(), 1);

        QCOMPARE(repo.deleteAllByType(QStringLiteral("plain_text")), 1);
        QCOMPARE(repo.listByType(QStringLiteral("plain_text")).size(), 0);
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

        repo.insertIgnore({QStringLiteral("old"), QStringLiteral("plain_text"), QStringLiteral("Old"),
                           QStringLiteral("body"), std::nullopt, QStringLiteral("{}"), oldTs, oldTs, false});
        repo.insertIgnore({QStringLiteral("new"), QStringLiteral("plain_text"), QStringLiteral("New"),
                           QStringLiteral("body"), std::nullopt, QStringLiteral("{}"), recentTs, recentTs, false});

        // Retention disabled (0) deletes nothing
        prefs.setRetentionDays(0);
        QCOMPARE(cleaner.cleanupIfNeeded(now), 0);
        QCOMPARE(repo.listByType(QStringLiteral("plain_text")).size(), 2);

        // Retention enabled (7 days) removes only the 8-day-old message
        prefs.setRetentionDays(7);
        QCOMPARE(cleaner.cleanupIfNeeded(now), 1);
        const auto remaining = repo.listByType(QStringLiteral("plain_text"));
        QCOMPARE(remaining.size(), 1);
        QCOMPARE(remaining.at(0).id, QStringLiteral("new"));
    }
};

QTEST_MAIN(TestRepository)
#include "test_repository.moc"
