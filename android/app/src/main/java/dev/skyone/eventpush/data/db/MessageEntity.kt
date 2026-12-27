package dev.skyone.eventpush.data.db

import androidx.room.Entity
import androidx.room.Index
import androidx.room.PrimaryKey

@Entity(
    tableName = "messages",
    indices = [
        Index(value = ["type"]),
        Index(value = ["createdAt"]),
        Index(value = ["receivedAt"]),
    ],
)
data class MessageEntity(
    @PrimaryKey val id: String,
    val type: String,
    val title: String,
    val body: String,
    val source: String?,
    val rawPayloadJson: String,
    val createdAt: Long,
    val receivedAt: Long,
    val isRead: Boolean = false,
)

data class TypeSummary(
    val type: String,
    val totalCount: Int,
    val unreadCount: Int,
    val latestTitle: String?,
    val latestBody: String?,
    val latestCreatedAt: Long?,
)
