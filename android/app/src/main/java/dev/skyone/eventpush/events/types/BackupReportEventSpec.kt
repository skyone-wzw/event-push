// SPDX-FileCopyrightText: 2026 skyone-wzw
// SPDX-License-Identifier: AGPL-3.0-only

package dev.skyone.eventpush.events.types

import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.outlined.Backup
import androidx.compose.runtime.Composable
import androidx.compose.ui.graphics.vector.ImageVector
import dev.skyone.eventpush.AppContainer
import dev.skyone.eventpush.events.EventJson
import dev.skyone.eventpush.events.EventTypeSpec
import dev.skyone.eventpush.events.ParsedEvent
import dev.skyone.eventpush.ui.backup.BackupHistoryScreen
import dev.skyone.eventpush.ui.common.formatDurationSecs
import kotlinx.serialization.KSerializer
import kotlinx.serialization.SerialName
import kotlinx.serialization.Serializable
import kotlinx.serialization.SerializationException
import kotlinx.serialization.descriptors.PrimitiveKind
import kotlinx.serialization.descriptors.PrimitiveSerialDescriptor
import kotlinx.serialization.descriptors.SerialDescriptor
import kotlinx.serialization.encoding.Decoder
import kotlinx.serialization.encoding.Encoder
import kotlinx.serialization.json.JsonDecoder
import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.JsonPrimitive
import kotlinx.serialization.json.intOrNull

@Serializable(with = BackupStatusSerializer::class)
enum class BackupStatus(val code: Int) {
    SUCCESS(0),
    FAILED(1),
    PARTIAL(2);

    companion object {
        fun fromCode(code: Int): BackupStatus =
            entries.firstOrNull { it.code == code }
                ?: throw SerializationException("Unknown BackupStatus code: $code")
    }
}

object BackupStatusSerializer : KSerializer<BackupStatus> {
    override val descriptor: SerialDescriptor =
        PrimitiveSerialDescriptor("BackupStatus", PrimitiveKind.INT)

    override fun serialize(encoder: Encoder, value: BackupStatus) {
        encoder.encodeInt(value.code)
    }

    override fun deserialize(decoder: Decoder): BackupStatus {
        val code = decodeStrictInt(decoder, "BackupStatus")
        return BackupStatus.fromCode(code)
    }
}

@Serializable(with = BackupTaskStatusSerializer::class)
enum class BackupTaskStatus(val code: Int) {
    SUCCESS(0),
    FAILED(1),
    SKIPPED(2);

    companion object {
        fun fromCode(code: Int): BackupTaskStatus =
            entries.firstOrNull { it.code == code }
                ?: throw SerializationException("Unknown BackupTaskStatus code: $code")
    }
}

object BackupTaskStatusSerializer : KSerializer<BackupTaskStatus> {
    override val descriptor: SerialDescriptor =
        PrimitiveSerialDescriptor("BackupTaskStatus", PrimitiveKind.INT)

    override fun serialize(encoder: Encoder, value: BackupTaskStatus) {
        encoder.encodeInt(value.code)
    }

    override fun deserialize(decoder: Decoder): BackupTaskStatus {
        val code = decodeStrictInt(decoder, "BackupTaskStatus")
        return BackupTaskStatus.fromCode(code)
    }
}

private fun decodeStrictInt(decoder: Decoder, name: String): Int {
    if (decoder is JsonDecoder) {
        val element = decoder.decodeJsonElement()
        if (element !is JsonPrimitive || element.isString) {
            throw SerializationException("$name must be a JSON integer")
        }
        return element.intOrNull
            ?: throw SerializationException("$name must be a valid integer")
    }
    return decoder.decodeInt()
}

@Serializable
data class BackupTask(
    val name: String,
    val status: BackupTaskStatus,
    @SerialName("duration_secs") val durationSecs: Long? = null,
    val message: String? = null,
)

@Serializable
data class BackupReportPayload(
    val status: BackupStatus,
    val host: String,
    @SerialName("started_at") val startedAt: Long? = null,
    @SerialName("duration_secs") val durationSecs: Long? = null,
    val message: String? = null,
    val tasks: List<BackupTask> = emptyList(),
) {
    fun effectiveDurationSecs(): Long? = durationSecs?.takeIf { it >= 0L }

    fun effectiveFinishedAt(): Long? {
        val start = startedAt ?: return null
        val duration = effectiveDurationSecs() ?: return null
        return if (start >= 0L) start + duration else null
    }
}

object BackupReportEventSpec : EventTypeSpec {
    const val TYPE_ID = 2

    override val typeId: Int = TYPE_ID
    override val displayName: String = "备份通知"
    override val icon: ImageVector = Icons.Outlined.Backup

    fun decode(obj: JsonObject): BackupReportPayload {
        val raw = EventJson.codec.decodeFromJsonElement(BackupReportPayload.serializer(), obj)
        return validateAndNormalize(raw)
    }

    fun decodeJson(rawJson: String): BackupReportPayload? =
        runCatching {
            val raw = EventJson.codec.decodeFromString(BackupReportPayload.serializer(), rawJson)
            validateAndNormalize(raw)
        }.getOrNull()

    private fun validateAndNormalize(raw: BackupReportPayload): BackupReportPayload {
        val host = raw.host.trim()
        require(host.isNotEmpty()) { "backup_report host must not be empty" }
        raw.startedAt?.let { require(it >= 0L) { "backup_report started_at must be non-negative" } }
        raw.durationSecs?.let { require(it >= 0L) { "backup_report duration_secs must be non-negative" } }
        val tasks = raw.tasks.map { task ->
            val name = task.name.trim()
            require(name.isNotEmpty()) { "backup_report task name must not be empty" }
            task.durationSecs?.let {
                require(it >= 0L) { "backup_report task duration_secs must be non-negative" }
            }
            task.copy(
                name = name,
                message = task.message?.trim()?.takeIf { it.isNotEmpty() },
            )
        }
        return raw.copy(
            host = host,
            message = raw.message?.trim()?.takeIf { it.isNotEmpty() },
            tasks = tasks,
        )
    }

    override fun parsePayload(payload: JsonObject): ParsedEvent {
        val decoded = decode(payload)
        return ParsedEvent(
            title = buildSummaryTitle(decoded),
            body = buildSummaryBody(decoded),
            notificationBody = buildNotificationBigText(decoded),
            isUrgent = decoded.status == BackupStatus.FAILED,
        )
    }

    @Composable
    override fun HistoryScreen(
        container: AppContainer,
        highlightId: String?,
        onNavigateBack: () -> Unit,
    ) {
        BackupHistoryScreen(
            container = container,
            highlightId = highlightId,
            onNavigateBack = onNavigateBack,
        )
    }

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
