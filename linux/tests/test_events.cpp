#include "data/db/MessageRepository.h"
#include "data/db/RetentionCleaner.h"
#include "data/prefs/AppPreferences.h"
#include "events/BackupReportEventHandler.h"
#include "events/EventEnvelope.h"
#include "events/PlainTextEventHandler.h"

#include <QTemporaryDir>
#include <QtTest>

using namespace EventPush;

class FakeNotificationSink : public NotificationSink
{
public:
    struct Entry {
        QString eventType;
        QString eventId;
        QString title;
        QString body;
        std::optional<QString> source;
        bool isUrgent = false;
    };

    void showEventNotification(const QString &eventType,
                               const QString &eventId,
                               const QString &title,
                               const QString &body,
                               const std::optional<QString> &source,
                               bool isUrgent) override
    {
        entries.append(Entry{eventType, eventId, title, body, source, isUrgent});
    }

    QList<Entry> entries;
};

class TestEvents : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void parsesPlainTextWithOptionalFields()
    {
        const QByteArray json = R"({
            "v": 1,
            "id": "evt-1",
            "timestamp": 1735265000000,
            "source": "backup",
            "type": "plain_text",
            "payload": { "title": "Done", "body": "Backup finished", "extra": 123 }
        })";

        const auto env = EventJson::decodeEnvelope(json);
        QVERIFY(env.has_value());
        QCOMPARE(env->v, 1);
        QCOMPARE(env->id, QStringLiteral("evt-1"));
        QCOMPARE(env->type, QStringLiteral("plain_text"));
        QCOMPARE(env->source.value_or(QString()), QStringLiteral("backup"));

        const auto payload = EventJson::decodePlainTextPayload(*env);
        QVERIFY(payload.has_value());
        QCOMPARE(payload->title, QStringLiteral("Done"));
        QCOMPARE(payload->body, QStringLiteral("Backup finished"));
    }

    void parsesPlainTextWithoutOptionalFields()
    {
        const QByteArray json = R"({
            "v": 1,
            "id": "evt-2",
            "timestamp": 1735265000000,
            "type": "plain_text",
            "payload": { "body": "Only body" }
        })";

        const auto env = EventJson::decodeEnvelope(json);
        QVERIFY(env.has_value());
        QVERIFY(!env->source.has_value());

        const auto payload = EventJson::decodePlainTextPayload(*env);
        QVERIFY(payload.has_value());
        QCOMPARE(payload->title, QString());
        QCOMPARE(payload->body, QStringLiteral("Only body"));
    }

    void parsesBackupReportAndComputesDurationFallback()
    {
        const QString rawPayload = R"({
            "status": "failed",
            "host": "server-01",
            "started_at": 1735264800,
            "finished_at": 1735264824,
            "message": "部分任务未执行",
            "tasks": [
                { "name": "database", "status": "success", "duration_secs": 3 },
                { "name": "files", "status": "failed", "duration_secs": 21, "message": "exit=1" },
                { "name": "archive", "status": "skipped", "message": "unknown module" }
            ]
        })";

        const auto payload = EventJson::decodeBackupReportPayloadJson(rawPayload);
        QVERIFY(payload.has_value());
        QCOMPARE(payload->status, BackupStatus::Failed);
        QVERIFY(!payload->durationSecs.has_value());
        QCOMPARE(payload->effectiveDurationSecs().value_or(-1), 24LL);

        QCOMPARE(BackupReportEventHandler::buildSummaryTitle(*payload),
                 QStringLiteral("server-01 · 备份失败"));
        QCOMPARE(BackupReportEventHandler::buildSummaryBody(*payload),
                 QStringLiteral("1 成功 · 1 失败 · 1 跳过 · 24s"));

        const QString bigText = BackupReportEventHandler::buildNotificationBigText(*payload);
        QVERIFY(bigText.contains(QStringLiteral("✓ database (3s)")));
        QVERIFY(bigText.contains(QStringLiteral("✗ files (21s) · exit=1")));
        QVERIFY(bigText.contains(QStringLiteral("– archive · unknown module")));
    }

    void returnsNullForInvalidBackupJson()
    {
        QVERIFY(!EventJson::decodeBackupReportPayloadJson(QStringLiteral("{not valid json")).has_value());
    }

    void handlerDeduplicatesAndRespectsNotifyToggle()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        AppPreferences prefs(dir.filePath(QStringLiteral("prefs.conf")));
        MessageRepository repo(QStringLiteral(":memory:"));
        QVERIFY(repo.isOpen());
        RetentionCleaner cleaner(&repo, &prefs);
        FakeNotificationSink sink;
        PlainTextEventHandler handler(&repo, &cleaner, &prefs, &sink);

        const QByteArray json = R"({
            "v": 1,
            "id": "dup-1",
            "timestamp": 1735265000000,
            "type": "plain_text",
            "payload": { "title": "Hi", "body": "Body" }
        })";
        const auto env = EventJson::decodeEnvelope(json);
        QVERIFY(env.has_value());

        QVERIFY(handler.handleIncoming(*env));
        QVERIFY(handler.handleIncoming(*env));
        QCOMPARE(repo.listByType(QStringLiteral("plain_text")).size(), 1);
        QCOMPARE(sink.entries.size(), 1);

        prefs.setTypeNotifyEnabled(QStringLiteral("plain_text"), false);
        auto env2 = *env;
        env2.id = QStringLiteral("dup-2");
        QVERIFY(handler.handleIncoming(env2));
        QCOMPARE(repo.listByType(QStringLiteral("plain_text")).size(), 2);
        QCOMPARE(sink.entries.size(), 1);
    }
};

QTEST_MAIN(TestEvents)
#include "test_events.moc"
