#include "ui/models/BackupReportListModel.h"

#include "data/db/MessageRepository.h"
#include "events/BackupReportEventHandler.h"
#include "events/EventEnvelope.h"
#include "ui/common/Formatters.h"

#include <QVariantMap>

namespace EventPush {
namespace {

QString buildCopyText(const MessageRecord &entity, const BackupReportPayload &payload)
{
    QString out = BackupReportEventHandler::buildSummaryTitle(payload);
    out.append(QLatin1Char('\n'));
    out.append(BackupReportEventHandler::buildNotificationBigText(payload));
    const auto range = Formatters::formatTimeRange(payload.startedAt, payload.finishedAt);
    if (range.has_value()) {
        out.append(QStringLiteral("\n时间：%1").arg(*range));
    }
    if (entity.source.has_value() && !entity.source->trimmed().isEmpty()) {
        out.append(QStringLiteral("\n来源：%1").arg(*entity.source));
    }
    return out;
}

} // namespace

BackupReportListModel::BackupReportListModel(MessageRepository *repository, QObject *parent)
    : QAbstractListModel(parent)
    , m_repository(repository)
{
    if (m_repository) {
        connect(m_repository, &MessageRepository::messagesChanged, this, [this](const QString &type) {
            if (type.isEmpty() || type == QString::fromLatin1(BackupReportEventHandler::kTypeKey)) {
                reload();
            }
        });
    }
    reload();
}

int BackupReportListModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_filteredItems.size();
}

QVariant BackupReportListModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= m_filteredItems.size()) {
        return {};
    }
    const BackupReportItem &item = m_filteredItems.at(index.row());
    switch (role) {
    case IdRole:
        return item.id;
    case IsReadRole:
        return item.isRead;
    case HasParsedPayloadRole:
        return item.hasParsedPayload;
    case StatusRole:
        return item.status;
    case StatusLabelRole:
        return item.statusLabel;
    case HostRole:
        return item.host;
    case DurationTextRole:
        return item.durationText;
    case OkCountRole:
        return item.okCount;
    case FailCountRole:
        return item.failCount;
    case SkipCountRole:
        return item.skipCount;
    case TaskCountRole:
        return item.taskCount;
    case TopMessageRole:
        return item.topMessage;
    case TasksRole:
        return item.tasks;
    case TimeRangeTextRole:
        return item.timeRangeText;
    case SourceRole:
        return item.source;
    case CreatedAtTextRole:
        return item.createdAtText;
    case FallbackTitleRole:
        return item.fallbackTitle;
    case FallbackBodyRole:
        return item.fallbackBody;
    case CopyTextRole:
        return item.copyText;
    default:
        return {};
    }
}

QHash<int, QByteArray> BackupReportListModel::roleNames() const
{
    return {
        {IdRole, "id"},
        {IsReadRole, "isRead"},
        {HasParsedPayloadRole, "hasParsedPayload"},
        {StatusRole, "status"},
        {StatusLabelRole, "statusLabel"},
        {HostRole, "host"},
        {DurationTextRole, "durationText"},
        {OkCountRole, "okCount"},
        {FailCountRole, "failCount"},
        {SkipCountRole, "skipCount"},
        {TaskCountRole, "taskCount"},
        {TopMessageRole, "topMessage"},
        {TasksRole, "tasks"},
        {TimeRangeTextRole, "timeRangeText"},
        {SourceRole, "source"},
        {CreatedAtTextRole, "createdAtText"},
        {FallbackTitleRole, "fallbackTitle"},
        {FallbackBodyRole, "fallbackBody"},
        {CopyTextRole, "copyText"},
    };
}

void BackupReportListModel::setFilter(int filter)
{
    if (m_filter == filter) {
        return;
    }
    m_filter = filter;
    applyFilter();
    Q_EMIT filterChanged();
}

int BackupReportListModel::indexOfId(const QString &id) const
{
    for (int i = 0; i < m_filteredItems.size(); ++i) {
        if (m_filteredItems.at(i).id == id) {
            return i;
        }
    }
    return -1;
}

void BackupReportListModel::reload()
{
    QList<BackupReportItem> nextAll;
    int issues = 0;

    if (m_repository) {
        const auto records = m_repository->listByType(
            QString::fromLatin1(BackupReportEventHandler::kTypeKey));
        nextAll.reserve(records.size());

        for (const MessageRecord &rec : records) {
            BackupReportItem item;
            item.id = rec.id;
            item.isRead = rec.isRead;
            item.source = rec.source.value_or(QString());
            item.createdAtText = Formatters::formatTimestamp(rec.createdAt);
            item.fallbackTitle = rec.title.trimmed().isEmpty()
                ? QStringLiteral("备份通知")
                : rec.title;
            item.fallbackBody = rec.body;
            item.copyText = QStringLiteral("%1\n%2").arg(item.fallbackTitle, item.fallbackBody);

            const auto payloadOpt = EventJson::decodeBackupReportPayloadJson(rec.rawPayloadJson);
            if (payloadOpt.has_value()) {
                const BackupReportPayload &p = *payloadOpt;
                item.hasParsedPayload = true;
                item.status = EventJson::backupStatusKey(p.status);
                item.statusLabel = BackupReportEventHandler::statusLabel(p.status);
                item.host = p.host;
                const auto durOpt = p.effectiveDurationSecs();
                if (durOpt.has_value()) {
                    item.durationText = Formatters::formatDurationSecs(*durOpt);
                }
                item.topMessage = p.message.value_or(QString()).trimmed();
                item.timeRangeText = Formatters::formatTimeRange(p.startedAt, p.finishedAt)
                    .value_or(QString());
                item.taskCount = p.tasks.size();
                for (const BackupTask &task : p.tasks) {
                    switch (task.status) {
                    case BackupTaskStatus::Success:
                        ++item.okCount;
                        break;
                    case BackupTaskStatus::Failed:
                        ++item.failCount;
                        break;
                    case BackupTaskStatus::Skipped:
                        ++item.skipCount;
                        break;
                    }
                    QVariantMap taskMap;
                    taskMap.insert(QStringLiteral("name"), task.name);
                    taskMap.insert(QStringLiteral("status"), EventJson::backupTaskStatusKey(task.status));
                    taskMap.insert(QStringLiteral("durationText"),
                                   task.durationSecs.has_value()
                                       ? Formatters::formatDurationSecs(*task.durationSecs)
                                       : QString());
                    taskMap.insert(QStringLiteral("message"),
                                   task.message.value_or(QString()).trimmed());
                    item.tasks.append(taskMap);
                }
                item.copyText = buildCopyText(rec, p);

                if (p.status == BackupStatus::Failed || p.status == BackupStatus::Partial) {
                    ++issues;
                }
            }

            nextAll.append(std::move(item));
        }
    }

    m_allItems = std::move(nextAll);
    m_issueCount = issues;
    applyFilter();
    Q_EMIT countsChanged();
}

void BackupReportListModel::applyFilter()
{
    QList<BackupReportItem> nextFiltered;
    nextFiltered.reserve(m_allItems.size());

    for (const BackupReportItem &item : m_allItems) {
        bool match = true;
        if (m_filter == Success) {
            match = item.hasParsedPayload && item.status == QStringLiteral("success");
        } else if (m_filter == Issues) {
            match = !item.hasParsedPayload || item.status != QStringLiteral("success");
        }
        if (match) {
            nextFiltered.append(item);
        }
    }

    beginResetModel();
    m_filteredItems = std::move(nextFiltered);
    endResetModel();
    Q_EMIT countChanged();
}

} // namespace EventPush
