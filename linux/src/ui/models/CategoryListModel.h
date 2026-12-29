#pragma once

#include <QAbstractListModel>
#include <QList>
#include <QString>

namespace EventPush {

class EventTypeRegistry;
class MessageRepository;
class AppPreferences;

struct CategoryItem {
    QString typeKey;
    QString displayName;
    QString iconName;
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
        TypeKeyRole = Qt::UserRole + 1,
        DisplayNameRole,
        IconNameRole,
        TotalCountRole,
        UnreadCountRole,
        LatestPreviewRole,
        LatestTimeTextRole,
        NotifyEnabledRole,
    };

    CategoryListModel(EventTypeRegistry *registry,
                      MessageRepository *repository,
                      AppPreferences *preferences,
                      QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    void reload();

private:
    EventTypeRegistry *m_registry = nullptr;
    MessageRepository *m_repository = nullptr;
    AppPreferences *m_preferences = nullptr;
    QList<CategoryItem> m_items;
};

} // namespace EventPush
