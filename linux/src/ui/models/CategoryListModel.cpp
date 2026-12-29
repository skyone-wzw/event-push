#include "ui/models/CategoryListModel.h"

#include "data/db/MessageRepository.h"
#include "data/prefs/AppPreferences.h"
#include "events/EventTypeRegistry.h"
#include "ui/common/Formatters.h"

#include <QHash>

namespace EventPush {

CategoryListModel::CategoryListModel(EventTypeRegistry *registry,
                                     MessageRepository *repository,
                                     AppPreferences *preferences,
                                     QObject *parent)
    : QAbstractListModel(parent)
    , m_registry(registry)
    , m_repository(repository)
    , m_preferences(preferences)
{
    if (m_repository) {
        connect(m_repository, &MessageRepository::messagesChanged, this, [this](const QString &) {
            reload();
        });
    }
    if (m_preferences) {
        connect(m_preferences,
                &AppPreferences::typeNotifyEnabledChanged,
                this,
                [this](const QString &, bool) {
                    reload();
                });
    }
    reload();
}

int CategoryListModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_items.size();
}

QVariant CategoryListModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= m_items.size()) {
        return {};
    }
    const CategoryItem &item = m_items.at(index.row());
    switch (role) {
    case TypeKeyRole:
        return item.typeKey;
    case DisplayNameRole:
        return item.displayName;
    case IconNameRole:
        return item.iconName;
    case TotalCountRole:
        return item.totalCount;
    case UnreadCountRole:
        return item.unreadCount;
    case LatestPreviewRole:
        return item.latestPreview;
    case LatestTimeTextRole:
        return item.latestTimeText;
    case NotifyEnabledRole:
        return item.notifyEnabled;
    default:
        return {};
    }
}

QHash<int, QByteArray> CategoryListModel::roleNames() const
{
    return {
        {TypeKeyRole, "typeKey"},
        {DisplayNameRole, "displayName"},
        {IconNameRole, "iconName"},
        {TotalCountRole, "totalCount"},
        {UnreadCountRole, "unreadCount"},
        {LatestPreviewRole, "latestPreview"},
        {LatestTimeTextRole, "latestTimeText"},
        {NotifyEnabledRole, "notifyEnabled"},
    };
}

void CategoryListModel::reload()
{
    QHash<QString, TypeSummary> byType;
    if (m_repository) {
        const auto summaries = m_repository->listTypeSummaries();
        for (const TypeSummary &s : summaries) {
            byType.insert(s.type, s);
        }
    }

    QList<CategoryItem> next;
    if (m_registry) {
        const auto handlers = m_registry->allHandlers();
        next.reserve(handlers.size());
        for (EventTypeHandler *handler : handlers) {
            if (!handler) {
                continue;
            }
            CategoryItem item;
            item.typeKey = handler->typeKey();
            item.displayName = handler->displayName();
            item.iconName = handler->iconName();
            item.notifyEnabled = !m_preferences || m_preferences->isTypeNotifyEnabled(item.typeKey);

            const auto it = byType.constFind(item.typeKey);
            if (it != byType.constEnd()) {
                item.totalCount = it->totalCount;
                item.unreadCount = it->unreadCount;
                const QString title = it->latestTitle.trimmed();
                const QString body = it->latestBody.trimmed();
                if (!title.isEmpty() && !body.isEmpty()) {
                    item.latestPreview = QStringLiteral("%1：%2").arg(title, body);
                } else if (!title.isEmpty()) {
                    item.latestPreview = title;
                } else {
                    item.latestPreview = body;
                }
                if (it->latestCreatedAt.has_value()) {
                    item.latestTimeText = Formatters::formatTimestamp(*it->latestCreatedAt);
                }
            }
            next.append(std::move(item));
        }
    }

    beginResetModel();
    m_items = std::move(next);
    endResetModel();
}

} // namespace EventPush
