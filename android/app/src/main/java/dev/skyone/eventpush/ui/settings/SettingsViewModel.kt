package dev.skyone.eventpush.ui.settings

import android.content.Context
import androidx.lifecycle.ViewModel
import androidx.lifecycle.viewModelScope
import dev.skyone.eventpush.AppContainer
import dev.skyone.eventpush.data.network.UpdateDeviceRequest
import dev.skyone.eventpush.data.prefs.AppConfig
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.flow.first
import kotlinx.coroutines.flow.update
import kotlinx.coroutines.launch
import org.unifiedpush.android.connector.UnifiedPush

data class SettingsUiState(
    val config: AppConfig = AppConfig(),
    val isUpdatingSwitch: Boolean = false,
    val isUnbinding: Boolean = false,
    val feedbackMessage: String? = null,
)

class SettingsViewModel(
    private val container: AppContainer,
) : ViewModel() {
    private val _uiState = MutableStateFlow(SettingsUiState())
    val uiState: StateFlow<SettingsUiState> = _uiState.asStateFlow()

    init {
        viewModelScope.launch {
            container.preferences.configFlow.collect { config ->
                _uiState.update { it.copy(config = config) }
            }
        }
        syncFromServer()
    }

    fun consumeFeedback() {
        _uiState.update { it.copy(feedbackMessage = null) }
    }

    private fun syncFromServer() {
        viewModelScope.launch {
            val config = container.preferences.configFlow.first()
            if (!config.isConfigured) return@launch
            val result = container.apiClient.getDevice(
                baseUrl = config.serverUrl,
                token = config.clientToken,
                deviceId = config.deviceId,
            )
            result.onSuccess { info ->
                if (info.enabled != config.masterPushEnabled) {
                    container.preferences.setMasterPushEnabled(info.enabled)
                }
            }
        }
    }

    fun toggleMasterPush(enabled: Boolean) {
        val currentConfig = _uiState.value.config
        if (!currentConfig.isConfigured || _uiState.value.isUpdatingSwitch) return

        _uiState.update { it.copy(isUpdatingSwitch = true) }
        viewModelScope.launch {
            val result = container.apiClient.updateDevice(
                baseUrl = currentConfig.serverUrl,
                token = currentConfig.clientToken,
                deviceId = currentConfig.deviceId,
                patch = UpdateDeviceRequest(enabled = enabled),
            )
            result.fold(
                onSuccess = { info ->
                    container.preferences.setMasterPushEnabled(info.enabled)
                    _uiState.update { it.copy(isUpdatingSwitch = false) }
                },
                onFailure = { error ->
                    _uiState.update {
                        it.copy(
                            isUpdatingSwitch = false,
                            feedbackMessage = error.message ?: "更新失败",
                        )
                    }
                },
            )
        }
    }

    fun setRetentionDays(days: Int) {
        viewModelScope.launch {
            container.preferences.setRetentionDays(days)
            container.retentionCleaner.cleanupIfNeeded()
        }
    }

    fun unbind(context: Context, onUnbound: () -> Unit) {
        val currentConfig = _uiState.value.config
        if (_uiState.value.isUnbinding) return

        _uiState.update { it.copy(isUnbinding = true) }
        viewModelScope.launch {
            if (currentConfig.isConfigured) {
                container.apiClient.deleteDevice(
                    baseUrl = currentConfig.serverUrl,
                    token = currentConfig.clientToken,
                    deviceId = currentConfig.deviceId,
                )
            }
            runCatching { UnifiedPush.unregister(context) }
            container.preferences.clearRegistration()
            _uiState.update { it.copy(isUnbinding = false) }
            onUnbound()
        }
    }
}
