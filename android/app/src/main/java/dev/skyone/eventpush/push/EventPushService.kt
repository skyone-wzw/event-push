// SPDX-FileCopyrightText: 2026 skyone-wzw
// SPDX-License-Identifier: AGPL-3.0-only

package dev.skyone.eventpush.push

import android.util.Log
import dev.skyone.eventpush.EventPushApp
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.flow.first
import kotlinx.coroutines.launch
import org.unifiedpush.android.connector.FailedReason
import org.unifiedpush.android.connector.PushService
import org.unifiedpush.android.connector.data.PushEndpoint
import org.unifiedpush.android.connector.data.PushMessage

class EventPushService : PushService() {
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

        container.pushSyncManager.handleNewEndpoint(applicationContext, endpoint)
    }

    override fun onMessage(message: PushMessage, instance: String) {
        container.appScope.launch {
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

                // Decryption layer outputs opaque bytes; framing & payload decoding happen in EventDispatcher.
                val dispatched = container.eventDispatcher.dispatchFramed(message.content)
                if (!dispatched) {
                    Log.w(TAG, "Ignored push message with unsupported event type")
                }
            } catch (e: CancellationException) {
                throw e
            } catch (e: Exception) {
                Log.e(TAG, "Failed to process incoming push message", e)
            }
        }
    }

    override fun onRegistrationFailed(reason: FailedReason, instance: String) {
        container.pushSyncManager.handleRegistrationFailed(applicationContext)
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
        container.pushSyncManager.handleUnregistered(applicationContext)
    }

    companion object {
        private const val TAG = "EventPushService"
    }
}
