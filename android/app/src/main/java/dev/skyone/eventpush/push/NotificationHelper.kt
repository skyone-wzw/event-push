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
import dev.skyone.eventpush.events.EventTypeHandler
import dev.skyone.eventpush.events.PlainTextEventHandler

class NotificationHelper(private val context: Context) {

    fun ensureChannels(handlers: List<EventTypeHandler>) {
        val manager = context.getSystemService(NotificationManager::class.java) ?: return
        handlers.forEach { handler ->
            val channel = NotificationChannel(
                handler.channelId,
                handler.channelName,
                NotificationManager.IMPORTANCE_DEFAULT,
            )
            manager.createNotificationChannel(channel)
        }
    }

    fun showPlainTextNotification(
        channelId: String,
        eventId: String,
        title: String,
        body: String,
        source: String?,
    ) {
        showEventNotification(
            eventType = PlainTextEventHandler.TYPE_KEY,
            channelId = channelId,
            eventId = eventId,
            title = title,
            body = body,
            bigText = body,
            source = source,
        )
    }

    fun showEventNotification(
        eventType: String,
        channelId: String,
        eventId: String,
        title: String,
        body: String,
        bigText: String = body,
        source: String? = null,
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
            .setPriority(NotificationCompat.PRIORITY_DEFAULT)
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
