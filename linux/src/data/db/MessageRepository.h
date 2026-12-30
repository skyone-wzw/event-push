// SPDX-FileCopyrightText: 2026 skyone-wzw
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "data/db/MessageEntity.h"

#include <QList>
#include <QObject>
#include <QSqlDatabase>
#include <QString>

namespace EventPush {

class MessageRepository : public QObject
{
    Q_OBJECT
public:
    explicit MessageRepository(const QString &dbPath, QObject *parent = nullptr);
    ~MessageRepository() override;

    bool isOpen() const;

    QList<MessageRecord> listByType(int type) const;
    QList<TypeSummary> listTypeSummaries() const;
    int totalUnreadCount() const;

    /**
     * Inserts a message with INSERT OR IGNORE semantics.
     * Returns true if a new row was inserted (not a duplicate).
     */
    bool insertIgnore(const MessageRecord &record);
    bool markAsRead(const QString &id);
    int markAllReadByType(int type);
    bool deleteById(const QString &id);
    int deleteAllByType(int type);
    int deleteOlderThan(qint64 cutoffMs);

Q_SIGNALS:
    /** Emitted when messages change. Type 0 means multiple types may have changed. */
    void messagesChanged(int type);

private:
    bool initSchema();

    QString m_connectionName;
    QSqlDatabase m_db;
};

} // namespace EventPush
