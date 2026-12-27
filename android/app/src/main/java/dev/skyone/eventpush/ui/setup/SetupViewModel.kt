package dev.skyone.eventpush.ui.setup

import android.content.Context
import android.graphics.drawable.Drawable
import android.os.Build
import androidx.lifecycle.ViewModel
import androidx.lifecycle.viewModelScope
import dev.skyone.eventpush.AppContainer
import dev.skyone.eventpush.crypto.AesGcmCrypto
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
    val token: String = "",
    val deviceName: String = Build.MODEL.orEmpty().ifBlank { "Android" },
    val distributors: List<DistributorItem> = emptyList(),
    val selectedDistributor: String? = null,
    val isLoading: Boolean = false,
    val errorMessage: String? = null,
)

class SetupViewModel(
    private val container: AppContainer,
) : ViewModel() {
    private val _uiState = MutableStateFlow(SetupUiState())
    val uiState: StateFlow<SetupUiState> = _uiState.asStateFlow()

    fun updateServerUrl(value: String) {
        _uiState.update { it.copy(serverUrl = value, errorMessage = null) }
    }

    fun updateToken(value: String) {
        _uiState.update { it.copy(token = value, errorMessage = null) }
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

    fun verifyAndProceed(context: Context) {
        val state = _uiState.value
        val rawUrl = state.serverUrl.trim()
        val token = state.token.trim()
        if (rawUrl.isEmpty() || token.isEmpty()) {
            _uiState.update { it.copy(errorMessage = "请填写服务器地址和访问令牌") }
            return
        }

        _uiState.update { it.copy(isLoading = true, errorMessage = null) }
        viewModelScope.launch {
            val result = container.apiClient.verifyAuth(rawUrl, token)
            result.fold(
                onSuccess = {
                    val normalized = GatewayApiClient.normalizeBaseUrl(rawUrl)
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
                            errorMessage = error.message ?: "验证失败",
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
        val deviceName = state.deviceName.trim()
        val distributor = state.selectedDistributor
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

                val endpoint = endpointResult.getOrElse { error ->
                    _uiState.update {
                        it.copy(isLoading = false, errorMessage = error.message ?: "注册失败")
                    }
                    return@launch
                }

                val aesKeyB64 = AesGcmCrypto.generateKeyBase64()
                val response = container.apiClient.registerDevice(
                    baseUrl = state.serverUrl,
                    token = state.token.trim(),
                    body = RegisterDeviceRequest(
                        name = deviceName,
                        endpoint = endpoint,
                        aesKey = aesKeyB64,
                        distributor = distributor,
                    ),
                )

                response.fold(
                    onSuccess = { registered ->
                        container.preferences.saveRegistration(
                            serverUrl = state.serverUrl,
                            clientToken = state.token.trim(),
                            deviceId = registered.deviceId,
                            deviceName = deviceName,
                            distributor = distributor,
                            endpoint = endpoint,
                            aesKeyB64 = aesKeyB64,
                            enabled = registered.enabled,
                        )
                        _uiState.update { it.copy(isLoading = false, errorMessage = null) }
                        onSuccess()
                    },
                    onFailure = { error ->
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
