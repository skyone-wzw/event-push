// SPDX-FileCopyrightText: 2026 skyone-wzw
// SPDX-License-Identifier: AGPL-3.0-only

package dev.skyone.eventpush.events

import dev.skyone.eventpush.data.db.MessageDao
import dev.skyone.eventpush.data.db.MessageEntity
import dev.skyone.eventpush.data.db.RetentionCleaner
import dev.skyone.eventpush.data.prefs.AppPreferences
import dev.skyone.eventpush.push.NotificationHelper
import kotlinx.coroutines.flow.first

class EventDispatcher(
    private val registry: EventTypeRegistry,
    private val messageDao: MessageDao,
    private val retentionCleaner: RetentionCleaner,
    private val preferences: AppPreferences,
    private val notificationHelper: NotificationHelper,
) {
    suspend fun dispatchFramed(framedBytes: ByteArray): Boolean {
        val envelope = EventJson.decodeEnvelope(framedBytes)
        val spec = registry.find(envelope.type) ?: return false
        val parsed = spec.parsePayload(envelope.payload)

        val now = System.currentTimeMillis()
        val inserted = messageDao.insertIgnore(
            MessageEntity(
                id = envelope.id,
                type = envelope.type,
                title = parsed.title,
                body = parsed.body,
                source = envelope.source,
                payload = envelope.payload.toString(),
                createdAt = envelope.timestamp,
                receivedAt = now,
                isRead = false,
            ),
        )
        retentionCleaner.cleanupIfNeeded(now)

        if (inserted != -1L && preferences.isTypeNotifyEnabledFlow(envelope.type).first()) {
            notificationHelper.showEventNotification(
                eventType = envelope.type,
                channelId = spec.channelId,
                eventId = envelope.id,
                title = parsed.title.ifBlank { spec.displayName },
                body = parsed.body,
                bigText = parsed.notificationBody.ifEmpty { parsed.body },
                source = envelope.source,
                isUrgent = parsed.isUrgent,
            )
        }
        return true
    }
}
