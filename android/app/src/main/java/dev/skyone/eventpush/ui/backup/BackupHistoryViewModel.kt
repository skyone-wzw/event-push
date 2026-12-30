// SPDX-FileCopyrightText: 2026 skyone-wzw
// SPDX-License-Identifier: AGPL-3.0-only

package dev.skyone.eventpush.ui.backup

import androidx.lifecycle.ViewModel
import androidx.lifecycle.viewModelScope
import dev.skyone.eventpush.AppContainer
import dev.skyone.eventpush.data.db.MessageEntity
import dev.skyone.eventpush.events.types.BackupReportEventSpec
import dev.skyone.eventpush.events.types.BackupReportPayload
import dev.skyone.eventpush.events.types.BackupStatus
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.SharingStarted
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.combine
import kotlinx.coroutines.flow.stateIn
import kotlinx.coroutines.launch

enum class BackupFilter {
    ALL,
    SUCCESS,
    ISSUES,
}

data class BackupReportItemUi(
    val entity: MessageEntity,
    val payload: BackupReportPayload?,
)

data class BackupHistoryUiState(
    val items: List<BackupReportItemUi> = emptyList(),
    val totalCount: Int = 0,
    val issueCount: Int = 0,
    val filter: BackupFilter = BackupFilter.ALL,
    val notifyEnabled: Boolean = true,
)

class BackupHistoryViewModel(
    private val container: AppContainer,
) : ViewModel() {
    private val filterFlow = MutableStateFlow(BackupFilter.ALL)

    val uiState: StateFlow<BackupHistoryUiState> = combine(
        container.messageDao.observeByType(BackupReportEventSpec.TYPE_ID),
        container.preferences.isTypeNotifyEnabledFlow(BackupReportEventSpec.TYPE_ID),
        filterFlow,
    ) { messages, notifyEnabled, filter ->
        val allItems = messages.map { entity ->
            BackupReportItemUi(
                entity = entity,
                payload = BackupReportEventSpec.decodeJson(entity.payload),
            )
        }
        val issueCount = allItems.count { item ->
            val status = item.payload?.status
            status == BackupStatus.FAILED || status == BackupStatus.PARTIAL
        }
        val filtered = when (filter) {
            BackupFilter.ALL -> allItems
            BackupFilter.SUCCESS -> allItems.filter { it.payload?.status == BackupStatus.SUCCESS }
            BackupFilter.ISSUES -> allItems.filter { it.payload?.status != BackupStatus.SUCCESS }
        }
        BackupHistoryUiState(
            items = filtered,
            totalCount = allItems.size,
            issueCount = issueCount,
            filter = filter,
            notifyEnabled = notifyEnabled,
        )
    }.stateIn(
        scope = viewModelScope,
        started = SharingStarted.WhileSubscribed(5_000),
        initialValue = BackupHistoryUiState(),
    )

    fun setFilter(filter: BackupFilter) {
        filterFlow.value = filter
    }

    fun setNotifyEnabled(enabled: Boolean) {
        viewModelScope.launch {
            container.preferences.setTypeNotifyEnabled(BackupReportEventSpec.TYPE_ID, enabled)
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
            container.messageDao.deleteAllByType(BackupReportEventSpec.TYPE_ID)
        }
    }
}
