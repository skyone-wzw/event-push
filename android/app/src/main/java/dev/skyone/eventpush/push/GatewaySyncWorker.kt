// SPDX-FileCopyrightText: 2026 skyone-wzw
// SPDX-License-Identifier: AGPL-3.0-only

package dev.skyone.eventpush.push

import android.content.Context
import androidx.work.BackoffPolicy
import androidx.work.Constraints
import androidx.work.CoroutineWorker
import androidx.work.ExistingWorkPolicy
import androidx.work.NetworkType
import androidx.work.OneTimeWorkRequestBuilder
import androidx.work.WorkManager
import androidx.work.WorkerParameters
import dev.skyone.eventpush.EventPushApp
import dev.skyone.eventpush.data.network.GatewayException
import dev.skyone.eventpush.data.network.UpdateDeviceRequest
import kotlinx.coroutines.flow.first
import java.util.concurrent.TimeUnit

class GatewaySyncWorker(
    appContext: Context,
    params: WorkerParameters,
) : CoroutineWorker(appContext, params) {

    override suspend fun doWork(): Result {
        val app = applicationContext as EventPushApp
        val config = app.container.preferences.configFlow.first()
        if (!config.isConfigured || !config.pendingGatewaySync) {
            return Result.success()
        }

        val patch = if (!config.pushRegistered) {
            UpdateDeviceRequest(enabled = false)
        } else {
            val hasKeyPair = config.p256dh.isNotBlank() && config.auth.isNotBlank()
            UpdateDeviceRequest(
                endpoint = config.endpoint,
                p256dh = if (hasKeyPair) config.p256dh else null,
                auth = if (hasKeyPair) config.auth else null,
                distributor = config.distributor.takeIf { it.isNotBlank() },
                enabled = if (config.pendingEnableOnSync) true else null,
            )
        }

        val result = app.container.apiClient.updateDevice(
            baseUrl = config.serverUrl,
            deviceId = config.deviceId,
            patch = patch,
        )

        return result.fold(
            onSuccess = { info ->
                app.container.preferences.markGatewaySyncCompleted(info.enabled)
                Result.success()
            },
            onFailure = { error ->
                val statusCode = (error as? GatewayException)?.statusCode
                if (statusCode == 401 || statusCode == 403 || statusCode == 404) {
                    app.container.preferences.markGatewaySyncCompleted(null)
                    Result.failure()
                } else {
                    Result.retry()
                }
            },
        )
    }

    companion object {
        const val UNIQUE_WORK_NAME = "event_push_gateway_sync"

        fun enqueue(context: Context) {
            val constraints = Constraints.Builder()
                .setRequiredNetworkType(NetworkType.CONNECTED)
                .build()
            val request = OneTimeWorkRequestBuilder<GatewaySyncWorker>()
                .setConstraints(constraints)
                .setBackoffCriteria(BackoffPolicy.EXPONENTIAL, 15, TimeUnit.SECONDS)
                .build()
            WorkManager.getInstance(context.applicationContext).enqueueUniqueWork(
                UNIQUE_WORK_NAME,
                ExistingWorkPolicy.REPLACE,
                request,
            )
        }

        fun cancel(context: Context) {
            WorkManager.getInstance(context.applicationContext).cancelUniqueWork(UNIQUE_WORK_NAME)
        }
    }
}
