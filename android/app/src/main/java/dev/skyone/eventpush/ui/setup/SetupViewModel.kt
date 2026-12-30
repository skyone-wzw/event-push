// SPDX-FileCopyrightText: 2026 skyone-wzw
// SPDX-License-Identifier: AGPL-3.0-only

package dev.skyone.eventpush.ui.setup

import android.content.Context
import android.graphics.drawable.Drawable
import android.os.Build
import androidx.lifecycle.ViewModel
import androidx.lifecycle.viewModelScope
import dev.skyone.eventpush.AppContainer
import dev.skyone.eventpush.data.network.GatewayApiClient
import dev.skyone.eventpush.data.network.RegisterDeviceRequest
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.flow.update
import kotlinx.coroutines.launch
import kotlinx.coroutines.withTimeoutOrNull
import org.unifiedpush.android.connector.UnifiedPush

data class DistributorItem(
    val packageName: String,
    val label: String,
    val icon: Drawable?,
)

enum class SetupStep {
    AUTH,
    DEVICE,
}

data class SetupUiState(
    val step: SetupStep = SetupStep.AUTH,
    val serverUrl: String = "",
    val pairingCode: String = "",
    val deviceName: String = Build.MODEL.orEmpty().ifBlank { "Android" },
    val distributors: List<DistributorItem> = emptyList(),
    val selectedDistributor: String? = null,
    val isLoading: Boolean = false,
    val errorMessage: String? = null,
    val pendingCleartextUrl: String? = null,
)

class SetupViewModel(
    private val container: AppContainer,
) : ViewModel() {
    private val _uiState = MutableStateFlow(SetupUiState())
    val uiState: StateFlow<SetupUiState> = _uiState.asStateFlow()

    fun updateServerUrl(value: String) {
        _uiState.update { it.copy(serverUrl = value, errorMessage = null, pendingCleartextUrl = null) }
    }

    fun dismissCleartextWarning() {
        _uiState.update { it.copy(pendingCleartextUrl = null) }
    }

    fun confirmCleartextAndProceed(context: Context) {
        connectAndProceed(context, allowCleartext = true)
    }

    fun updatePairingCode(value: String) {
        _uiState.update { it.copy(pairingCode = value, errorMessage = null) }
    }

    fun updateDeviceName(value: String) {
        _uiState.update { it.copy(deviceName = value, errorMessage = null) }
    }

    fun selectDistributor(packageName: String) {
        _uiState.update { it.copy(selectedDistributor = packageName, errorMessage = null) }
    }

    fun backToAuth() {
        _uiState.update { it.copy(step = SetupStep.AUTH, errorMessage = null) }
    }

    fun connectAndProceed(context: Context, allowCleartext: Boolean = false) {
        val rawUrl = _uiState.value.serverUrl.trim()
        if (rawUrl.isEmpty()) {
            _uiState.update { it.copy(errorMessage = "请填写服务器地址") }
            return
        }

        val normalized = try {
            GatewayApiClient.normalizeBaseUrl(rawUrl)
        } catch (e: Exception) {
            _uiState.update { it.copy(errorMessage = e.message ?: "服务器地址格式无效") }
            return
        }
        if (!allowCleartext && normalized.startsWith("http://", ignoreCase = true)) {
            _uiState.update { it.copy(pendingCleartextUrl = normalized, errorMessage = null) }
            return
        }

        _uiState.update { it.copy(isLoading = true, errorMessage = null, pendingCleartextUrl = null) }
        viewModelScope.launch {
            val result = container.apiClient.checkHealth(normalized)
            result.fold(
                onSuccess = {
                    val distributors = loadDistributors(context)
                    val defaultSelected = distributors.firstOrNull()?.packageName
                    _uiState.update {
                        it.copy(
                            step = SetupStep.DEVICE,
                            serverUrl = normalized,
                            distributors = distributors,
                            selectedDistributor = it.selectedDistributor
                                ?.takeIf { prev -> distributors.any { d -> d.packageName == prev } }
                                ?: defaultSelected,
                            isLoading = false,
                            errorMessage = null,
                        )
                    }
                },
                onFailure = { error ->
                    _uiState.update {
                        it.copy(
                            isLoading = false,
                            errorMessage = error.message ?: "无法连接服务器",
                        )
                    }
                },
            )
        }
    }

    fun refreshDistributors(context: Context) {
        val distributors = loadDistributors(context)
        _uiState.update { current ->
            val selected = current.selectedDistributor
                ?.takeIf { prev -> distributors.any { d -> d.packageName == prev } }
                ?: distributors.firstOrNull()?.packageName
            current.copy(distributors = distributors, selectedDistributor = selected)
        }
    }

    fun registerDevice(context: Context, onSuccess: () -> Unit) {
        val state = _uiState.value
        val pairingCode = state.pairingCode.trim()
        val deviceName = state.deviceName.trim()
        val distributor = state.selectedDistributor
        if (pairingCode.isEmpty()) {
            _uiState.update { it.copy(errorMessage = "请填写配对码") }
            return
        }
        if (deviceName.isEmpty()) {
            _uiState.update { it.copy(errorMessage = "请填写设备名称") }
            return
        }
        if (distributor.isNullOrBlank()) {
            _uiState.update { it.copy(errorMessage = "请选择一个推送服务") }
            return
        }

        _uiState.update { it.copy(isLoading = true, errorMessage = null) }
        viewModelScope.launch {
            val deferred = container.registrationCoordinator.startPending()
            try {
                UnifiedPush.saveDistributor(context, distributor)
                UnifiedPush.register(context, messageForDistributor = deviceName)

                val endpointResult = withTimeoutOrNull(REGISTRATION_TIMEOUT_MS) {
                    deferred.await()
                }
                if (endpointResult == null) {
                    container.registrationCoordinator.clear()
                    _uiState.update {
                        it.copy(isLoading = false, errorMessage = "获取推送通道超时，请重试")
                    }
                    return@launch
                }

                val registeredEndpoint = endpointResult.getOrElse { error ->
                    _uiState.update {
                        it.copy(isLoading = false, errorMessage = error.message ?: "注册失败")
                    }
                    return@launch
                }

                val identityPublicKey = container.identitySigner.generateKeyPair()
                val response = container.apiClient.registerDevice(
                    baseUrl = state.serverUrl,
                    body = RegisterDeviceRequest(
                        pairingCode = pairingCode,
                        name = deviceName,
                        endpoint = registeredEndpoint.url,
                        p256dh = registeredEndpoint.p256dh,
                        auth = registeredEndpoint.auth,
                        identityPublicKey = identityPublicKey,
                        distributor = distributor,
                    ),
                )

                response.fold(
                    onSuccess = { registered ->
                        container.preferences.saveRegistration(
                            serverUrl = state.serverUrl,
                            deviceId = registered.deviceId,
                            deviceName = deviceName,
                            distributor = distributor,
                            endpoint = registeredEndpoint.url,
                            enabled = registered.enabled,
                            p256dh = registeredEndpoint.p256dh,
                            auth = registeredEndpoint.auth,
                        )
                        _uiState.update {
                            it.copy(
                                pairingCode = "",
                                isLoading = false,
                                errorMessage = null,
                            )
                        }
                        onSuccess()
                    },
                    onFailure = { error ->
                        runCatching { container.identitySigner.deleteKeyPair() }
                        _uiState.update {
                            it.copy(
                                isLoading = false,
                                errorMessage = error.message ?: "注册设备失败",
                            )
                        }
                    },
                )
            } catch (e: Exception) {
                container.registrationCoordinator.clear()
                runCatching { container.identitySigner.deleteKeyPair() }
                _uiState.update {
                    it.copy(isLoading = false, errorMessage = e.message ?: "注册失败")
                }
            }
        }
    }

    private fun loadDistributors(context: Context): List<DistributorItem> {
        val pm = context.packageManager
        val packages = UnifiedPush.getDistributors(context)
        return packages.map { pkg ->
            val appInfo = runCatching { pm.getApplicationInfo(pkg, 0) }.getOrNull()
            val label = appInfo?.let { pm.getApplicationLabel(it).toString() } ?: pkg
            val icon = appInfo?.let { runCatching { pm.getApplicationIcon(it) }.getOrNull() }
            DistributorItem(packageName = pkg, label = label, icon = icon)
        }.sortedWith(
            compareByDescending<DistributorItem> {
                it.packageName.contains("ntfy", ignoreCase = true) ||
                    it.label.contains("ntfy", ignoreCase = true)
            }.thenBy { it.label.lowercase() },
        )
    }

    companion object {
        private const val REGISTRATION_TIMEOUT_MS = 20_000L
    }
}
