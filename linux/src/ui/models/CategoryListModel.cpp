// SPDX-FileCopyrightText: 2026 skyone-wzw
// SPDX-License-Identifier: AGPL-3.0-only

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
                                     const QHash<int, QString> &paneSources,
                                     QObject *parent)
    : QAbstractListModel(parent)
    , m_registry(registry)
    , m_repository(repository)
    , m_preferences(preferences)
    , m_paneSources(paneSources)
{
    if (m_repository) {
        connect(m_repository, &MessageRepository::messagesChanged, this, [this](int) {
            reload();
        });
    }
    if (m_preferences) {
        connect(m_preferences,
                &AppPreferences::typeNotifyEnabledChanged,
                this,
                [this](int, bool) {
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
    case TypeIdRole:
        return item.typeId;
    case DisplayNameRole:
        return item.displayName;
    case IconNameRole:
        return item.iconName;
    case PaneSourceRole:
        return item.paneSource;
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
        {TypeIdRole, "typeId"},
        {DisplayNameRole, "displayName"},
        {IconNameRole, "iconName"},
        {PaneSourceRole, "paneSource"},
        {TotalCountRole, "totalCount"},
        {UnreadCountRole, "unreadCount"},
        {LatestPreviewRole, "latestPreview"},
        {LatestTimeTextRole, "latestTimeText"},
        {NotifyEnabledRole, "notifyEnabled"},
    };
}

void CategoryListModel::reload()
{
    QHash<int, TypeSummary> byType;
    if (m_repository) {
        const auto summaries = m_repository->listTypeSummaries();
        for (const TypeSummary &s : summaries) {
            byType.insert(s.type, s);
        }
    }

    QList<CategoryItem> next;
    if (m_registry) {
        const auto specs = m_registry->allSpecs();
        next.reserve(specs.size());
        for (EventTypeSpec *spec : specs) {
            if (!spec) {
                continue;
            }
            CategoryItem item;
            item.typeId = spec->typeId();
            item.displayName = spec->displayName();
            item.iconName = spec->iconName();
            item.paneSource = m_paneSources.value(item.typeId);
            item.notifyEnabled = !m_preferences || m_preferences->isTypeNotifyEnabled(item.typeId);

            const auto it = byType.constFind(item.typeId);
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

    bool sameStructure = (next.size() == m_items.size());
    for (int i = 0; sameStructure && i < next.size(); ++i) {
        if (next.at(i).typeId != m_items.at(i).typeId
            || next.at(i).paneSource != m_items.at(i).paneSource) {
            sameStructure = false;
        }
    }

    if (sameStructure) {
        for (int i = 0; i < next.size(); ++i) {
            const CategoryItem &oldItem = m_items.at(i);
            const CategoryItem &newItem = next.at(i);
            if (oldItem.displayName != newItem.displayName
                || oldItem.iconName != newItem.iconName
                || oldItem.totalCount != newItem.totalCount
                || oldItem.unreadCount != newItem.unreadCount
                || oldItem.latestPreview != newItem.latestPreview
                || oldItem.latestTimeText != newItem.latestTimeText
                || oldItem.notifyEnabled != newItem.notifyEnabled) {
                m_items[i] = newItem;
                const QModelIndex idx = index(i);
                Q_EMIT dataChanged(idx, idx);
            }
        }
        return;
    }

    beginResetModel();
    m_items = std::move(next);
    endResetModel();
}

} // namespace EventPush
