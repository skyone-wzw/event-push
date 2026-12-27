package dev.skyone.eventpush.events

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
}
