#include "events/EventEnvelope.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonValue>

namespace EventPush {
namespace {

std::optional<qint64> optionalInt64(const QJsonObject &obj, const QString &key)
{
    const auto it = obj.constFind(key);
    if (it == obj.constEnd() || it->isNull() || it->isUndefined()) {
        return std::nullopt;
    }
    if (!it->isDouble()) {
        return std::nullopt;
    }
    return static_cast<qint64>(it->toDouble());
}

std::optional<QString> optionalString(const QJsonObject &obj, const QString &key)
{
    const auto it = obj.constFind(key);
    if (it == obj.constEnd() || !it->isString()) {
        return std::nullopt;
    }
    return it->toString();
}

std::optional<BackupStatus> parseBackupStatus(const QString &raw)
{
    if (raw == QStringLiteral("success")) {
        return BackupStatus::Success;
    }
    if (raw == QStringLiteral("partial")) {
        return BackupStatus::Partial;
    }
    if (raw == QStringLiteral("failed")) {
        return BackupStatus::Failed;
    }
    return std::nullopt;
}

std::optional<BackupTaskStatus> parseTaskStatus(const QString &raw)
{
    if (raw == QStringLiteral("success")) {
        return BackupTaskStatus::Success;
    }
    if (raw == QStringLiteral("failed")) {
        return BackupTaskStatus::Failed;
    }
    if (raw == QStringLiteral("skipped")) {
        return BackupTaskStatus::Skipped;
    }
    return std::nullopt;
}

} // namespace

std::optional<qint64> BackupReportPayload::effectiveDurationSecs() const
{
    if (durationSecs.has_value()) {
        return durationSecs;
    }
    if (startedAt.has_value() && finishedAt.has_value() && *finishedAt >= *startedAt) {
        return *finishedAt - *startedAt;
    }
    return std::nullopt;
}

namespace EventJson {

std::optional<RawEventEnvelope> decodeEnvelope(const QByteArray &bytes, QString *errorOut)
{
    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(bytes, &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        if (errorOut) {
            *errorOut = QStringLiteral("Invalid envelope JSON: %1").arg(parseError.errorString());
        }
        return std::nullopt;
    }

    const QJsonObject obj = doc.object();
    const QString id = obj.value(QStringLiteral("id")).toString();
    const QString type = obj.value(QStringLiteral("type")).toString();
    const QJsonValue tsVal = obj.value(QStringLiteral("timestamp"));
    const QJsonValue payloadVal = obj.value(QStringLiteral("payload"));
    if (id.isEmpty() || type.isEmpty() || !tsVal.isDouble() || !payloadVal.isObject()) {
        if (errorOut) {
            *errorOut = QStringLiteral("Missing required envelope fields");
        }
        return std::nullopt;
    }

    RawEventEnvelope env;
    env.v = obj.value(QStringLiteral("v")).toInt(1);
    env.id = id;
    env.type = type;
    env.timestamp = static_cast<qint64>(tsVal.toDouble());
    env.source = optionalString(obj, QStringLiteral("source"));
    env.payload = payloadVal.toObject();
    return env;
}

std::optional<PlainTextPayload> decodePlainTextPayload(const RawEventEnvelope &envelope,
                                                       QString *errorOut)
{
    const QJsonValue bodyVal = envelope.payload.value(QStringLiteral("body"));
    if (!bodyVal.isString()) {
        if (errorOut) {
            *errorOut = QStringLiteral("Missing plain_text body");
        }
        return std::nullopt;
    }
    PlainTextPayload payload;
    payload.title = envelope.payload.value(QStringLiteral("title")).toString();
    payload.body = bodyVal.toString();
    return payload;
}

std::optional<BackupReportPayload> decodeBackupReportPayload(const QJsonObject &obj,
                                                             QString *errorOut)
{
    const auto statusOpt = parseBackupStatus(obj.value(QStringLiteral("status")).toString());
    const QJsonValue hostVal = obj.value(QStringLiteral("host"));
    if (!statusOpt.has_value() || !hostVal.isString()) {
        if (errorOut) {
            *errorOut = QStringLiteral("Missing required backup_report fields");
        }
        return std::nullopt;
    }

    BackupReportPayload payload;
    payload.status = *statusOpt;
    payload.host = hostVal.toString();
    payload.startedAt = optionalInt64(obj, QStringLiteral("started_at"));
    payload.finishedAt = optionalInt64(obj, QStringLiteral("finished_at"));
    payload.durationSecs = optionalInt64(obj, QStringLiteral("duration_secs"));
    payload.message = optionalString(obj, QStringLiteral("message"));

    const QJsonValue tasksVal = obj.value(QStringLiteral("tasks"));
    if (tasksVal.isArray()) {
        const QJsonArray arr = tasksVal.toArray();
        payload.tasks.reserve(arr.size());
        for (const QJsonValue &item : arr) {
            if (!item.isObject()) {
                continue;
            }
            const QJsonObject tObj = item.toObject();
            const QJsonValue nameVal = tObj.value(QStringLiteral("name"));
            const auto tStatus = parseTaskStatus(tObj.value(QStringLiteral("status")).toString());
            if (!nameVal.isString() || !tStatus.has_value()) {
                if (errorOut) {
                    *errorOut = QStringLiteral("Invalid backup_report task item");
                }
                return std::nullopt;
            }
            BackupTask task;
            task.name = nameVal.toString();
            task.status = *tStatus;
            task.durationSecs = optionalInt64(tObj, QStringLiteral("duration_secs"));
            task.message = optionalString(tObj, QStringLiteral("message"));
            payload.tasks.append(std::move(task));
        }
    }

    return payload;
}

std::optional<BackupReportPayload> decodeBackupReportPayload(const RawEventEnvelope &envelope,
                                                             QString *errorOut)
{
    return decodeBackupReportPayload(envelope.payload, errorOut);
}

std::optional<BackupReportPayload> decodeBackupReportPayloadJson(const QString &rawJson)
{
    const QJsonDocument doc = QJsonDocument::fromJson(rawJson.toUtf8());
    if (!doc.isObject()) {
        return std::nullopt;
    }
    return decodeBackupReportPayload(doc.object(), nullptr);
}

QString backupStatusKey(BackupStatus status)
{
    switch (status) {
    case BackupStatus::Success:
        return QStringLiteral("success");
    case BackupStatus::Partial:
        return QStringLiteral("partial");
    case BackupStatus::Failed:
        return QStringLiteral("failed");
    }
    return QStringLiteral("success");
}

QString backupTaskStatusKey(BackupTaskStatus status)
{
    switch (status) {
    case BackupTaskStatus::Success:
        return QStringLiteral("success");
    case BackupTaskStatus::Failed:
        return QStringLiteral("failed");
    case BackupTaskStatus::Skipped:
        return QStringLiteral("skipped");
    }
    return QStringLiteral("success");
}

} // namespace EventJson

} // namespace EventPush
