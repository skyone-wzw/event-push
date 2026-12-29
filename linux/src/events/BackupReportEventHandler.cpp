#include "events/BackupReportEventHandler.h"

#include "data/db/MessageRepository.h"
#include "data/db/RetentionCleaner.h"
#include "data/prefs/AppPreferences.h"
#include "ui/common/Formatters.h"

#include <QDateTime>
#include <QJsonDocument>
#include <QStringList>

namespace EventPush {

BackupReportEventHandler::BackupReportEventHandler(MessageRepository *repository,
                                                   RetentionCleaner *retentionCleaner,
                                                   AppPreferences *preferences,
                                                   NotificationSink *notificationSink)
    : m_repository(repository)
    , m_retentionCleaner(retentionCleaner)
    , m_preferences(preferences)
    , m_notificationSink(notificationSink)
{
}

QString BackupReportEventHandler::typeKey() const
{
    return QString::fromLatin1(kTypeKey);
}

QString BackupReportEventHandler::displayName() const
{
    return QStringLiteral("备份通知");
}

QString BackupReportEventHandler::iconName() const
{
    return QStringLiteral("drive-harddisk");
}

bool BackupReportEventHandler::handleIncoming(const RawEventEnvelope &envelope, QString *errorOut)
{
    const auto payloadOpt = EventJson::decodeBackupReportPayload(envelope, errorOut);
    if (!payloadOpt.has_value()) {
        return false;
    }

    const qint64 nowMs = QDateTime::currentMSecsSinceEpoch();
    const QString title = buildSummaryTitle(*payloadOpt);
    const QString body = buildSummaryBody(*payloadOpt);

    MessageRecord record;
    record.id = envelope.id;
    record.type = typeKey();
    record.title = title;
    record.body = body;
    record.source = envelope.source;
    record.rawPayloadJson = QString::fromUtf8(
        QJsonDocument(envelope.payload).toJson(QJsonDocument::Compact));
    record.createdAt = envelope.timestamp;
    record.receivedAt = nowMs;
    record.isRead = false;

    const bool inserted = m_repository && m_repository->insertIgnore(record);
    if (m_retentionCleaner) {
        m_retentionCleaner->cleanupIfNeeded(nowMs);
    }

    if (inserted
        && m_notificationSink
        && (!m_preferences || m_preferences->isTypeNotifyEnabled(typeKey()))) {
        m_notificationSink->showEventNotification(
            typeKey(),
            envelope.id,
            title,
            buildNotificationBigText(*payloadOpt),
            envelope.source,
            payloadOpt->status == BackupStatus::Failed);
    }

    return true;
}

QString BackupReportEventHandler::statusLabel(BackupStatus status)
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

QString BackupReportEventHandler::buildSummaryTitle(const BackupReportPayload &payload)
{
    const QString host = payload.host.trimmed();
    const QString label = statusLabel(payload.status);
    if (!host.isEmpty()) {
        return QStringLiteral("%1 · %2").arg(host, label);
    }
    return label;
}

QString BackupReportEventHandler::buildSummaryBody(const BackupReportPayload &payload)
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

QString BackupReportEventHandler::buildNotificationBigText(const BackupReportPayload &payload)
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
