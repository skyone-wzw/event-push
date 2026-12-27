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
    val clientToken: String = "",
    val deviceId: String = "",
    val deviceName: String = "",
    val distributor: String = "",
    val endpoint: String = "",
    val aesKeyB64: String = "",
    val masterPushEnabled: Boolean = true,
    val retentionDays: Int = DEFAULT_RETENTION_DAYS,
) {
    val isConfigured: Boolean
        get() = serverUrl.isNotBlank() &&
            clientToken.isNotBlank() &&
            deviceId.isNotBlank() &&
            aesKeyB64.isNotBlank()

    companion object {
        const val DEFAULT_RETENTION_DAYS = 7
        val RETENTION_OPTIONS = listOf(1, 3, 7, 14, 30, 90, 0)
    }
}

class AppPreferences(private val context: Context) {
    private object Keys {
        val SERVER_URL = stringPreferencesKey("server_url")
        val CLIENT_TOKEN = stringPreferencesKey("client_token")
        val DEVICE_ID = stringPreferencesKey("device_id")
        val DEVICE_NAME = stringPreferencesKey("device_name")
        val DISTRIBUTOR = stringPreferencesKey("distributor")
        val ENDPOINT = stringPreferencesKey("endpoint")
        val AES_KEY_B64 = stringPreferencesKey("aes_key_b64")
        val MASTER_PUSH_ENABLED = booleanPreferencesKey("master_push_enabled")
        val RETENTION_DAYS = intPreferencesKey("retention_days")

        fun typeNotifyEnabled(typeKey: String) =
            booleanPreferencesKey("type_${typeKey}_notify_enabled")
    }

    val configFlow: Flow<AppConfig> = context.dataStore.data.map { prefs ->
        AppConfig(
            serverUrl = prefs[Keys.SERVER_URL].orEmpty(),
            clientToken = prefs[Keys.CLIENT_TOKEN].orEmpty(),
            deviceId = prefs[Keys.DEVICE_ID].orEmpty(),
            deviceName = prefs[Keys.DEVICE_NAME].orEmpty(),
            distributor = prefs[Keys.DISTRIBUTOR].orEmpty(),
            endpoint = prefs[Keys.ENDPOINT].orEmpty(),
            aesKeyB64 = prefs[Keys.AES_KEY_B64].orEmpty(),
            masterPushEnabled = prefs[Keys.MASTER_PUSH_ENABLED] ?: true,
            retentionDays = prefs[Keys.RETENTION_DAYS] ?: AppConfig.DEFAULT_RETENTION_DAYS,
        )
    }

    val isConfiguredFlow: Flow<Boolean> = configFlow.map { it.isConfigured }

    fun isTypeNotifyEnabledFlow(typeKey: String): Flow<Boolean> =
        context.dataStore.data.map { prefs ->
            prefs[Keys.typeNotifyEnabled(typeKey)] ?: true
        }

    suspend fun saveRegistration(
        serverUrl: String,
        clientToken: String,
        deviceId: String,
        deviceName: String,
        distributor: String,
        endpoint: String,
        aesKeyB64: String,
        enabled: Boolean,
    ) {
        context.dataStore.edit { prefs ->
            prefs[Keys.SERVER_URL] = serverUrl
            prefs[Keys.CLIENT_TOKEN] = clientToken
            prefs[Keys.DEVICE_ID] = deviceId
            prefs[Keys.DEVICE_NAME] = deviceName
            prefs[Keys.DISTRIBUTOR] = distributor
            prefs[Keys.ENDPOINT] = endpoint
            prefs[Keys.AES_KEY_B64] = aesKeyB64
            prefs[Keys.MASTER_PUSH_ENABLED] = enabled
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

    suspend fun setTypeNotifyEnabled(typeKey: String, enabled: Boolean) {
        context.dataStore.edit { prefs ->
            prefs[Keys.typeNotifyEnabled(typeKey)] = enabled
        }
    }

    suspend fun clearRegistration() {
        context.dataStore.edit { prefs ->
            prefs.remove(Keys.SERVER_URL)
            prefs.remove(Keys.CLIENT_TOKEN)
            prefs.remove(Keys.DEVICE_ID)
            prefs.remove(Keys.DEVICE_NAME)
            prefs.remove(Keys.DISTRIBUTOR)
            prefs.remove(Keys.ENDPOINT)
            prefs.remove(Keys.AES_KEY_B64)
            prefs[Keys.MASTER_PUSH_ENABLED] = true
        }
    }
}
