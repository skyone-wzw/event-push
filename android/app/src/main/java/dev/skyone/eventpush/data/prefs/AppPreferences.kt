// SPDX-FileCopyrightText: 2026 skyone-wzw
// SPDX-License-Identifier: AGPL-3.0-only

package dev.skyone.eventpush.data.prefs

import android.content.Context
import androidx.datastore.core.DataStore
import androidx.datastore.preferences.core.Preferences
import androidx.datastore.preferences.core.booleanPreferencesKey
import androidx.datastore.preferences.core.edit
import androidx.datastore.preferences.core.intPreferencesKey
import androidx.datastore.preferences.core.stringPreferencesKey
import androidx.datastore.preferences.preferencesDataStore
import kotlinx.coroutines.flow.Flow
import kotlinx.coroutines.flow.map

private val Context.dataStore: DataStore<Preferences> by preferencesDataStore(name = "event_push_prefs")

data class AppConfig(
    val serverUrl: String = "",
    val deviceId: String = "",
    val deviceName: String = "",
    val distributor: String = "",
    val endpoint: String = "",
    val p256dh: String = "",
    val auth: String = "",
    val masterPushEnabled: Boolean = true,
    val pushRegistered: Boolean = true,
    val pendingGatewaySync: Boolean = false,
    val restorePushEnabledAfterReregister: Boolean = false,
    val pendingEnableOnSync: Boolean = false,
    val retentionDays: Int = DEFAULT_RETENTION_DAYS,
) {
    val isConfigured: Boolean
        get() = serverUrl.isNotBlank() &&
            deviceId.isNotBlank() &&
            endpoint.isNotBlank()

    companion object {
        const val DEFAULT_RETENTION_DAYS = 7
        val RETENTION_OPTIONS = listOf(1, 3, 7, 14, 30, 90, 0)
    }
}

class AppPreferences(private val context: Context) {
    private object Keys {
        val SERVER_URL = stringPreferencesKey("server_url")
        val DEVICE_ID = stringPreferencesKey("device_id")
        val DEVICE_NAME = stringPreferencesKey("device_name")
        val DISTRIBUTOR = stringPreferencesKey("distributor")
        val ENDPOINT = stringPreferencesKey("endpoint")
        val P256DH = stringPreferencesKey("webpush_p256dh")
        val AUTH = stringPreferencesKey("webpush_auth")
        val MASTER_PUSH_ENABLED = booleanPreferencesKey("master_push_enabled")
        val PUSH_REGISTERED = booleanPreferencesKey("push_registered")
        val PENDING_GATEWAY_SYNC = booleanPreferencesKey("pending_gateway_sync")
        val RESTORE_PUSH_ENABLED_AFTER_REREGISTER =
            booleanPreferencesKey("restore_push_enabled_after_reregister")
        val PENDING_ENABLE_ON_SYNC = booleanPreferencesKey("pending_enable_on_sync")
        val RETENTION_DAYS = intPreferencesKey("retention_days")

        fun typeNotifyEnabled(typeId: Int) =
            booleanPreferencesKey("type_${typeId}_notify_enabled")
    }

    val configFlow: Flow<AppConfig> = context.dataStore.data.map { prefs ->
        AppConfig(
            serverUrl = prefs[Keys.SERVER_URL].orEmpty(),
            deviceId = prefs[Keys.DEVICE_ID].orEmpty(),
            deviceName = prefs[Keys.DEVICE_NAME].orEmpty(),
            distributor = prefs[Keys.DISTRIBUTOR].orEmpty(),
            endpoint = prefs[Keys.ENDPOINT].orEmpty(),
            p256dh = prefs[Keys.P256DH].orEmpty(),
            auth = prefs[Keys.AUTH].orEmpty(),
            masterPushEnabled = prefs[Keys.MASTER_PUSH_ENABLED] ?: true,
            pushRegistered = prefs[Keys.PUSH_REGISTERED] ?: true,
            pendingGatewaySync = prefs[Keys.PENDING_GATEWAY_SYNC] ?: false,
            restorePushEnabledAfterReregister =
                prefs[Keys.RESTORE_PUSH_ENABLED_AFTER_REREGISTER] ?: false,
            pendingEnableOnSync = prefs[Keys.PENDING_ENABLE_ON_SYNC] ?: false,
            retentionDays = prefs[Keys.RETENTION_DAYS] ?: AppConfig.DEFAULT_RETENTION_DAYS,
        )
    }

    val isConfiguredFlow: Flow<Boolean> = configFlow.map { it.isConfigured }

    fun isTypeNotifyEnabledFlow(typeId: Int): Flow<Boolean> =
        context.dataStore.data.map { prefs ->
            prefs[Keys.typeNotifyEnabled(typeId)] ?: true
        }

    suspend fun saveRegistration(
        serverUrl: String,
        deviceId: String,
        deviceName: String,
        distributor: String,
        endpoint: String,
        enabled: Boolean,
        p256dh: String = "",
        auth: String = "",
    ) {
        context.dataStore.edit { prefs ->
            prefs[Keys.SERVER_URL] = serverUrl
            prefs[Keys.DEVICE_ID] = deviceId
            prefs[Keys.DEVICE_NAME] = deviceName
            prefs[Keys.DISTRIBUTOR] = distributor
            prefs[Keys.ENDPOINT] = endpoint
            prefs[Keys.P256DH] = p256dh
            prefs[Keys.AUTH] = auth
            prefs[Keys.MASTER_PUSH_ENABLED] = enabled
            prefs[Keys.PUSH_REGISTERED] = true
            prefs[Keys.PENDING_GATEWAY_SYNC] = false
            prefs[Keys.RESTORE_PUSH_ENABLED_AFTER_REREGISTER] = false
            prefs[Keys.PENDING_ENABLE_ON_SYNC] = false
        }
    }

    suspend fun markPushUnregistered(restoreEnabled: Boolean) {
        context.dataStore.edit { prefs ->
            prefs[Keys.PUSH_REGISTERED] = false
            prefs[Keys.MASTER_PUSH_ENABLED] = false
            prefs[Keys.RESTORE_PUSH_ENABLED_AFTER_REREGISTER] = restoreEnabled
            prefs[Keys.PENDING_ENABLE_ON_SYNC] = false
            prefs[Keys.PENDING_GATEWAY_SYNC] = true
        }
    }

    suspend fun savePendingPushEndpoint(
        endpoint: String,
        p256dh: String,
        auth: String,
        distributor: String,
        enableOnSync: Boolean,
    ) {
        context.dataStore.edit { prefs ->
            prefs[Keys.ENDPOINT] = endpoint
            prefs[Keys.P256DH] = p256dh
            prefs[Keys.AUTH] = auth
            if (distributor.isNotBlank()) {
                prefs[Keys.DISTRIBUTOR] = distributor
            }
            prefs[Keys.PUSH_REGISTERED] = true
            prefs[Keys.PENDING_GATEWAY_SYNC] = true
            prefs[Keys.PENDING_ENABLE_ON_SYNC] = enableOnSync
        }
    }

    suspend fun markGatewaySyncCompleted(enabled: Boolean?) {
        context.dataStore.edit { prefs ->
            if (enabled != null) {
                prefs[Keys.MASTER_PUSH_ENABLED] = enabled
            }
            prefs[Keys.PENDING_GATEWAY_SYNC] = false
            prefs[Keys.PENDING_ENABLE_ON_SYNC] = false
            if (prefs[Keys.PUSH_REGISTERED] != false) {
                prefs[Keys.RESTORE_PUSH_ENABLED_AFTER_REREGISTER] = false
            }
        }
    }

    suspend fun updateEndpoint(endpoint: String) {
        context.dataStore.edit { prefs ->
            prefs[Keys.ENDPOINT] = endpoint
        }
    }

    suspend fun setMasterPushEnabled(enabled: Boolean) {
        context.dataStore.edit { prefs ->
            prefs[Keys.MASTER_PUSH_ENABLED] = enabled
        }
    }

    suspend fun setRetentionDays(days: Int) {
        context.dataStore.edit { prefs ->
            prefs[Keys.RETENTION_DAYS] = days
        }
    }

    suspend fun setTypeNotifyEnabled(typeId: Int, enabled: Boolean) {
        context.dataStore.edit { prefs ->
            prefs[Keys.typeNotifyEnabled(typeId)] = enabled
        }
    }

    suspend fun clearRegistration() {
        context.dataStore.edit { prefs ->
            prefs.remove(Keys.SERVER_URL)
            prefs.remove(Keys.DEVICE_ID)
            prefs.remove(Keys.DEVICE_NAME)
            prefs.remove(Keys.DISTRIBUTOR)
            prefs.remove(Keys.ENDPOINT)
            prefs.remove(Keys.P256DH)
            prefs.remove(Keys.AUTH)
            prefs.remove(Keys.PUSH_REGISTERED)
            prefs.remove(Keys.PENDING_GATEWAY_SYNC)
            prefs.remove(Keys.RESTORE_PUSH_ENABLED_AFTER_REREGISTER)
            prefs.remove(Keys.PENDING_ENABLE_ON_SYNC)
            prefs[Keys.MASTER_PUSH_ENABLED] = true
        }
    }
}
