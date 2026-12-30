// SPDX-FileCopyrightText: 2026 skyone-wzw
// SPDX-License-Identifier: AGPL-3.0-only

package dev.skyone.eventpush.events.types

import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.outlined.ChatBubbleOutline
import androidx.compose.runtime.Composable
import androidx.compose.ui.graphics.vector.ImageVector
import dev.skyone.eventpush.AppContainer
import dev.skyone.eventpush.events.EventJson
import dev.skyone.eventpush.events.EventTypeSpec
import dev.skyone.eventpush.events.ParsedEvent
import dev.skyone.eventpush.ui.history.PlainTextHistoryScreen
import kotlinx.serialization.Serializable
import kotlinx.serialization.json.JsonObject

@Serializable
data class PlainTextPayload(
    val title: String = "",
    val body: String,
)

object PlainTextEventSpec : EventTypeSpec {
    const val TYPE_ID = 1

    override val typeId: Int = TYPE_ID
    override val displayName: String = "纯文本消息"
    override val icon: ImageVector = Icons.Outlined.ChatBubbleOutline

    fun decode(obj: JsonObject): PlainTextPayload {
        val payload = EventJson.codec.decodeFromJsonElement(PlainTextPayload.serializer(), obj)
        require(payload.body.isNotBlank()) { "plain_text body must not be empty" }
        return payload
    }

    override fun parsePayload(payload: JsonObject): ParsedEvent {
        val decoded = decode(payload)
        return ParsedEvent(
            title = decoded.title,
            body = decoded.body,
            notificationBody = decoded.body,
            isUrgent = false,
        )
    }

    @Composable
    override fun HistoryScreen(
        container: AppContainer,
        highlightId: String?,
        onNavigateBack: () -> Unit,
    ) {
        PlainTextHistoryScreen(
            container = container,
            highlightId = highlightId,
            onNavigateBack = onNavigateBack,
        )
    }
}
