// SPDX-FileCopyrightText: 2026 skyone-wzw
// SPDX-License-Identifier: AGPL-3.0-only

package dev.skyone.eventpush.ui.history

import androidx.lifecycle.ViewModel
import androidx.lifecycle.viewModelScope
import dev.skyone.eventpush.AppContainer
import dev.skyone.eventpush.data.db.MessageEntity
import dev.skyone.eventpush.events.types.PlainTextEventSpec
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
        container.messageDao.observeByType(PlainTextEventSpec.TYPE_ID),
        container.preferences.isTypeNotifyEnabledFlow(PlainTextEventSpec.TYPE_ID),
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
            container.preferences.setTypeNotifyEnabled(PlainTextEventSpec.TYPE_ID, enabled)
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
            container.messageDao.deleteAllByType(PlainTextEventSpec.TYPE_ID)
        }
    }
}
