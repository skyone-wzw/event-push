// SPDX-FileCopyrightText: 2026 skyone-wzw
// SPDX-License-Identifier: AGPL-3.0-only

package dev.skyone.eventpush

import android.app.Application
import dev.skyone.eventpush.crypto.AndroidKeyStoreIdentitySigner
import dev.skyone.eventpush.crypto.DeviceIdentitySigner
import dev.skyone.eventpush.data.db.EventPushDatabase
import dev.skyone.eventpush.data.db.RetentionCleaner
import dev.skyone.eventpush.data.db.RetentionWorker
import dev.skyone.eventpush.data.network.GatewayApiClient
import dev.skyone.eventpush.data.prefs.AppPreferences
import dev.skyone.eventpush.events.EventDispatcher
import dev.skyone.eventpush.events.EventTypeRegistry
import dev.skyone.eventpush.events.types.BackupReportEventSpec
import dev.skyone.eventpush.events.types.PlainTextEventSpec
import dev.skyone.eventpush.push.NotificationHelper
import dev.skyone.eventpush.push.PushSyncManager
import dev.skyone.eventpush.push.RegistrationCoordinator
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.SupervisorJob
import kotlinx.coroutines.launch

class AppContainer(app: Application, val appScope: CoroutineScope) {
    val preferences = AppPreferences(app)
    val database = EventPushDatabase.build(app)
    val messageDao = database.messageDao()
    val identitySigner: DeviceIdentitySigner = AndroidKeyStoreIdentitySigner()
    val apiClient = GatewayApiClient(signer = identitySigner)
    val retentionCleaner = RetentionCleaner(messageDao, preferences)
    val notificationHelper = NotificationHelper(app)
    val registrationCoordinator = RegistrationCoordinator()
    val pushSyncManager = PushSyncManager(preferences, appScope)

    val eventTypeRegistry = EventTypeRegistry(
        specs = listOf(
            PlainTextEventSpec,
            BackupReportEventSpec,
        ),
    )

    val eventDispatcher = EventDispatcher(
        registry = eventTypeRegistry,
        messageDao = messageDao,
        retentionCleaner = retentionCleaner,
        preferences = preferences,
        notificationHelper = notificationHelper,
    )
}

class EventPushApp : Application() {
    lateinit var container: AppContainer
        private set

    private val appScope = CoroutineScope(SupervisorJob() + Dispatchers.IO)

    override fun onCreate() {
        super.onCreate()
        container = AppContainer(this, appScope)
        container.notificationHelper.ensureChannels(container.eventTypeRegistry.allSpecs())
        RetentionWorker.schedule(this)
        appScope.launch {
            container.retentionCleaner.cleanupIfNeeded()
        }
    }
}
