// SPDX-FileCopyrightText: 2026 skyone-wzw
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <QAbstractListModel>
#include <QHash>
#include <QList>
#include <QString>

namespace EventPush {

class EventTypeRegistry;
class MessageRepository;
class AppPreferences;

struct CategoryItem {
    int typeId = 0;
    QString displayName;
    QString iconName;
    QString paneSource;
    int totalCount = 0;
    int unreadCount = 0;
    QString latestPreview;
    QString latestTimeText;
    bool notifyEnabled = true;
};

class CategoryListModel : public QAbstractListModel
{
    Q_OBJECT
public:
    enum Roles {
        TypeIdRole = Qt::UserRole + 1,
        DisplayNameRole,
        IconNameRole,
        PaneSourceRole,
        TotalCountRole,
        UnreadCountRole,
        LatestPreviewRole,
        LatestTimeTextRole,
        NotifyEnabledRole,
    };

    CategoryListModel(EventTypeRegistry *registry,
                      MessageRepository *repository,
                      AppPreferences *preferences,
                      const QHash<int, QString> &paneSources,
                      QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    void reload();

private:
    EventTypeRegistry *m_registry = nullptr;
    MessageRepository *m_repository = nullptr;
    AppPreferences *m_preferences = nullptr;
    QHash<int, QString> m_paneSources;
    QList<CategoryItem> m_items;
};

} // namespace EventPush
