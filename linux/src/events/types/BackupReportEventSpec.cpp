// SPDX-FileCopyrightText: 2026 skyone-wzw
// SPDX-License-Identifier: AGPL-3.0-only

#include "events/types/BackupReportEventSpec.h"

#include "events/EventEnvelope.h"
#include "ui/common/Formatters.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonValue>
#include <QStringList>

namespace EventPush {
namespace {

std::optional<BackupStatus> parseBackupStatus(const QJsonValue &val)
{
    int code = -1;
    if (!EventJson::readStrictInt(val, code)) {
        return std::nullopt;
    }
    switch (code) {
    case 0:
        return BackupStatus::Success;
    case 1:
        return BackupStatus::Failed;
    case 2:
        return BackupStatus::Partial;
    default:
        return std::nullopt;
    }
}

std::optional<BackupTaskStatus> parseTaskStatus(const QJsonValue &val)
{
    int code = -1;
    if (!EventJson::readStrictInt(val, code)) {
        return std::nullopt;
    }
    switch (code) {
    case 0:
        return BackupTaskStatus::Success;
    case 1:
        return BackupTaskStatus::Failed;
    case 2:
        return BackupTaskStatus::Skipped;
    default:
        return std::nullopt;
    }
}

} // namespace

std::optional<qint64> BackupReportPayload::effectiveDurationSecs() const
{
    if (durationSecs.has_value() && *durationSecs >= 0) {
        return durationSecs;
    }
    return std::nullopt;
}

std::optional<qint64> BackupReportPayload::effectiveFinishedAt() const
{
    if (startedAt.has_value() && *startedAt >= 0 && durationSecs.has_value() && *durationSecs >= 0) {
        return *startedAt + *durationSecs;
    }
    return std::nullopt;
}

int BackupReportEventSpec::typeId() const
{
    return kTypeId;
}

QString BackupReportEventSpec::displayName() const
{
    return QStringLiteral("备份通知");
}

QString BackupReportEventSpec::iconName() const
{
    return QStringLiteral("cloud-upload");
}

std::optional<BackupReportPayload> BackupReportEventSpec::decode(const QJsonObject &obj,
                                                                 QString *errorOut)
{
    const auto statusOpt = parseBackupStatus(obj.value(QStringLiteral("status")));
    const QJsonValue hostVal = obj.value(QStringLiteral("host"));
    if (!statusOpt.has_value() || !hostVal.isString() || hostVal.toString().trimmed().isEmpty()) {
        if (errorOut) {
            *errorOut = QStringLiteral("Missing or invalid backup_report status/host");
        }
        return std::nullopt;
    }

    BackupReportPayload payload;
    payload.status = *statusOpt;
    payload.host = hostVal.toString().trimmed();

    if (!EventJson::optionalNonNegativeInt64(obj, QStringLiteral("started_at"), payload.startedAt)) {
        if (errorOut) {
            *errorOut = QStringLiteral("Invalid backup_report started_at");
        }
        return std::nullopt;
    }
    if (!EventJson::optionalNonNegativeInt64(obj, QStringLiteral("duration_secs"), payload.durationSecs)) {
        if (errorOut) {
            *errorOut = QStringLiteral("Invalid backup_report duration_secs");
        }
        return std::nullopt;
    }
    if (!EventJson::optionalTrimmedString(obj, QStringLiteral("message"), payload.message)) {
        if (errorOut) {
            *errorOut = QStringLiteral("Invalid backup_report message");
        }
        return std::nullopt;
    }

    const QJsonValue tasksVal = obj.value(QStringLiteral("tasks"));
    if (!tasksVal.isUndefined() && !tasksVal.isNull()) {
        if (!tasksVal.isArray()) {
            if (errorOut) {
                *errorOut = QStringLiteral("backup_report tasks must be an array");
            }
            return std::nullopt;
        }
        const QJsonArray arr = tasksVal.toArray();
        payload.tasks.reserve(arr.size());
        for (const QJsonValue &item : arr) {
            if (!item.isObject()) {
                if (errorOut) {
                    *errorOut = QStringLiteral("backup_report task item must be an object");
                }
                return std::nullopt;
            }
            const QJsonObject tObj = item.toObject();
            const QJsonValue nameVal = tObj.value(QStringLiteral("name"));
            const auto tStatus = parseTaskStatus(tObj.value(QStringLiteral("status")));
            if (!nameVal.isString() || nameVal.toString().trimmed().isEmpty() || !tStatus.has_value()) {
                if (errorOut) {
                    *errorOut = QStringLiteral("Invalid backup_report task item");
                }
                return std::nullopt;
            }

            BackupTask task;
            task.name = nameVal.toString().trimmed();
            task.status = *tStatus;
            if (!EventJson::optionalNonNegativeInt64(tObj, QStringLiteral("duration_secs"), task.durationSecs)) {
                if (errorOut) {
                    *errorOut = QStringLiteral("Invalid backup_report task duration_secs");
                }
                return std::nullopt;
            }
            if (!EventJson::optionalTrimmedString(tObj, QStringLiteral("message"), task.message)) {
                if (errorOut) {
                    *errorOut = QStringLiteral("Invalid backup_report task message");
                }
                return std::nullopt;
            }
            payload.tasks.append(std::move(task));
        }
    }

    return payload;
}

std::optional<BackupReportPayload> BackupReportEventSpec::decodeJson(const QString &rawJson)
{
    const QJsonDocument doc = QJsonDocument::fromJson(rawJson.toUtf8());
    if (!doc.isObject()) {
        return std::nullopt;
    }
    return decode(doc.object(), nullptr);
}

std::optional<ParsedEvent> BackupReportEventSpec::parsePayload(const QJsonObject &payload,
                                                               QString *errorOut) const
{
    const auto decoded = decode(payload, errorOut);
    if (!decoded.has_value()) {
        return std::nullopt;
    }
    return ParsedEvent{
        buildSummaryTitle(*decoded),
        buildSummaryBody(*decoded),
        buildNotificationBigText(*decoded),
        decoded->status == BackupStatus::Failed,
    };
}

QString BackupReportEventSpec::backupStatusKey(BackupStatus status)
{
    switch (status) {
    case BackupStatus::Success:
        return QStringLiteral("success");
    case BackupStatus::Failed:
        return QStringLiteral("failed");
    case BackupStatus::Partial:
        return QStringLiteral("partial");
    }
    return QStringLiteral("success");
}

QString BackupReportEventSpec::backupTaskStatusKey(BackupTaskStatus status)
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

QString BackupReportEventSpec::statusLabel(BackupStatus status)
{
    switch (status) {
    case BackupStatus::Success:
        return QStringLiteral("备份成功");
    case BackupStatus::Partial:
        return QStringLiteral("部分失败");
    case BackupStatus::Failed:
        return QStringLiteral("备份失败");
    }
    return QStringLiteral("备份成功");
}

QString BackupReportEventSpec::buildSummaryTitle(const BackupReportPayload &payload)
{
    const QString host = payload.host.trimmed();
    const QString label = statusLabel(payload.status);
    if (!host.isEmpty()) {
        return QStringLiteral("%1 · %2").arg(host, label);
    }
    return label;
}

QString BackupReportEventSpec::buildSummaryBody(const BackupReportPayload &payload)
{
    QString taskSummary;
    if (!payload.tasks.isEmpty()) {
        int okCount = 0;
        int failCount = 0;
        int skipCount = 0;
        for (const BackupTask &task : payload.tasks) {
            switch (task.status) {
            case BackupTaskStatus::Success:
                ++okCount;
                break;
            case BackupTaskStatus::Failed:
                ++failCount;
                break;
            case BackupTaskStatus::Skipped:
                ++skipCount;
                break;
            }
        }
        if (failCount == 0 && skipCount == 0) {
            taskSummary = QStringLiteral("%1 项全部成功").arg(okCount);
        } else {
            QStringList parts;
            if (okCount > 0) {
                parts.append(QStringLiteral("%1 成功").arg(okCount));
            }
            if (failCount > 0) {
                parts.append(QStringLiteral("%1 失败").arg(failCount));
            }
            if (skipCount > 0) {
                parts.append(QStringLiteral("%1 跳过").arg(skipCount));
            }
            taskSummary = parts.join(QStringLiteral(" · "));
        }
    } else if (payload.message.has_value()) {
        const QString trimmed = payload.message->trimmed();
        if (!trimmed.isEmpty()) {
            taskSummary = trimmed;
        }
    }

    const auto durationOpt = payload.effectiveDurationSecs();
    const QString duration = durationOpt.has_value()
        ? Formatters::formatDurationSecs(*durationOpt)
        : QString();

    if (!taskSummary.isEmpty() && !duration.isEmpty()) {
        return QStringLiteral("%1 · %2").arg(taskSummary, duration);
    }
    if (!taskSummary.isEmpty()) {
        return taskSummary;
    }
    if (!duration.isEmpty()) {
        return QStringLiteral("耗时 %1").arg(duration);
    }
    return statusLabel(payload.status);
}

QString BackupReportEventSpec::buildNotificationBigText(const BackupReportPayload &payload)
{
    QString out = buildSummaryBody(payload);
    if (!payload.tasks.isEmpty() && payload.message.has_value()) {
        const QString msg = payload.message->trimmed();
        if (!msg.isEmpty()) {
            out.append(QLatin1Char('\n'));
            out.append(msg);
        }
    }

    for (const BackupTask &task : payload.tasks) {
        out.append(QLatin1Char('\n'));
        QString prefix;
        switch (task.status) {
        case BackupTaskStatus::Success:
            prefix = QStringLiteral("✓");
            break;
        case BackupTaskStatus::Failed:
            prefix = QStringLiteral("✗");
            break;
        case BackupTaskStatus::Skipped:
            prefix = QStringLiteral("–");
            break;
        }
        out.append(prefix);
        out.append(QLatin1Char(' '));
        out.append(task.name);
        if (task.durationSecs.has_value()) {
            out.append(QStringLiteral(" (%1)").arg(Formatters::formatDurationSecs(*task.durationSecs)));
        }
        if (task.message.has_value()) {
            const QString tMsg = task.message->trimmed();
            if (!tMsg.isEmpty()) {
                out.append(QStringLiteral(" · %1").arg(tMsg));
            }
        }
    }

    return out;
}

} // namespace EventPush
