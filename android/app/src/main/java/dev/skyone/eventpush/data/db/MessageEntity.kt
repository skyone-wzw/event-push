// SPDX-FileCopyrightText: 2026 skyone-wzw
// SPDX-License-Identifier: AGPL-3.0-only

package dev.skyone.eventpush.data.db

import androidx.room.Entity
import androidx.room.Index
import androidx.room.PrimaryKey

@Entity(
    tableName = "messages",
    indices = [
        Index(value = ["type", "createdAt", "receivedAt"]),
        Index(value = ["receivedAt"]),
    ],
)
data class MessageEntity(
    @PrimaryKey val id: String,
    val type: Int,
    val title: String,
    val body: String,
    val source: String?,
    val payload: String,
    val createdAt: Long,
    val receivedAt: Long,
    val isRead: Boolean = false,
)

data class TypeSummary(
    val type: Int,
    val totalCount: Int,
    val unreadCount: Int,
    val latestTitle: String?,
    val latestBody: String?,
    val latestCreatedAt: Long?,
)
