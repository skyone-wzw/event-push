// SPDX-FileCopyrightText: 2026 skyone-wzw
// SPDX-License-Identifier: AGPL-3.0-only

package dev.skyone.eventpush.push

import android.content.Context
import android.util.Log
import dev.skyone.eventpush.data.prefs.AppPreferences
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.flow.first
import kotlinx.coroutines.launch
import org.unifiedpush.android.connector.UnifiedPush
import org.unifiedpush.android.connector.data.PushEndpoint
import java.util.concurrent.atomic.AtomicBoolean

class PushSyncManager(
    private val preferences: AppPreferences,
    private val appScope: CoroutineScope,
) {
    private val isReregistering = AtomicBoolean(false)

    fun handleNewEndpoint(context: Context, endpoint: PushEndpoint) {
        val appContext = context.applicationContext
        val url = endpoint.url
        val pubKeySet = endpoint.pubKeySet

        appScope.launch {
            try {
                val config = preferences.configFlow.first()
                if (!config.isConfigured) {
                    return@launch
                }
                if (pubKeySet == null) {
                    Log.w(TAG, "Ignoring updated endpoint without encryption keys")
                    return@launch
                }

                val currentDistributor = runCatching {
                    UnifiedPush.getAckDistributor(appContext)
                        ?: UnifiedPush.getSavedDistributor(appContext)
                }.getOrNull().orEmpty().ifBlank { config.distributor }

                val wasUnregistered = !config.pushRegistered
                val changed = wasUnregistered ||
                    config.endpoint != url ||
                    config.p256dh != pubKeySet.pubKey ||
                    config.auth != pubKeySet.auth ||
                    (currentDistributor.isNotBlank() && config.distributor != currentDistributor)

                isReregistering.set(false)

                if (!changed && !config.pendingGatewaySync) {
                    return@launch
                }

                val enableOnSync =
                    (wasUnregistered && config.restorePushEnabledAfterReregister) ||
                        config.pendingEnableOnSync
                preferences.savePendingPushEndpoint(
                    endpoint = url,
                    p256dh = pubKeySet.pubKey,
                    auth = pubKeySet.auth,
                    distributor = currentDistributor,
                    enableOnSync = enableOnSync,
                )
                GatewaySyncWorker.enqueue(appContext)
            } catch (e: CancellationException) {
                throw e
            } catch (e: Exception) {
                Log.w(TAG, "Error handling updated endpoint", e)
            }
        }
    }

    fun handleUnregistered(context: Context) {
        val appContext = context.applicationContext
        appScope.launch {
            try {
                val config = preferences.configFlow.first()
                if (!config.isConfigured) {
                    return@launch
                }
                isReregistering.set(false)
                val restoreEnabled =
                    config.masterPushEnabled || config.restorePushEnabledAfterReregister
                preferences.markPushUnregistered(restoreEnabled)
                GatewaySyncWorker.enqueue(appContext)
            } catch (e: CancellationException) {
                throw e
            } catch (e: Exception) {
                Log.w(TAG, "Error handling unregistered push state", e)
            }
        }
    }

    fun handleRegistrationFailed(context: Context) {
        isReregistering.set(false)
    }

    fun reconcileOnAppOpen(context: Context) {
        val appContext = context.applicationContext
        appScope.launch {
            try {
                val config = preferences.configFlow.first()
                if (!config.isConfigured) {
                    return@launch
                }

                val ackDistributor = runCatching {
                    UnifiedPush.getAckDistributor(appContext)
                }.getOrNull()
                val needsReregister = !config.pushRegistered || ackDistributor == null

                if (needsReregister) {
                    val available = runCatching {
                        UnifiedPush.getDistributors(appContext)
                    }.getOrDefault(emptyList())
                    val targetDistributor = ackDistributor
                        ?: config.distributor.takeIf { it.isNotBlank() && it in available }
                        ?: available.firstOrNull()

                    if (targetDistributor != null) {
                        if (isReregistering.compareAndSet(false, true)) {
                            runCatching {
                                UnifiedPush.saveDistributor(appContext, targetDistributor)
                                UnifiedPush.register(
                                    appContext,
                                    messageForDistributor = config.deviceName,
                                )
                            }.onFailure { error ->
                                isReregistering.set(false)
                                Log.w(TAG, "Failed to re-register with distributor", error)
                            }
                        }
                    } else if (config.pushRegistered || config.masterPushEnabled) {
                        val restoreEnabled =
                            config.masterPushEnabled || config.restorePushEnabledAfterReregister
                        preferences.markPushUnregistered(restoreEnabled)
                        GatewaySyncWorker.enqueue(appContext)
                    }
                } else if (config.pendingGatewaySync) {
                    GatewaySyncWorker.enqueue(appContext)
                }
            } catch (e: CancellationException) {
                throw e
            } catch (e: Exception) {
                Log.w(TAG, "Error reconciling push registration on app open", e)
            }
        }
    }

    companion object {
        private const val TAG = "PushSyncManager"
    }
}
