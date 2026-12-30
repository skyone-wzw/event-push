// SPDX-FileCopyrightText: 2026 skyone-wzw
// SPDX-License-Identifier: AGPL-3.0-only

package dev.skyone.eventpush.ui.settings

import android.content.Context
import androidx.lifecycle.ViewModel
import androidx.lifecycle.viewModelScope
import dev.skyone.eventpush.AppContainer
import dev.skyone.eventpush.data.network.GatewayException
import dev.skyone.eventpush.data.network.UpdateDeviceRequest
import dev.skyone.eventpush.data.prefs.AppConfig
import dev.skyone.eventpush.push.GatewaySyncWorker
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
    val unbindErrorMessage: String? = null,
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

    fun dismissUnbindError() {
        _uiState.update { it.copy(unbindErrorMessage = null) }
    }

    private fun syncFromServer() {
        viewModelScope.launch {
            val config = container.preferences.configFlow.first()
            if (!config.isConfigured) return@launch
            val result = container.apiClient.getDevice(
                baseUrl = config.serverUrl,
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

    fun unbind(context: Context, forceLocal: Boolean = false, onUnbound: () -> Unit) {
        val currentConfig = _uiState.value.config
        if (_uiState.value.isUnbinding) return

        val appContext = context.applicationContext
        _uiState.update { it.copy(isUnbinding = true, unbindErrorMessage = null) }
        viewModelScope.launch {
            if (!forceLocal && currentConfig.isConfigured) {
                val result = container.apiClient.deleteDevice(
                    baseUrl = currentConfig.serverUrl,
                    deviceId = currentConfig.deviceId,
                )
                if (result.isFailure) {
                    val error = result.exceptionOrNull()
                    val statusCode = (error as? GatewayException)?.statusCode
                    if (statusCode != 404 && statusCode != 401) {
                        _uiState.update {
                            it.copy(
                                isUnbinding = false,
                                unbindErrorMessage = error?.message ?: "无法通知服务器解除绑定",
                            )
                        }
                        return@launch
                    }
                }
            }

            GatewaySyncWorker.cancel(appContext)
            container.preferences.clearRegistration()
            runCatching { container.identitySigner.deleteKeyPair() }
            runCatching { UnifiedPush.unregister(appContext) }
            _uiState.update { it.copy(isUnbinding = false, unbindErrorMessage = null) }
            onUnbound()
        }
    }
}
