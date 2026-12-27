package dev.skyone.eventpush.events

import kotlinx.serialization.SerialName
import kotlinx.serialization.Serializable
import kotlinx.serialization.json.Json
import kotlinx.serialization.json.JsonObject

@Serializable
data class RawEventEnvelope(
    val v: Int = 1,
    val id: String,
    val type: String,
    val timestamp: Long,
    val source: String? = null,
    val payload: JsonObject,
)

@Serializable
data class PlainTextPayload(
    val title: String = "",
    val body: String,
)

@Serializable
enum class BackupStatus {
    @SerialName("success") SUCCESS,
    @SerialName("partial") PARTIAL,
    @SerialName("failed") FAILED,
}

@Serializable
enum class BackupTaskStatus {
    @SerialName("success") SUCCESS,
    @SerialName("failed") FAILED,
    @SerialName("skipped") SKIPPED,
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
    @SerialName("finished_at") val finishedAt: Long? = null,
    @SerialName("duration_secs") val durationSecs: Long? = null,
    val message: String? = null,
    val tasks: List<BackupTask> = emptyList(),
) {
    fun effectiveDurationSecs(): Long? =
        durationSecs ?: if (startedAt != null && finishedAt != null && finishedAt >= startedAt) {
            finishedAt - startedAt
        } else {
            null
        }
}

object EventJson {
    val codec: Json = Json {
        ignoreUnknownKeys = true
        encodeDefaults = false
        explicitNulls = false
    }

    fun decodeEnvelope(bytes: ByteArray): RawEventEnvelope =
        codec.decodeFromString(bytes.toString(Charsets.UTF_8))

    fun decodePlainTextPayload(envelope: RawEventEnvelope): PlainTextPayload =
        codec.decodeFromJsonElement(PlainTextPayload.serializer(), envelope.payload)

    fun decodeBackupReportPayload(envelope: RawEventEnvelope): BackupReportPayload =
        codec.decodeFromJsonElement(BackupReportPayload.serializer(), envelope.payload)

    fun decodeBackupReportPayloadJson(rawJson: String): BackupReportPayload? =
        runCatching {
            codec.decodeFromString(BackupReportPayload.serializer(), rawJson)
        }.getOrNull()
}
