package dev.skyone.eventpush.events

import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.outlined.Backup
import androidx.compose.ui.graphics.vector.ImageVector
import dev.skyone.eventpush.data.db.MessageDao
import dev.skyone.eventpush.data.db.MessageEntity
import dev.skyone.eventpush.data.db.RetentionCleaner
import dev.skyone.eventpush.data.prefs.AppPreferences
import dev.skyone.eventpush.push.NotificationHelper
import dev.skyone.eventpush.ui.common.formatDurationSecs
import kotlinx.coroutines.flow.first

class BackupReportEventHandler(
    private val messageDao: MessageDao,
    private val retentionCleaner: RetentionCleaner,
    private val preferences: AppPreferences,
    private val notificationHelper: NotificationHelper,
) : EventTypeHandler {
    override val typeKey: String = TYPE_KEY
    override val displayName: String = "备份通知"
    override val icon: ImageVector = Icons.Outlined.Backup
    override val channelId: String = "event_type_backup_report"
    override val channelName: String = "备份通知"

    override suspend fun handleIncoming(envelope: RawEventEnvelope) {
        val payload = EventJson.decodeBackupReportPayload(envelope)
        val now = System.currentTimeMillis()
        val title = buildSummaryTitle(payload)
        val body = buildSummaryBody(payload)
        val inserted = messageDao.insertIgnore(
            MessageEntity(
                id = envelope.id,
                type = TYPE_KEY,
                title = title,
                body = body,
                source = envelope.source,
                rawPayloadJson = envelope.payload.toString(),
                createdAt = envelope.timestamp,
                receivedAt = now,
                isRead = false,
            ),
        )
        retentionCleaner.cleanupIfNeeded(now)

        if (inserted != -1L && preferences.isTypeNotifyEnabledFlow(TYPE_KEY).first()) {
            notificationHelper.showEventNotification(
                eventType = TYPE_KEY,
                channelId = channelId,
                eventId = envelope.id,
                title = title,
                body = body,
                bigText = buildNotificationBigText(payload),
                source = envelope.source,
            )
        }
    }

    companion object {
        const val TYPE_KEY = "backup_report"

        fun statusLabel(status: BackupStatus): String = when (status) {
            BackupStatus.SUCCESS -> "备份成功"
            BackupStatus.PARTIAL -> "部分失败"
            BackupStatus.FAILED -> "备份失败"
        }

        fun buildSummaryTitle(payload: BackupReportPayload): String {
            val host = payload.host.trim()
            val label = statusLabel(payload.status)
            return if (host.isNotEmpty()) "$host · $label" else label
        }

        fun buildSummaryBody(payload: BackupReportPayload): String {
            val taskSummary = if (payload.tasks.isNotEmpty()) {
                val okCount = payload.tasks.count { it.status == BackupTaskStatus.SUCCESS }
                val failCount = payload.tasks.count { it.status == BackupTaskStatus.FAILED }
                val skipCount = payload.tasks.count { it.status == BackupTaskStatus.SKIPPED }
                if (failCount == 0 && skipCount == 0) {
                    "$okCount 项全部成功"
                } else {
                    buildList {
                        if (okCount > 0) add("$okCount 成功")
                        if (failCount > 0) add("$failCount 失败")
                        if (skipCount > 0) add("$skipCount 跳过")
                    }.joinToString(" · ")
                }
            } else {
                payload.message?.trim()?.takeIf { it.isNotEmpty() }
            }

            val duration = payload.effectiveDurationSecs()?.let(::formatDurationSecs)
            return when {
                taskSummary != null && duration != null -> "$taskSummary · $duration"
                taskSummary != null -> taskSummary
                duration != null -> "耗时 $duration"
                else -> statusLabel(payload.status)
            }
        }

        fun buildNotificationBigText(payload: BackupReportPayload): String = buildString {
            append(buildSummaryBody(payload))
            val msg = payload.message?.trim()?.takeIf { it.isNotEmpty() }
            if (payload.tasks.isNotEmpty() && msg != null) {
                append('\n')
                append(msg)
            }
            payload.tasks.forEach { task ->
                append('\n')
                val prefix = when (task.status) {
                    BackupTaskStatus.SUCCESS -> "✓"
                    BackupTaskStatus.FAILED -> "✗"
                    BackupTaskStatus.SKIPPED -> "–"
                }
                append(prefix)
                append(' ')
                append(task.name)
                task.durationSecs?.let { secs ->
                    append(" (")
                    append(formatDurationSecs(secs))
                    append(')')
                }
                val taskMsg = task.message?.trim()?.takeIf { it.isNotEmpty() }
                if (taskMsg != null) {
                    append(" · ")
                    append(taskMsg)
                }
            }
        }
    }
}
