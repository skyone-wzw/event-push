package dev.skyone.eventpush

import android.app.Application
import dev.skyone.eventpush.crypto.AndroidKeyStoreIdentitySigner
import dev.skyone.eventpush.crypto.DeviceIdentitySigner
import dev.skyone.eventpush.data.db.EventPushDatabase
import dev.skyone.eventpush.data.db.RetentionCleaner
import dev.skyone.eventpush.data.db.RetentionWorker
import dev.skyone.eventpush.data.network.GatewayApiClient
import dev.skyone.eventpush.data.prefs.AppPreferences
import dev.skyone.eventpush.events.BackupReportEventHandler
import dev.skyone.eventpush.events.EventTypeRegistry
import dev.skyone.eventpush.events.PlainTextEventHandler
import dev.skyone.eventpush.push.NotificationHelper
import dev.skyone.eventpush.push.RegistrationCoordinator
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.SupervisorJob
import kotlinx.coroutines.launch

class AppContainer(app: Application) {
    val preferences = AppPreferences(app)
    val database = EventPushDatabase.build(app)
    val messageDao = database.messageDao()
    val identitySigner: DeviceIdentitySigner = AndroidKeyStoreIdentitySigner()
    val apiClient = GatewayApiClient(signer = identitySigner)
    val retentionCleaner = RetentionCleaner(messageDao, preferences)
    val notificationHelper = NotificationHelper(app)
    val registrationCoordinator = RegistrationCoordinator()

    val eventTypeRegistry = EventTypeRegistry(
        handlers = listOf(
            PlainTextEventHandler(
                messageDao = messageDao,
                retentionCleaner = retentionCleaner,
                preferences = preferences,
                notificationHelper = notificationHelper,
            ),
            BackupReportEventHandler(
                messageDao = messageDao,
                retentionCleaner = retentionCleaner,
                preferences = preferences,
                notificationHelper = notificationHelper,
            ),
        ),
    )
}

class EventPushApp : Application() {
    lateinit var container: AppContainer
        private set

    private val appScope = CoroutineScope(SupervisorJob() + Dispatchers.IO)

    override fun onCreate() {
        super.onCreate()
        container = AppContainer(this)
        container.notificationHelper.ensureChannels(container.eventTypeRegistry.allHandlers())
        RetentionWorker.schedule(this)
        appScope.launch {
            container.retentionCleaner.cleanupIfNeeded()
        }
    }
}
