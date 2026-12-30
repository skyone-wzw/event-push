// SPDX-FileCopyrightText: 2026 skyone-wzw
// SPDX-License-Identifier: AGPL-3.0-only

package dev.skyone.eventpush.events

import kotlinx.serialization.Serializable
import kotlinx.serialization.json.Json
import kotlinx.serialization.json.JsonObject

@Serializable
data class RawEventEnvelope(
    val id: String,
    val type: Int,
    val timestamp: Long,
    val source: String? = null,
    val payload: JsonObject,
)

object EventJson {
    val codec: Json = Json {
        ignoreUnknownKeys = true
        encodeDefaults = false
        explicitNulls = false
    }

    fun decodeEnvelope(framedBytes: ByteArray): RawEventEnvelope {
        val jsonBytes = PayloadFrame.unwrap(framedBytes)
        val env: RawEventEnvelope = codec.decodeFromString(jsonBytes.toString(Charsets.UTF_8))
        val trimmedId = env.id.trim()
        require(trimmedId.isNotEmpty()) { "Envelope id must not be empty" }
        require(env.type > 0) { "Envelope type must be a positive integer" }
        val normalizedSource = env.source?.trim()?.takeIf { it.isNotEmpty() }
        return env.copy(id = trimmedId, source = normalizedSource)
    }
}
