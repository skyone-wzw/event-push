package dev.skyone.eventpush

import dev.skyone.eventpush.events.EventJson
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Test

class EventEnvelopeTest {

    @Test
    fun parsesPlainTextWithOptionalFieldsPresent() {
        val json = """
            {
              "v": 1,
              "id": "evt-1",
              "timestamp": 1735265000000,
              "source": "backup",
              "type": "plain_text",
              "payload": {
                "title": "Done",
                "body": "Backup finished",
                "extra": 123
              }
            }
        """.trimIndent()

        val env = EventJson.decodeEnvelope(json.toByteArray(Charsets.UTF_8))
        assertEquals(1, env.v)
        assertEquals("evt-1", env.id)
        assertEquals("plain_text", env.type)
        assertEquals("backup", env.source)

        val payload = EventJson.decodePlainTextPayload(env)
        assertEquals("Done", payload.title)
        assertEquals("Backup finished", payload.body)
    }

    @Test
    fun parsesPlainTextWithOptionalFieldsMissing() {
        val json = """
            {
              "v": 1,
              "id": "evt-2",
              "timestamp": 1735265000000,
              "type": "plain_text",
              "payload": {
                "body": "Only body"
              }
            }
        """.trimIndent()

        val env = EventJson.decodeEnvelope(json.toByteArray(Charsets.UTF_8))
        assertNull(env.source)
        val payload = EventJson.decodePlainTextPayload(env)
        assertEquals("", payload.title)
        assertEquals("Only body", payload.body)
    }

    @Test
    fun parsesUnknownFutureEventTypeEnvelopeSafely() {
        val json = """
            {
              "v": 1,
              "id": "evt-3",
              "timestamp": 1735265000000,
              "type": "server_alert",
              "payload": {
                "detail_id": "abc-123"
              }
            }
        """.trimIndent()

        val env = EventJson.decodeEnvelope(json.toByteArray(Charsets.UTF_8))
        assertEquals("server_alert", env.type)
    }
}
