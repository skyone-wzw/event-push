// SPDX-FileCopyrightText: 2026 skyone-wzw
// SPDX-License-Identifier: AGPL-3.0-only

#include "ui/models/PlainTextListModel.h"

#include "data/db/MessageRepository.h"
#include "events/types/PlainTextEventSpec.h"
#include "ui/common/Formatters.h"

#include <algorithm>

namespace EventPush {

PlainTextListModel::PlainTextListModel(MessageRepository *repository, QObject *parent)
    : QAbstractListModel(parent)
    , m_repository(repository)
{
    if (m_repository) {
        connect(m_repository, &MessageRepository::messagesChanged, this, [this](int type) {
            if (type == 0 || type == PlainTextEventSpec::kTypeId) {
                reload();
            }
        });
    }
    reload();
}

int PlainTextListModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_items.size();
}

QVariant PlainTextListModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= m_items.size()) {
        return {};
    }
    const PlainTextItem &item = m_items.at(index.row());
    switch (role) {
    case IdRole:
        return item.id;
    case TitleRole:
        return item.title;
    case BodyRole:
        return item.body;
    case SourceRole:
        return item.source;
    case CreatedAtTextRole:
        return item.createdAtText;
    case IsReadRole:
        return item.isRead;
    case CopyTextRole:
        return item.copyText;
    default:
        return {};
    }
}

QHash<int, QByteArray> PlainTextListModel::roleNames() const
{
    return {
        {IdRole, "id"},
        {TitleRole, "title"},
        {BodyRole, "body"},
        {SourceRole, "source"},
        {CreatedAtTextRole, "createdAtText"},
        {IsReadRole, "isRead"},
        {CopyTextRole, "copyText"},
    };
}

bool PlainTextListModel::hasUnread() const
{
    return std::any_of(m_items.cbegin(), m_items.cend(), [](const auto &item) {
        return !item.isRead;
    });
}

int PlainTextListModel::indexOfId(const QString &id) const
{
    for (int i = 0; i < m_items.size(); ++i) {
        if (m_items.at(i).id == id) {
            return i;
        }
    }
    return -1;
}

void PlainTextListModel::reload()
{
    QList<PlainTextItem> next;
    if (m_repository) {
        const auto records = m_repository->listByType(PlainTextEventSpec::kTypeId);
        next.reserve(records.size());
        for (const MessageRecord &rec : records) {
            PlainTextItem item;
            item.id = rec.id;
            item.title = rec.title.trimmed().isEmpty() ? QStringLiteral("无标题") : rec.title;
            item.body = rec.body;
            item.source = rec.source.value_or(QString());
            item.createdAtText = Formatters::formatTimestamp(rec.createdAt);
            item.isRead = rec.isRead;
            if (!rec.title.trimmed().isEmpty()) {
                item.copyText = QStringLiteral("%1\n%2").arg(rec.title, rec.body);
            } else {
                item.copyText = rec.body;
            }
            next.append(std::move(item));
        }
    }

    beginResetModel();
    m_items = std::move(next);
    endResetModel();
    Q_EMIT countChanged();
}

} // namespace EventPush
