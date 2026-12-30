// SPDX-FileCopyrightText: 2026 skyone-wzw
// SPDX-License-Identifier: AGPL-3.0-only

#include "data/db/MessageRepository.h"
#include "data/db/RetentionCleaner.h"
#include "data/prefs/AppPreferences.h"
#include "events/EventDispatcher.h"
#include "events/EventEnvelope.h"
#include "events/EventTypeRegistry.h"
#include "events/PayloadFrame.h"
#include "events/types/BackupReportEventSpec.h"
#include "events/types/PlainTextEventSpec.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QtTest>

#ifdef HAVE_BROTLIENC
#include <brotli/encode.h>
#endif

using namespace EventPush;

namespace {

QByteArray wrapJson(const QByteArray &json)
{
    QByteArray out;
    out.reserve(1 + json.size());
    out.append(static_cast<char>(PayloadFormat::Json));
    out.append(json);
    return out;
}

QByteArray fromB64Url(const char *str)
{
    return QByteArray::fromBase64(QByteArray(str), QByteArray::Base64UrlEncoding);
}

#ifdef HAVE_BROTLIENC
QByteArray wrapBrotli(const QByteArray &json)
{
    size_t maxLen = BrotliEncoderMaxCompressedSize(static_cast<size_t>(json.size()));
    QByteArray compressed(static_cast<qsizetype>(maxLen), Qt::Uninitialized);
    size_t encodedSize = maxLen;
    const BROTLI_BOOL ok = BrotliEncoderCompress(
        6,
        BROTLI_DEFAULT_WINDOW,
        BROTLI_MODE_TEXT,
        static_cast<size_t>(json.size()),
        reinterpret_cast<const uint8_t *>(json.constData()),
        &encodedSize,
        reinterpret_cast<uint8_t *>(compressed.data()));
    if (!ok) {
        return {};
    }
    compressed.resize(static_cast<qsizetype>(encodedSize));
    QByteArray out;
    out.reserve(1 + compressed.size());
    out.append(static_cast<char>(PayloadFormat::BrotliJson));
    out.append(compressed);
    return out;
}
#endif

} // namespace

class FakeNotificationSink : public NotificationSink
{
public:
    struct Entry {
        int eventType = 0;
        QString eventId;
        QString title;
        QString body;
        std::optional<QString> source;
        bool isUrgent = false;
    };

    void showEventNotification(int eventType,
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
    void decodesRawJsonFrameWithIntegerType()
    {
        const QByteArray json = R"({
            "id": "evt-1",
            "timestamp": 1735265000000,
            "source": " backup ",
            "type": 1,
            "payload": { "title": "Done", "body": "Backup finished", "extra": 123 }
        })";

        QString err;
        const auto env = EventJson::decodeEnvelope(wrapJson(json), &err);
        QVERIFY2(env.has_value(), qPrintable(err));
        QCOMPARE(env->id, QStringLiteral("evt-1"));
        QCOMPARE(env->type, 1);
        QCOMPARE(env->source.value_or(QString()), QStringLiteral("backup"));

        const auto payload = PlainTextEventSpec::decode(env->payload, &err);
        QVERIFY2(payload.has_value(), qPrintable(err));
        QCOMPARE(payload->title, QStringLiteral("Done"));
        QCOMPARE(payload->body, QStringLiteral("Backup finished"));
    }

    void decodesRustCrossPlatformBrotliFrame()
    {
        const QByteArray framed = fromB64Url(
            "AgvGAADE0DWVP90-glLDBxyyIo5f_Ng6XHdxQmEgXP2QhoEFwdf8mKY37POgKD31Ei5vqan9jJD4MMDxuhSIoUBVT_KpynEc1ezEC6IkK6qmO64HAl0pMHhVlAVF5nJH0Kp1ml4AA5Vpp069Zq0KuhzUAxgCQd0ZlGuOD2MEv9Pc90OhFXgtGAJHENdabRgYwVGOB7A0I_7Ty3u1-MLVz_n2fu0-qxMIRuuBX3DajIqkhW877U6r8gQ3IsPINCYiQdWpdMAHnQCWuQkBLbxMK5x2tplCoSgIHpZnEFwI86Q2bk2Y5CYTAwM");

        QString err;
        const auto env = EventJson::decodeEnvelope(framed, &err);
        QVERIFY2(env.has_value(), qPrintable(err));
        QCOMPARE(env->id, QStringLiteral("0194e3f2-7c4d-7000-8000-123456789abc"));
        QCOMPARE(env->type, 2);
        QCOMPARE(env->timestamp, 1735265000000LL);
        QCOMPARE(env->source.value_or(QString()), QStringLiteral("backup-cron"));

        const auto payload = BackupReportEventSpec::decode(env->payload, &err);
        QVERIFY2(payload.has_value(), qPrintable(err));
        QCOMPARE(payload->status, BackupStatus::Failed);
        QCOMPARE(payload->host, QStringLiteral("server-01"));
        QCOMPARE(payload->startedAt.value_or(-1), 1735264800LL);
        QCOMPARE(payload->durationSecs.value_or(-1), 20LL);
        QCOMPARE(payload->effectiveFinishedAt().value_or(-1), 1735264820LL);
        QCOMPARE(payload->message.value_or(QString()), QStringLiteral("部分任务未完成"));
        QCOMPARE(payload->tasks.size(), 3);
        QCOMPARE(payload->tasks[0].status, BackupTaskStatus::Success);
        QCOMPARE(payload->tasks[1].status, BackupTaskStatus::Failed);
        QCOMPARE(payload->tasks[2].status, BackupTaskStatus::Skipped);
    }

#ifdef HAVE_BROTLIENC
    void dynamicBrotliRoundTrip()
    {
        const QByteArray json = R"({
            "id": "evt-br-1",
            "timestamp": 1735265000000,
            "type": 2,
            "payload": {
                "status": 2,
                "host": "nas-01",
                "started_at": 1735264800,
                "duration_secs": 42,
                "tasks": [
                    { "name": "photos", "status": 0, "duration_secs": 30 },
                    { "name": "docs", "status": 2, "message": "locked" }
                ]
            }
        })";
        const QByteArray framed = wrapBrotli(json);
        QVERIFY(!framed.isEmpty());
        QString err;
        const auto env = EventJson::decodeEnvelope(framed, &err);
        QVERIFY2(env.has_value(), qPrintable(err));
        const auto payload = BackupReportEventSpec::decode(env->payload, &err);
        QVERIFY2(payload.has_value(), qPrintable(err));
        QCOMPARE(payload->status, BackupStatus::Partial);
        QCOMPARE(payload->effectiveFinishedAt().value_or(-1), 1735264842LL);
    }
#endif

    void rejectsMalformedFramesAndBrotliBomb()
    {
        QVERIFY(!unwrapPayloadFrame({}).has_value());
        QVERIFY(!unwrapPayloadFrame(QByteArray("\x01", 1)).has_value());
        QVERIFY(!unwrapPayloadFrame(QByteArray("\x03{}", 3)).has_value());
        QVERIFY(!unwrapPayloadFrame(QByteArray("\x02\xff\xfe\xfd", 4)).has_value());

        // Rust-generated Brotli bomb (> 128 KiB decompressed)
        const QByteArray bomb = fromB64Url("Aqv_AQFAIiweCyR3P8AAAw");
        QString err;
        QVERIFY(!unwrapPayloadFrame(bomb, &err).has_value());
        QVERIFY(!err.isEmpty());

        // Valid Brotli frame with trailing garbage rejected
        QByteArray withTrailing = fromB64Url(
            "AgvGAADE0DWVP90-glLDBxyyIo5f_Ng6XHdxQmEgXP2QhoEFwdf8mKY37POgKD31Ei5vqan9jJD4MMDxuhSIoUBVT_KpynEc1ezEC6IkK6qmO64HAl0pMHhVlAVF5nJH0Kp1ml4AA5Vpp069Zq0KuhzUAxgCQd0ZlGuOD2MEv9Pc90OhFXgtGAJHENdabRgYwVGOB7A0I_7Ty3u1-MLVz_n2fu0-qxMIRuuBX3DajIqkhW877U6r8gQ3IsPINCYiQdWpdMAHnQCWuQkBLbxMK5x2tplCoSgIHpZnEFwI86Q2bk2Y5CYTAwM");
        withTrailing.append("EXTRA");
        QVERIFY(!unwrapPayloadFrame(withTrailing).has_value());
    }

    void validatesEnvelopeTypesAndPayloadsStrictly()
    {
        // Future unknown integer type decodes at envelope level
        const QByteArray future = R"({"id":"f1","timestamp":1,"type":99,"payload":{"k":"v"}})";
        const auto env = EventJson::decodeEnvelope(wrapJson(future));
        QVERIFY(env.has_value());
        QCOMPARE(env->type, 99);

        // Reject invalid envelope type values: 0, negative, float, string
        for (const QByteArray bad : {
                 QByteArray(R"({"id":"e","timestamp":1,"type":0,"payload":{}})"),
                 QByteArray(R"({"id":"e","timestamp":1,"type":-1,"payload":{}})"),
                 QByteArray(R"({"id":"e","timestamp":1,"type":1.5,"payload":{}})"),
                 QByteArray(R"({"id":"e","timestamp":1,"type":"plain_text","payload":{}})"),
             }) {
            QVERIFY(!EventJson::decodeEnvelope(wrapJson(bad)).has_value());
        }

        // PlainText rejects blank body
        const QJsonObject blankBody{{QStringLiteral("body"), QStringLiteral("   ")}};
        QVERIFY(!PlainTextEventSpec::decode(blankBody).has_value());

        // BackupReport rejects string status, out-of-range status, blank host, negative duration
        for (const QString bad : {
                 QStringLiteral(R"({"status":"failed","host":"srv"})"),
                 QStringLiteral(R"({"status":3,"host":"srv"})"),
                 QStringLiteral(R"({"status":0,"host":"  "})"),
                 QStringLiteral(R"({"status":0,"host":"srv","duration_secs":-5})"),
                 QStringLiteral(R"({"status":0,"host":"srv","started_at":-1})"),
                 QStringLiteral(R"({"status":0,"host":"srv","tasks":[{"name":" ","status":0}]})"),
                 QStringLiteral(R"({"status":0,"host":"srv","tasks":[{"name":"db","status":9}]})"),
             }) {
            QVERIFY(!BackupReportEventSpec::decodeJson(bad).has_value());
        }
    }

    void parsesBackupReportSummaryAndNotificationFormatting()
    {
        const QString rawPayload = R"({
            "status": 1,
            "host": "server-01",
            "started_at": 1735264800,
            "duration_secs": 24,
            "message": "部分任务未执行",
            "tasks": [
                { "name": "database", "status": 0, "duration_secs": 3 },
                { "name": "files", "status": 1, "duration_secs": 21, "message": "exit=1" },
                { "name": "archive", "status": 2, "message": "unknown module" }
            ]
        })";

        const auto payload = BackupReportEventSpec::decodeJson(rawPayload);
        QVERIFY(payload.has_value());
        QCOMPARE(payload->status, BackupStatus::Failed);
        QCOMPARE(payload->effectiveDurationSecs().value_or(-1), 24LL);
        QCOMPARE(payload->effectiveFinishedAt().value_or(-1), 1735264824LL);

        QCOMPARE(BackupReportEventSpec::buildSummaryTitle(*payload),
                 QStringLiteral("server-01 · 备份失败"));
        QCOMPARE(BackupReportEventSpec::buildSummaryBody(*payload),
                 QStringLiteral("1 成功 · 1 失败 · 1 跳过 · 24s"));

        const QString bigText = BackupReportEventSpec::buildNotificationBigText(*payload);
        QVERIFY(bigText.contains(QStringLiteral("✓ database (3s)")));
        QVERIFY(bigText.contains(QStringLiteral("✗ files (21s) · exit=1")));
        QVERIFY(bigText.contains(QStringLiteral("– archive · unknown module")));
    }

    void dispatcherDeduplicatesRespectsNotifyToggleAndUrgency()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        AppPreferences prefs(dir.filePath(QStringLiteral("prefs.conf")));
        MessageRepository repo(QStringLiteral(":memory:"));
        QVERIFY(repo.isOpen());
        RetentionCleaner cleaner(&repo, &prefs);
        FakeNotificationSink sink;
        PlainTextEventSpec plainSpec;
        BackupReportEventSpec backupSpec;
        EventTypeRegistry registry({&plainSpec, &backupSpec});
        EventDispatcher dispatcher(&registry, &repo, &cleaner, &prefs, &sink);

        const QByteArray plainFrame = wrapJson(R"({
            "id": "dup-1",
            "timestamp": 1735265000000,
            "type": 1,
            "payload": { "title": "Hi", "body": "Body" }
        })");
        QVERIFY(dispatcher.dispatchFramed(plainFrame));
        QVERIFY(dispatcher.dispatchFramed(plainFrame));
        QCOMPARE(repo.listByType(1).size(), 1);
        QCOMPARE(sink.entries.size(), 1);
        QCOMPARE(sink.entries[0].eventType, 1);
        QVERIFY(!sink.entries[0].isUrgent);

        prefs.setTypeNotifyEnabled(1, false);
        const QByteArray plainFrame2 = wrapJson(R"({
            "id": "dup-2",
            "timestamp": 1735265001000,
            "type": 1,
            "payload": { "title": "Hi2", "body": "Body2" }
        })");
        QVERIFY(dispatcher.dispatchFramed(plainFrame2));
        QCOMPARE(repo.listByType(1).size(), 2);
        QCOMPARE(sink.entries.size(), 1);

        // Failed backup triggers urgent notification
        const QByteArray backupFrame = wrapJson(R"({
            "id": "bk-1",
            "timestamp": 1735265002000,
            "type": 2,
            "payload": { "status": 1, "host": "db-01" }
        })");
        QVERIFY(dispatcher.dispatchFramed(backupFrame));
        QCOMPARE(sink.entries.size(), 2);
        QCOMPARE(sink.entries[1].eventType, 2);
        QVERIFY(sink.entries[1].isUrgent);

        // Unregistered type is safely rejected without persisting
        const QByteArray unknownFrame = wrapJson(R"({
            "id": "u-1",
            "timestamp": 1735265003000,
            "type": 99,
            "payload": { "foo": "bar" }
        })");
        QVERIFY(!dispatcher.dispatchFramed(unknownFrame));
        QCOMPARE(repo.listByType(99).size(), 0);
    }
};

QTEST_MAIN(TestEvents)
#include "test_events.moc"
