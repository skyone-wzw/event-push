// SPDX-FileCopyrightText: 2026 skyone-wzw
// SPDX-License-Identifier: AGPL-3.0-only

package dev.skyone.eventpush.push

import android.Manifest
import android.app.NotificationChannel
import android.app.NotificationManager
import android.app.PendingIntent
import android.content.Context
import android.content.Intent
import android.content.pm.PackageManager
import androidx.core.app.NotificationCompat
import androidx.core.app.NotificationManagerCompat
import androidx.core.content.ContextCompat
import dev.skyone.eventpush.MainActivity
import dev.skyone.eventpush.R
import dev.skyone.eventpush.events.EventTypeSpec

class NotificationHelper(private val context: Context) {

    fun ensureChannels(specs: List<EventTypeSpec>) {
        val manager = context.getSystemService(NotificationManager::class.java) ?: return
        specs.forEach { spec ->
            val channel = NotificationChannel(
                spec.channelId,
                spec.channelName,
                NotificationManager.IMPORTANCE_DEFAULT,
            )
            manager.createNotificationChannel(channel)
        }
    }

    fun showEventNotification(
        eventType: Int,
        channelId: String,
        eventId: String,
        title: String,
        body: String,
        bigText: String = body,
        source: String? = null,
        isUrgent: Boolean = false,
    ) {
        if (ContextCompat.checkSelfPermission(
                context,
                Manifest.permission.POST_NOTIFICATIONS,
            ) != PackageManager.PERMISSION_GRANTED
        ) {
            return
        }

        val intent = Intent(context, MainActivity::class.java).apply {
            flags = Intent.FLAG_ACTIVITY_SINGLE_TOP or Intent.FLAG_ACTIVITY_CLEAR_TOP
            putExtra(EXTRA_EVENT_TYPE, eventType)
            putExtra(EXTRA_EVENT_ID, eventId)
        }

        val pendingIntent = PendingIntent.getActivity(
            context,
            eventId.hashCode(),
            intent,
            PendingIntent.FLAG_UPDATE_CURRENT or PendingIntent.FLAG_IMMUTABLE,
        )

        val builder = NotificationCompat.Builder(context, channelId)
            .setSmallIcon(R.drawable.ic_notification)
            .setContentTitle(title)
            .setContentText(body)
            .setStyle(NotificationCompat.BigTextStyle().bigText(bigText))
            .setPriority(if (isUrgent) NotificationCompat.PRIORITY_HIGH else NotificationCompat.PRIORITY_DEFAULT)
            .setAutoCancel(true)
            .setContentIntent(pendingIntent)

        if (!source.isNullOrBlank()) {
            builder.setSubText(source)
        }

        NotificationManagerCompat.from(context).notify(eventId.hashCode(), builder.build())
    }

    companion object {
        const val EXTRA_EVENT_TYPE = "event_type"
        const val EXTRA_EVENT_ID = "event_id"
    }
}
