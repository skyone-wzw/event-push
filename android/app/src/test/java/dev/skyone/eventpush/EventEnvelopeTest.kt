// SPDX-FileCopyrightText: 2026 skyone-wzw
// SPDX-License-Identifier: AGPL-3.0-only

package dev.skyone.eventpush

import dev.skyone.eventpush.events.EventJson
import dev.skyone.eventpush.events.PayloadFrame
import dev.skyone.eventpush.events.types.BackupReportEventSpec
import dev.skyone.eventpush.events.types.BackupStatus
import dev.skyone.eventpush.events.types.BackupTaskStatus
import dev.skyone.eventpush.events.types.PlainTextEventSpec
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Assert.assertThrows
import org.junit.Test
import java.util.Base64

class EventEnvelopeTest {

    private fun wrapJson(json: String): ByteArray {
        val body = json.toByteArray(Charsets.UTF_8)
        return ByteArray(1 + body.size).also {
            it[0] = PayloadFrame.FORMAT_JSON
            body.copyInto(it, destinationOffset = 1)
        }
    }

    private fun fromB64Url(str: String): ByteArray = Base64.getUrlDecoder().decode(str)

    @Test
    fun parsesPlainTextRawJsonFrameWithIntegerType() {
        val json = """
            {
              "id": "evt-1",
              "timestamp": 1735265000000,
              "source": " backup ",
              "type": 1,
              "payload": {
                "title": "Done",
                "body": "Backup finished",
                "extra": 123
              }
            }
        """.trimIndent()

        val env = EventJson.decodeEnvelope(wrapJson(json))
        assertEquals("evt-1", env.id)
        assertEquals(1, env.type)
        assertEquals("backup", env.source)

        val payload = PlainTextEventSpec.decode(env.payload)
        assertEquals("Done", payload.title)
        assertEquals("Backup finished", payload.body)
    }

    @Test
    fun parsesRustCrossPlatformBrotliFrame() {
        val framed = fromB64Url(
            "AgvGAADE0DWVP90-glLDBxyyIo5f_Ng6XHdxQmEgXP2QhoEFwdf8mKY37POgKD31Ei5vqan9jJD4MMDxuhSIoUBVT_KpynEc1ezEC6IkK6qmO64HAl0pMHhVlAVF5nJH0Kp1ml4AA5Vpp069Zq0KuhzUAxgCQd0ZlGuOD2MEv9Pc90OhFXgtGAJHENdabRgYwVGOB7A0I_7Ty3u1-MLVz_n2fu0-qxMIRuuBX3DajIqkhW877U6r8gQ3IsPINCYiQdWpdMAHnQCWuQkBLbxMK5x2tplCoSgIHpZnEFwI86Q2bk2Y5CYTAwM",
        )
        val env = EventJson.decodeEnvelope(framed)
        assertEquals("0194e3f2-7c4d-7000-8000-123456789abc", env.id)
        assertEquals(2, env.type)
        assertEquals(1735265000000L, env.timestamp)
        assertEquals("backup-cron", env.source)

        val payload = BackupReportEventSpec.decode(env.payload)
        assertEquals(BackupStatus.FAILED, payload.status)
        assertEquals("server-01", payload.host)
        assertEquals(1735264800L, payload.startedAt)
        assertEquals(20L, payload.durationSecs)
        assertEquals(1735264820L, payload.effectiveFinishedAt())
        assertEquals("部分任务未完成", payload.message)
        assertEquals(3, payload.tasks.size)
        assertEquals(BackupTaskStatus.SUCCESS, payload.tasks[0].status)
        assertEquals(BackupTaskStatus.FAILED, payload.tasks[1].status)
        assertEquals(BackupTaskStatus.SKIPPED, payload.tasks[2].status)
    }

    @Test
    fun rejectsMalformedFramesAndBrotliBomb() {
        assertThrows(IllegalArgumentException::class.java) {
            PayloadFrame.unwrap(byteArrayOf())
        }
        assertThrows(IllegalArgumentException::class.java) {
            PayloadFrame.unwrap(byteArrayOf(0x01))
        }
        assertThrows(IllegalArgumentException::class.java) {
            PayloadFrame.unwrap(byteArrayOf(0x03, '{'.code.toByte(), '}'.code.toByte()))
        }
        assertThrows(Exception::class.java) {
            PayloadFrame.unwrap(byteArrayOf(0x02, 0xFF.toByte(), 0xFE.toByte(), 0xFD.toByte()))
        }
        // Rust-generated Brotli bomb (> 128 KiB decompressed)
        val bomb = fromB64Url("Aqv_AQFAIiweCyR3P8AAAw")
        assertThrows(IllegalArgumentException::class.java) {
            PayloadFrame.unwrap(bomb)
        }
    }

    @Test
    fun parsesUnknownFutureEventTypeEnvelopeSafely() {
        val json = """
            {
              "id": "evt-3",
              "timestamp": 1735265000000,
              "type": 99,
              "payload": {
                "detail_id": "abc-123"
              }
            }
        """.trimIndent()

        val env = EventJson.decodeEnvelope(wrapJson(json))
        assertEquals(99, env.type)
        assertNull(env.source)
    }

    @Test
    fun validatesTypesAndPayloadsStrictly() {
        assertThrows(IllegalArgumentException::class.java) {
            EventJson.decodeEnvelope(wrapJson("""{"id":"x","timestamp":1,"type":0,"payload":{}}"""))
        }

        // PlainText rejects blank body
        assertThrows(IllegalArgumentException::class.java) {
            val env = EventJson.decodeEnvelope(wrapJson("""{"id":"x","timestamp":1,"type":1,"payload":{"body":"   "}}"""))
            PlainTextEventSpec.decode(env.payload)
        }

        // BackupReport rejects string status, out-of-range status, blank host, negative duration
        assertNull(BackupReportEventSpec.decodeJson("""{"status":"failed","host":"srv"}"""))
        assertNull(BackupReportEventSpec.decodeJson("""{"status":"0","host":"srv"}"""))
        assertNull(BackupReportEventSpec.decodeJson("""{"status":3,"host":"srv"}"""))
        assertNull(BackupReportEventSpec.decodeJson("""{"status":0,"host":"  "}"""))
        assertNull(BackupReportEventSpec.decodeJson("""{"status":0,"host":"srv","duration_secs":-5}"""))
        assertNull(BackupReportEventSpec.decodeJson("""{"status":0,"host":"srv","started_at":-1}"""))
        assertNull(BackupReportEventSpec.decodeJson("""{"status":0,"host":"srv","tasks":[{"name":" ","status":0}]}"""))
        assertNull(BackupReportEventSpec.decodeJson("""{"status":0,"host":"srv","tasks":[{"name":"db","status":9}]}"""))
        assertNull(BackupReportEventSpec.decodeJson("{not valid json"))
    }

    @Test
    fun computesEffectiveFinishedAtForPartialBackupReport() {
        val rawPayload = """
            {
              "status": 2,
              "host": "server-01",
              "started_at": 1735264800,
              "duration_secs": 24,
              "message": "部分任务未执行",
              "tasks": [
                { "name": "database", "status": 0, "duration_secs": 3 },
                { "name": "files", "status": 1, "duration_secs": 21, "message": "exit=1" },
                { "name": "archive", "status": 2, "message": "unknown module" }
              ]
            }
        """.trimIndent()

        val payload = BackupReportEventSpec.decodeJson(rawPayload)!!
        assertEquals(BackupStatus.PARTIAL, payload.status)
        assertEquals(24L, payload.effectiveDurationSecs())
        assertEquals(1735264824L, payload.effectiveFinishedAt())

        val withoutDuration = BackupReportEventSpec.decodeJson("""{"status":0,"host":"h","started_at":100}""")!!
        assertNull(withoutDuration.effectiveFinishedAt())
    }
}
