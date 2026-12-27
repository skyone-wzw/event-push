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
    val typeKey: String,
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
    private val handlers = container.eventTypeRegistry.allHandlers()

    private val notifyStatesFlow = combine(
        handlers.map { handler ->
            container.preferences.isTypeNotifyEnabledFlow(handler.typeKey)
        },
    ) { values ->
        handlers.mapIndexed { idx, handler -> handler.typeKey to values[idx] }.toMap()
    }

    val uiState: StateFlow<HomeUiState> = combine(
        container.preferences.configFlow,
        container.messageDao.observeTypeSummaries(),
        notifyStatesFlow,
    ) { config, summaries, notifyMap ->
        val summaryByType = summaries.associateBy { it.type }
        val cards = handlers.map { handler ->
            val summary = summaryByType[handler.typeKey]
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
                typeKey = handler.typeKey,
                displayName = handler.displayName,
                icon = handler.icon,
                totalCount = summary?.totalCount ?: 0,
                unreadCount = summary?.unreadCount ?: 0,
                latestPreview = preview,
                latestTime = summary?.latestCreatedAt,
                notifyEnabled = notifyMap[handler.typeKey] ?: true,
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
