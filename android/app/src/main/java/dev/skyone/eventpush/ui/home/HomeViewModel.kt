// SPDX-FileCopyrightText: 2026 skyone-wzw
// SPDX-License-Identifier: AGPL-3.0-only

package dev.skyone.eventpush.ui.home

import androidx.compose.ui.graphics.vector.ImageVector
import androidx.lifecycle.ViewModel
import androidx.lifecycle.viewModelScope
import dev.skyone.eventpush.AppContainer
import kotlinx.coroutines.flow.SharingStarted
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.combine
import kotlinx.coroutines.flow.stateIn

data class MessageTypeCardUi(
    val typeId: Int,
    val displayName: String,
    val icon: ImageVector,
    val totalCount: Int,
    val unreadCount: Int,
    val latestPreview: String?,
    val latestTime: Long?,
    val notifyEnabled: Boolean,
)

data class HomeUiState(
    val masterPushEnabled: Boolean = true,
    val cards: List<MessageTypeCardUi> = emptyList(),
)

class HomeViewModel(
    container: AppContainer,
) : ViewModel() {
    private val specs = container.eventTypeRegistry.allSpecs()

    private val notifyStatesFlow = combine(
        specs.map { spec ->
            container.preferences.isTypeNotifyEnabledFlow(spec.typeId)
        },
    ) { values ->
        specs.mapIndexed { idx, spec -> spec.typeId to values[idx] }.toMap()
    }

    val uiState: StateFlow<HomeUiState> = combine(
        container.preferences.configFlow,
        container.messageDao.observeTypeSummaries(),
        notifyStatesFlow,
    ) { config, summaries, notifyMap ->
        val summaryByType = summaries.associateBy { it.type }
        val cards = specs.map { spec ->
            val summary = summaryByType[spec.typeId]
            val preview = summary?.let { s ->
                val title = s.latestTitle?.takeIf { it.isNotBlank() }
                val body = s.latestBody?.takeIf { it.isNotBlank() }
                when {
                    title != null && body != null -> "$title：$body"
                    title != null -> title
                    else -> body
                }
            }
            MessageTypeCardUi(
                typeId = spec.typeId,
                displayName = spec.displayName,
                icon = spec.icon,
                totalCount = summary?.totalCount ?: 0,
                unreadCount = summary?.unreadCount ?: 0,
                latestPreview = preview,
                latestTime = summary?.latestCreatedAt,
                notifyEnabled = notifyMap[spec.typeId] ?: true,
            )
        }
        HomeUiState(
            masterPushEnabled = config.masterPushEnabled,
            cards = cards,
        )
    }.stateIn(
        scope = viewModelScope,
        started = SharingStarted.WhileSubscribed(5_000),
        initialValue = HomeUiState(),
    )
}
