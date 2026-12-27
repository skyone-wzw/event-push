package dev.skyone.eventpush.events

import androidx.compose.ui.graphics.vector.ImageVector

interface EventTypeHandler {
    val typeKey: String
    val displayName: String
    val icon: ImageVector
    val channelId: String
    val channelName: String

    suspend fun handleIncoming(envelope: RawEventEnvelope)
}
