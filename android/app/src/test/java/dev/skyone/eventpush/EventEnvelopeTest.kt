package dev.skyone.eventpush

import dev.skyone.eventpush.events.BackupStatus
import dev.skyone.eventpush.events.BackupTaskStatus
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

    @Test
    fun parsesBackupReportWithFullFields() {
        val json = """
            {
              "v": 1,
              "id": "evt-backup-1",
              "timestamp": 1735264820000,
              "source": "backup-cron",
              "type": "backup_report",
              "payload": {
                "status": "success",
                "host": "server-01",
                "started_at": 1735264800,
                "finished_at": 1735264820,
                "duration_secs": 20,
                "tasks": [
                  { "name": "database", "status": "success", "duration_secs": 3 },
                  { "name": "files", "status": "success", "duration_secs": 15 },
                  { "name": "config", "status": "success", "duration_secs": 2 }
                ]
              }
            }
        """.trimIndent()

        val env = EventJson.decodeEnvelope(json.toByteArray(Charsets.UTF_8))
        assertEquals("backup_report", env.type)
        val payload = EventJson.decodeBackupReportPayload(env)
        assertEquals(BackupStatus.SUCCESS, payload.status)
        assertEquals("server-01", payload.host)
        assertEquals(1735264800L, payload.startedAt)
        assertEquals(1735264820L, payload.finishedAt)
        assertEquals(20L, payload.effectiveDurationSecs())
        assertEquals(3, payload.tasks.size)
        assertEquals("database", payload.tasks[0].name)
        assertEquals(BackupTaskStatus.SUCCESS, payload.tasks[0].status)
        assertEquals(3L, payload.tasks[0].durationSecs)
    }

    @Test
    fun parsesBackupReportWithFailedTasksAndOptionalFields() {
        val rawPayload = """
            {
              "status": "failed",
              "host": "server-01",
              "started_at": 1735264800,
              "finished_at": 1735264824,
              "message": "部分任务未执行",
              "tasks": [
                { "name": "database", "status": "success", "duration_secs": 3 },
                { "name": "files", "status": "failed", "duration_secs": 21, "message": "exit=1" },
                { "name": "archive", "status": "skipped", "message": "unknown module" }
              ]
            }
        """.trimIndent()

        val payload = EventJson.decodeBackupReportPayloadJson(rawPayload)!!
        assertEquals(BackupStatus.FAILED, payload.status)
        assertNull(payload.durationSecs)
        assertEquals(24L, payload.effectiveDurationSecs())
        assertEquals("部分任务未执行", payload.message)
        assertEquals(BackupTaskStatus.FAILED, payload.tasks[1].status)
        assertEquals("exit=1", payload.tasks[1].message)
        assertEquals(BackupTaskStatus.SKIPPED, payload.tasks[2].status)
        assertNull(payload.tasks[2].durationSecs)
    }

    @Test
    fun returnsNullForInvalidBackupReportJson() {
        assertNull(EventJson.decodeBackupReportPayloadJson("{not valid json"))
    }
}
