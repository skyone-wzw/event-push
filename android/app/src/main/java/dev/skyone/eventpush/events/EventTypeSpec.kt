// SPDX-FileCopyrightText: 2026 skyone-wzw
// SPDX-License-Identifier: AGPL-3.0-only

package dev.skyone.eventpush.events

import androidx.compose.runtime.Composable
import androidx.compose.ui.graphics.vector.ImageVector
import dev.skyone.eventpush.AppContainer
import kotlinx.serialization.json.JsonObject

data class ParsedEvent(
    val title: String,
    val body: String,
    val notificationBody: String = body,
    val isUrgent: Boolean = false,
)

interface EventTypeSpec {
    val typeId: Int
    val displayName: String
    val icon: ImageVector
    val channelId: String get() = "event_type_$typeId"
    val channelName: String get() = displayName

    fun parsePayload(payload: JsonObject): ParsedEvent

    @Composable
    fun HistoryScreen(
        container: AppContainer,
        highlightId: String?,
        onNavigateBack: () -> Unit,
    )
}
