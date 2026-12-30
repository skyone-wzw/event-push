package dev.skyone.eventpush.push

import android.util.Log
import dev.skyone.eventpush.EventPushApp
import dev.skyone.eventpush.data.network.UpdateDeviceRequest
import dev.skyone.eventpush.events.EventJson
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.SupervisorJob
import kotlinx.coroutines.cancel
import kotlinx.coroutines.flow.first
import kotlinx.coroutines.launch
import org.unifiedpush.android.connector.FailedReason
import org.unifiedpush.android.connector.PushService
import org.unifiedpush.android.connector.data.PushEndpoint
import org.unifiedpush.android.connector.data.PushMessage

class EventPushService : PushService() {
    private val serviceScope = CoroutineScope(SupervisorJob() + Dispatchers.IO)

    private val container
        get() = (applicationContext as EventPushApp).container

    override fun onNewEndpoint(endpoint: PushEndpoint, instance: String) {
        val url = endpoint.url
        val pubKeySet = endpoint.pubKeySet

        if (container.registrationCoordinator.hasPending()) {
            if (pubKeySet == null) {
                container.registrationCoordinator.fail("推送通道初始化失败，请重试")
            } else {
                container.registrationCoordinator.completeEndpoint(
                    RegisteredEndpoint(
                        url = url,
                        p256dh = pubKeySet.pubKey,
                        auth = pubKeySet.auth,
                    ),
                )
            }
            return
        }

        serviceScope.launch {
            try {
                val config = container.preferences.configFlow.first()
                if (!config.isConfigured || config.endpoint == url) return@launch
                if (pubKeySet == null) {
                    Log.w(TAG, "Ignoring updated endpoint without encryption keys")
                    return@launch
                }
                val result = container.apiClient.updateDevice(
                    baseUrl = config.serverUrl,
                    token = config.clientToken,
                    deviceId = config.deviceId,
                    patch = UpdateDeviceRequest(
                        endpoint = url,
                        p256dh = pubKeySet.pubKey,
                        auth = pubKeySet.auth,
                    ),
                )
                if (result.isSuccess) {
                    container.preferences.updateEndpoint(url)
                } else {
                    Log.w(TAG, "Failed to sync updated endpoint: ${result.exceptionOrNull()?.message}")
                }
            } catch (e: Exception) {
                Log.w(TAG, "Error syncing updated endpoint", e)
            }
        }
    }

    override fun onMessage(message: PushMessage, instance: String) {
        serviceScope.launch {
            try {
                val config = container.preferences.configFlow.first()
                if (!config.isConfigured) {
                    Log.w(TAG, "Received message before configuration completed")
                    return@launch
                }

                if (!message.decrypted) {
                    Log.w(TAG, "Rejected unencrypted or undecryptable push message")
                    return@launch
                }

                // Decryption layer outputs opaque bytes; payload decoding stays decoupled.
                val plaintext: ByteArray = message.content
                val envelope = EventJson.decodeEnvelope(plaintext)
                val handler = container.eventTypeRegistry.find(envelope.type)
                if (handler == null) {
                    Log.w(TAG, "Unsupported event type: ${envelope.type}")
                    return@launch
                }
                handler.handleIncoming(envelope)
            } catch (e: Exception) {
                Log.e(TAG, "Failed to process incoming push message", e)
            }
        }
    }

    override fun onRegistrationFailed(reason: FailedReason, instance: String) {
        val message = when (reason) {
            FailedReason.INTERNAL_ERROR -> "推送服务内部错误"
            FailedReason.NETWORK -> "网络连接失败"
            FailedReason.ACTION_REQUIRED -> "请在推送服务中完成授权"
            FailedReason.VAPID_REQUIRED -> "当前推送服务不兼容"
        }
        container.registrationCoordinator.fail(message)
        Log.w(TAG, "Push registration failed: $reason")
    }

    override fun onUnregistered(instance: String) {
        Log.i(TAG, "Push instance unregistered: $instance")
    }

    override fun onDestroy() {
        serviceScope.cancel()
        super.onDestroy()
    }

    companion object {
        private const val TAG = "EventPushService"
    }
}
