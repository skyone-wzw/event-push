#pragma once

#include <QByteArray>
#include <QJsonObject>
#include <QList>
#include <QString>
#include <QtTypes>

#include <optional>

namespace EventPush {

struct RawEventEnvelope {
    int v = 1;
    QString id;
    QString type;
    qint64 timestamp = 0;
    std::optional<QString> source;
    QJsonObject payload;
};

struct PlainTextPayload {
    QString title;
    QString body;
};

enum class BackupStatus {
    Success,
    Partial,
    Failed,
};

enum class BackupTaskStatus {
    Success,
    Failed,
    Skipped,
};

struct BackupTask {
    QString name;
    BackupTaskStatus status = BackupTaskStatus::Success;
    std::optional<qint64> durationSecs;
    std::optional<QString> message;
};

struct BackupReportPayload {
    BackupStatus status = BackupStatus::Success;
    QString host;
    std::optional<qint64> startedAt;
    std::optional<qint64> finishedAt;
    std::optional<qint64> durationSecs;
    std::optional<QString> message;
    QList<BackupTask> tasks;

    std::optional<qint64> effectiveDurationSecs() const;
};

namespace EventJson {

std::optional<RawEventEnvelope> decodeEnvelope(const QByteArray &bytes, QString *errorOut = nullptr);
std::optional<PlainTextPayload> decodePlainTextPayload(const RawEventEnvelope &envelope,
                                                       QString *errorOut = nullptr);
std::optional<BackupReportPayload> decodeBackupReportPayload(const QJsonObject &obj,
                                                             QString *errorOut = nullptr);
std::optional<BackupReportPayload> decodeBackupReportPayload(const RawEventEnvelope &envelope,
                                                             QString *errorOut = nullptr);
std::optional<BackupReportPayload> decodeBackupReportPayloadJson(const QString &rawJson);

QString backupStatusKey(BackupStatus status);
QString backupTaskStatusKey(BackupTaskStatus status);

} // namespace EventJson

} // namespace EventPush
