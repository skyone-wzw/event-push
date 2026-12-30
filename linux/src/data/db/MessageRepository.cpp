// SPDX-FileCopyrightText: 2026 skyone-wzw
// SPDX-License-Identifier: AGPL-3.0-only

#include "data/db/MessageRepository.h"

#include <QDir>
#include <QFile>
#include <QFileDevice>
#include <QFileInfo>
#include <QLoggingCategory>
#include <QSqlError>
#include <QSqlQuery>
#include <QUuid>
#include <QVariant>

namespace EventPush {
namespace {

void restrictDbPermissions(const QString &dbPath)
{
    if (dbPath == QStringLiteral(":memory:") || dbPath.isEmpty()) {
        return;
    }
    const QFileInfo fi(dbPath);
    const QString dirPath = fi.absolutePath();
    QDir().mkpath(dirPath);
    QFile::setPermissions(dirPath,
                          QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    const QStringList candidates = {
        dbPath,
        dbPath + QStringLiteral("-wal"),
        dbPath + QStringLiteral("-shm"),
    };
    for (const QString &path : candidates) {
        if (QFile::exists(path)) {
            QFile::setPermissions(path, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
        }
    }
}

} // namespace

MessageRepository::MessageRepository(const QString &dbPath, QObject *parent)
    : QObject(parent)
    , m_connectionName(QStringLiteral("eventpush_%1").arg(QUuid::createUuid().toString(QUuid::Id128)))
{
    if (dbPath != QStringLiteral(":memory:")) {
        const QFileInfo fi(dbPath);
        const QString dirPath = fi.absolutePath();
        QDir().mkpath(dirPath);
        QFile::setPermissions(
            dirPath, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    }

    m_db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), m_connectionName);
    m_db.setDatabaseName(dbPath);
    if (!m_db.open()) {
        qWarning("Failed to open SQLite database at %s: %s",
                 qPrintable(dbPath),
                 qPrintable(m_db.lastError().text()));
        return;
    }

    if (!initSchema()) {
        qWarning("Failed to initialize SQLite schema: %s",
                 qPrintable(m_db.lastError().text()));
    }

    restrictDbPermissions(dbPath);
}

MessageRepository::~MessageRepository()
{
    if (m_db.isOpen()) {
        m_db.close();
    }
    m_db = QSqlDatabase();
    QSqlDatabase::removeDatabase(m_connectionName);
}

bool MessageRepository::isOpen() const
{
    return m_db.isOpen();
}

bool MessageRepository::initSchema()
{
    QSqlQuery query(m_db);
    const QStringList statements = {
        QStringLiteral("PRAGMA journal_mode=WAL;"),
        QStringLiteral(
            "CREATE TABLE IF NOT EXISTS messages ("
            "  id TEXT PRIMARY KEY NOT NULL,"
            "  type INTEGER NOT NULL,"
            "  title TEXT NOT NULL,"
            "  body TEXT NOT NULL,"
            "  source TEXT,"
            "  payload TEXT NOT NULL,"
            "  createdAt INTEGER NOT NULL,"
            "  receivedAt INTEGER NOT NULL,"
            "  isRead INTEGER NOT NULL DEFAULT 0"
            ");"),
        QStringLiteral(
            "CREATE INDEX IF NOT EXISTS idx_messages_type_created "
            "ON messages(type, createdAt DESC, receivedAt DESC);"),
        QStringLiteral(
            "CREATE INDEX IF NOT EXISTS idx_messages_received ON messages(receivedAt);"),
    };

    for (const QString &sql : statements) {
        if (!query.exec(sql)) {
            qWarning("SQLite schema statement failed (%s): %s",
                     qPrintable(sql),
                     qPrintable(query.lastError().text()));
            return false;
        }
    }
    return true;
}

QList<MessageRecord> MessageRepository::listByType(int type) const
{
    QList<MessageRecord> results;
    if (!m_db.isOpen()) {
        return results;
    }

    QSqlQuery query(m_db);
    query.prepare(QStringLiteral(
        "SELECT id, type, title, body, source, payload, createdAt, receivedAt, isRead "
        "FROM messages "
        "WHERE type = :type "
        "ORDER BY createdAt DESC, receivedAt DESC"));
    query.bindValue(QStringLiteral(":type"), type);
    if (!query.exec()) {
        qWarning("listByType failed: %s", qPrintable(query.lastError().text()));
        return results;
    }

    while (query.next()) {
        MessageRecord rec;
        rec.id = query.value(0).toString();
        rec.type = query.value(1).toInt();
        rec.title = query.value(2).toString();
        rec.body = query.value(3).toString();
        const QVariant sourceVar = query.value(4);
        if (!sourceVar.isNull()) {
            rec.source = sourceVar.toString();
        }
        rec.payload = query.value(5).toString();
        rec.createdAt = query.value(6).toLongLong();
        rec.receivedAt = query.value(7).toLongLong();
        rec.isRead = query.value(8).toInt() != 0;
        results.append(std::move(rec));
    }
    return results;
}

QList<TypeSummary> MessageRepository::listTypeSummaries() const
{
    QList<TypeSummary> results;
    if (!m_db.isOpen()) {
        return results;
    }

    QSqlQuery query(m_db);
    const QString sql = QStringLiteral(
        "SELECT "
        "  m.type AS type, "
        "  COUNT(*) AS totalCount, "
        "  SUM(CASE WHEN m.isRead = 0 THEN 1 ELSE 0 END) AS unreadCount, "
        "  ("
        "    SELECT m2.title FROM messages m2 "
        "    WHERE m2.type = m.type "
        "    ORDER BY m2.createdAt DESC, m2.receivedAt DESC "
        "    LIMIT 1"
        "  ) AS latestTitle, "
        "  ("
        "    SELECT m2.body FROM messages m2 "
        "    WHERE m2.type = m.type "
        "    ORDER BY m2.createdAt DESC, m2.receivedAt DESC "
        "    LIMIT 1"
        "  ) AS latestBody, "
        "  MAX(m.createdAt) AS latestCreatedAt "
        "FROM messages m "
        "GROUP BY m.type");

    if (!query.exec(sql)) {
        qWarning("listTypeSummaries failed: %s", qPrintable(query.lastError().text()));
        return results;
    }

    while (query.next()) {
        TypeSummary summary;
        summary.type = query.value(0).toInt();
        summary.totalCount = query.value(1).toInt();
        summary.unreadCount = query.value(2).toInt();
        summary.latestTitle = query.value(3).toString();
        summary.latestBody = query.value(4).toString();
        const QVariant tsVar = query.value(5);
        if (!tsVar.isNull()) {
            summary.latestCreatedAt = tsVar.toLongLong();
        }
        results.append(std::move(summary));
    }
    return results;
}

int MessageRepository::totalUnreadCount() const
{
    if (!m_db.isOpen()) {
        return 0;
    }
    QSqlQuery query(m_db);
    if (!query.exec(QStringLiteral("SELECT COUNT(*) FROM messages WHERE isRead = 0"))) {
        return 0;
    }
    if (query.next()) {
        return query.value(0).toInt();
    }
    return 0;
}

bool MessageRepository::insertIgnore(const MessageRecord &record)
{
    if (!m_db.isOpen()) {
        return false;
    }

    QSqlQuery query(m_db);
    query.prepare(QStringLiteral(
        "INSERT OR IGNORE INTO messages "
        "(id, type, title, body, source, payload, createdAt, receivedAt, isRead) "
        "VALUES (:id, :type, :title, :body, :source, :payload, :createdAt, :receivedAt, :isRead)"));
    query.bindValue(QStringLiteral(":id"), record.id);
    query.bindValue(QStringLiteral(":type"), record.type);
    query.bindValue(QStringLiteral(":title"), record.title);
    query.bindValue(QStringLiteral(":body"), record.body);
    if (record.source.has_value()) {
        query.bindValue(QStringLiteral(":source"), *record.source);
    } else {
        query.bindValue(QStringLiteral(":source"), QVariant(QMetaType(QMetaType::QString)));
    }
    query.bindValue(QStringLiteral(":payload"), record.payload);
    query.bindValue(QStringLiteral(":createdAt"), record.createdAt);
    query.bindValue(QStringLiteral(":receivedAt"), record.receivedAt);
    query.bindValue(QStringLiteral(":isRead"), record.isRead ? 1 : 0);

    if (!query.exec()) {
        qWarning("insertIgnore failed: %s", qPrintable(query.lastError().text()));
        return false;
    }

    const bool inserted = query.numRowsAffected() > 0;
    if (inserted) {
        Q_EMIT messagesChanged(record.type);
    }
    return inserted;
}

bool MessageRepository::markAsRead(const QString &id)
{
    if (!m_db.isOpen()) {
        return false;
    }

    int type = 0;
    {
        QSqlQuery find(m_db);
        find.prepare(QStringLiteral("SELECT type FROM messages WHERE id = :id AND isRead = 0"));
        find.bindValue(QStringLiteral(":id"), id);
        if (!find.exec() || !find.next()) {
            return false;
        }
        type = find.value(0).toInt();
    }

    QSqlQuery query(m_db);
    query.prepare(QStringLiteral("UPDATE messages SET isRead = 1 WHERE id = :id"));
    query.bindValue(QStringLiteral(":id"), id);
    if (!query.exec()) {
        qWarning("markAsRead failed: %s", qPrintable(query.lastError().text()));
        return false;
    }
    const bool updated = query.numRowsAffected() > 0;
    if (updated) {
        Q_EMIT messagesChanged(type);
    }
    return updated;
}

int MessageRepository::markAllReadByType(int type)
{
    if (!m_db.isOpen()) {
        return 0;
    }
    QSqlQuery query(m_db);
    query.prepare(QStringLiteral("UPDATE messages SET isRead = 1 WHERE type = :type AND isRead = 0"));
    query.bindValue(QStringLiteral(":type"), type);
    if (!query.exec()) {
        qWarning("markAllReadByType failed: %s", qPrintable(query.lastError().text()));
        return 0;
    }
    const int affected = query.numRowsAffected();
    if (affected > 0) {
        Q_EMIT messagesChanged(type);
    }
    return affected;
}

bool MessageRepository::deleteById(const QString &id)
{
    if (!m_db.isOpen()) {
        return false;
    }

    int type = 0;
    {
        QSqlQuery find(m_db);
        find.prepare(QStringLiteral("SELECT type FROM messages WHERE id = :id"));
        find.bindValue(QStringLiteral(":id"), id);
        if (!find.exec() || !find.next()) {
            return false;
        }
        type = find.value(0).toInt();
    }

    QSqlQuery query(m_db);
    query.prepare(QStringLiteral("DELETE FROM messages WHERE id = :id"));
    query.bindValue(QStringLiteral(":id"), id);
    if (!query.exec()) {
        qWarning("deleteById failed: %s", qPrintable(query.lastError().text()));
        return false;
    }
    const bool deleted = query.numRowsAffected() > 0;
    if (deleted) {
        Q_EMIT messagesChanged(type);
    }
    return deleted;
}

int MessageRepository::deleteAllByType(int type)
{
    if (!m_db.isOpen()) {
        return 0;
    }
    QSqlQuery query(m_db);
    query.prepare(QStringLiteral("DELETE FROM messages WHERE type = :type"));
    query.bindValue(QStringLiteral(":type"), type);
    if (!query.exec()) {
        qWarning("deleteAllByType failed: %s", qPrintable(query.lastError().text()));
        return 0;
    }
    const int affected = query.numRowsAffected();
    if (affected > 0) {
        Q_EMIT messagesChanged(type);
    }
    return affected;
}

int MessageRepository::deleteOlderThan(qint64 cutoffMs)
{
    if (!m_db.isOpen()) {
        return 0;
    }
    QSqlQuery query(m_db);
    query.prepare(QStringLiteral("DELETE FROM messages WHERE receivedAt < :cutoffMs"));
    query.bindValue(QStringLiteral(":cutoffMs"), cutoffMs);
    if (!query.exec()) {
        qWarning("deleteOlderThan failed: %s", qPrintable(query.lastError().text()));
        return 0;
    }
    const int affected = query.numRowsAffected();
    if (affected > 0) {
        Q_EMIT messagesChanged(0);
    }
    return affected;
}

} // namespace EventPush
