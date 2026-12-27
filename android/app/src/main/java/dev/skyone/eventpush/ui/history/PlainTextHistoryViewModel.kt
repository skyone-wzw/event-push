package dev.skyone.eventpush.ui.history

import androidx.lifecycle.ViewModel
import androidx.lifecycle.viewModelScope
import dev.skyone.eventpush.AppContainer
import dev.skyone.eventpush.data.db.MessageEntity
import dev.skyone.eventpush.events.PlainTextEventHandler
import kotlinx.coroutines.flow.SharingStarted
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.combine
import kotlinx.coroutines.flow.stateIn
import kotlinx.coroutines.launch

data class PlainTextHistoryUiState(
    val messages: List<MessageEntity> = emptyList(),
    val notifyEnabled: Boolean = true,
)

class PlainTextHistoryViewModel(
    private val container: AppContainer,
) : ViewModel() {
    val uiState: StateFlow<PlainTextHistoryUiState> = combine(
        container.messageDao.observeByType(PlainTextEventHandler.TYPE_KEY),
        container.preferences.isTypeNotifyEnabledFlow(PlainTextEventHandler.TYPE_KEY),
    ) { messages, notifyEnabled ->
        PlainTextHistoryUiState(
            messages = messages,
            notifyEnabled = notifyEnabled,
        )
    }.stateIn(
        scope = viewModelScope,
        started = SharingStarted.WhileSubscribed(5_000),
        initialValue = PlainTextHistoryUiState(),
    )

    fun setNotifyEnabled(enabled: Boolean) {
        viewModelScope.launch {
            container.preferences.setTypeNotifyEnabled(PlainTextEventHandler.TYPE_KEY, enabled)
        }
    }

    fun markAsRead(id: String) {
        viewModelScope.launch {
            container.messageDao.markAsRead(id)
        }
    }

    fun deleteMessage(id: String) {
        viewModelScope.launch {
            container.messageDao.deleteById(id)
        }
    }

    fun clearAll() {
        viewModelScope.launch {
            container.messageDao.deleteAllByType(PlainTextEventHandler.TYPE_KEY)
        }
    }
}
