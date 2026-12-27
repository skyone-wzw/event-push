package dev.skyone.eventpush.events

import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.outlined.ChatBubbleOutline
import androidx.compose.ui.graphics.vector.ImageVector
import dev.skyone.eventpush.data.db.MessageDao
import dev.skyone.eventpush.data.db.MessageEntity
import dev.skyone.eventpush.data.db.RetentionCleaner
import dev.skyone.eventpush.data.prefs.AppPreferences
import dev.skyone.eventpush.push.NotificationHelper
import kotlinx.coroutines.flow.first

class PlainTextEventHandler(
    private val messageDao: MessageDao,
    private val retentionCleaner: RetentionCleaner,
    private val preferences: AppPreferences,
    private val notificationHelper: NotificationHelper,
) : EventTypeHandler {
    override val typeKey: String = TYPE_KEY
    override val displayName: String = "纯文本消息"
    override val icon: ImageVector = Icons.Outlined.ChatBubbleOutline
    override val channelId: String = "event_type_plain_text"
    override val channelName: String = "纯文本消息"

    override suspend fun handleIncoming(envelope: RawEventEnvelope) {
        val payload = EventJson.decodePlainTextPayload(envelope)
        val now = System.currentTimeMillis()
        val inserted = messageDao.insertIgnore(
            MessageEntity(
                id = envelope.id,
                type = TYPE_KEY,
                title = payload.title,
                body = payload.body,
                source = envelope.source,
                rawPayloadJson = envelope.payload.toString(),
                createdAt = envelope.timestamp,
                receivedAt = now,
                isRead = false,
            ),
        )
        retentionCleaner.cleanupIfNeeded(now)

        if (inserted != -1L && preferences.isTypeNotifyEnabledFlow(TYPE_KEY).first()) {
            notificationHelper.showPlainTextNotification(
                channelId = channelId,
                eventId = envelope.id,
                title = payload.title.ifBlank { displayName },
                body = payload.body,
                source = envelope.source,
            )
        }
    }

    companion object {
        const val TYPE_KEY = "plain_text"
    }
}
