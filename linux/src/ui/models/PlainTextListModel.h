// SPDX-FileCopyrightText: 2026 skyone-wzw
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <QAbstractListModel>
#include <QList>
#include <QString>

namespace EventPush {

class MessageRepository;

struct PlainTextItem {
    QString id;
    QString title;
    QString body;
    QString source;
    QString createdAtText;
    bool isRead = false;
    QString copyText;
};

class PlainTextListModel : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)
    Q_PROPERTY(bool hasUnread READ hasUnread NOTIFY countChanged)
public:
    enum Roles {
        IdRole = Qt::UserRole + 1,
        TitleRole,
        BodyRole,
        SourceRole,
        CreatedAtTextRole,
        IsReadRole,
        CopyTextRole,
    };

    explicit PlainTextListModel(MessageRepository *repository, QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    bool hasUnread() const;
    Q_INVOKABLE int indexOfId(const QString &id) const;
    void reload();

Q_SIGNALS:
    void countChanged();

private:
    MessageRepository *m_repository = nullptr;
    QList<PlainTextItem> m_items;
};

} // namespace EventPush
