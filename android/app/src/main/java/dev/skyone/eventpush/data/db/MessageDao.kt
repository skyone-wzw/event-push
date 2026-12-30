// SPDX-FileCopyrightText: 2026 skyone-wzw
// SPDX-License-Identifier: AGPL-3.0-only

package dev.skyone.eventpush.data.db

import androidx.room.Dao
import androidx.room.Insert
import androidx.room.OnConflictStrategy
import androidx.room.Query
import kotlinx.coroutines.flow.Flow

@Dao
interface MessageDao {
    @Query("SELECT * FROM messages WHERE type = :type ORDER BY createdAt DESC, receivedAt DESC")
    fun observeByType(type: Int): Flow<List<MessageEntity>>

    @Query(
        """
        SELECT
            m.type AS type,
            COUNT(*) AS totalCount,
            SUM(CASE WHEN m.isRead = 0 THEN 1 ELSE 0 END) AS unreadCount,
            (
                SELECT m2.title FROM messages m2
                WHERE m2.type = m.type
                ORDER BY m2.createdAt DESC, m2.receivedAt DESC
                LIMIT 1
            ) AS latestTitle,
            (
                SELECT m2.body FROM messages m2
                WHERE m2.type = m.type
                ORDER BY m2.createdAt DESC, m2.receivedAt DESC
                LIMIT 1
            ) AS latestBody,
            MAX(m.createdAt) AS latestCreatedAt
        FROM messages m
        GROUP BY m.type
        """,
    )
    fun observeTypeSummaries(): Flow<List<TypeSummary>>

    @Insert(onConflict = OnConflictStrategy.IGNORE)
    suspend fun insertIgnore(entity: MessageEntity): Long

    @Query("UPDATE messages SET isRead = 1 WHERE id = :id")
    suspend fun markAsRead(id: String)

    @Query("UPDATE messages SET isRead = 1 WHERE type = :type AND isRead = 0")
    suspend fun markAllReadByType(type: Int)

    @Query("DELETE FROM messages WHERE id = :id")
    suspend fun deleteById(id: String)

    @Query("DELETE FROM messages WHERE type = :type")
    suspend fun deleteAllByType(type: Int)

    @Query("DELETE FROM messages WHERE receivedAt < :cutoffMs")
    suspend fun deleteOlderThan(cutoffMs: Long): Int
}
