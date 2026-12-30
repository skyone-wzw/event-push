// SPDX-FileCopyrightText: 2026 skyone-wzw
// SPDX-License-Identifier: AGPL-3.0-only

package dev.skyone.eventpush

import android.content.Intent
import android.os.Bundle
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.activity.enableEdgeToEdge
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Surface
import androidx.compose.runtime.mutableStateOf
import androidx.compose.ui.Modifier
import dev.skyone.eventpush.push.NotificationHelper
import dev.skyone.eventpush.ui.navigation.AppNavHost
import dev.skyone.eventpush.ui.navigation.DeepLinkTarget
import dev.skyone.eventpush.ui.theme.EventPushTheme

class MainActivity : ComponentActivity() {
    private val pendingDeepLink = mutableStateOf<DeepLinkTarget?>(null)

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        enableEdgeToEdge()
        pendingDeepLink.value = extractDeepLink(intent)

        val container = (application as EventPushApp).container
        setContent {
            EventPushTheme {
                Surface(
                    modifier = Modifier.fillMaxSize(),
                    color = MaterialTheme.colorScheme.background,
                ) {
                    AppNavHost(
                        container = container,
                        deepLink = pendingDeepLink.value,
                        onDeepLinkConsumed = { pendingDeepLink.value = null },
                    )
                }
            }
        }
    }

    override fun onStart() {
        super.onStart()
        (application as EventPushApp).container.pushSyncManager.reconcileOnAppOpen(applicationContext)
    }

    override fun onNewIntent(intent: Intent) {
        super.onNewIntent(intent)
        setIntent(intent)
        extractDeepLink(intent)?.let { target ->
            pendingDeepLink.value = target
        }
    }

    private fun extractDeepLink(intent: Intent?): DeepLinkTarget? {
        if (intent == null || !intent.hasExtra(NotificationHelper.EXTRA_EVENT_TYPE)) {
            return null
        }
        val typeId = intent.getIntExtra(NotificationHelper.EXTRA_EVENT_TYPE, 0)
        val id = intent.getStringExtra(NotificationHelper.EXTRA_EVENT_ID)
        intent.removeExtra(NotificationHelper.EXTRA_EVENT_TYPE)
        intent.removeExtra(NotificationHelper.EXTRA_EVENT_ID)
        if (typeId <= 0) {
            return null
        }
        return DeepLinkTarget(typeId = typeId, messageId = id)
    }
}
