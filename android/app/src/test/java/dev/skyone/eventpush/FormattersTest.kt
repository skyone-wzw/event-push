// SPDX-FileCopyrightText: 2026 skyone-wzw
// SPDX-License-Identifier: AGPL-3.0-only

package dev.skyone.eventpush

import dev.skyone.eventpush.ui.common.formatDurationSecs
import dev.skyone.eventpush.ui.common.formatLocalDateTimeSeconds
import dev.skyone.eventpush.ui.common.formatTimeRange
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Test
import java.time.Instant
import java.time.ZoneId

class FormattersTest {

    @Test
    fun formatsDurationsAcrossSecondsMinutesHours() {
        assertEquals("0s", formatDurationSecs(-5))
        assertEquals("0s", formatDurationSecs(0))
        assertEquals("20s", formatDurationSecs(20))
        assertEquals("1m 0s", formatDurationSecs(60))
        assertEquals("2m 15s", formatDurationSecs(135))
        assertEquals("1h 2m 3s", formatDurationSecs(3723))
    }

    @Test
    fun formatsTimeRangeSameDayAndCrossDayInTargetTimezone() {
        val shanghai = ZoneId.of("Asia/Shanghai")
        val utc = ZoneId.of("UTC")

        // 2025-01-16 02:00:01+08:00 == 2025-01-15 18:00:01Z
        val start = Instant.parse("2025-01-15T18:00:01Z").epochSecond
        val endSameDay = Instant.parse("2025-01-15T18:00:21Z").epochSecond
        val endCrossDayUtc = Instant.parse("2025-01-16T01:05:10Z").epochSecond

        assertEquals("2025-01-16 02:00:01", formatLocalDateTimeSeconds(start, shanghai))
        assertEquals("2025-01-15 18:00:01", formatLocalDateTimeSeconds(start, utc))

        assertEquals(
            "2025-01-16 02:00:01 – 02:00:21",
            formatTimeRange(start, endSameDay, shanghai),
        )
        assertEquals(
            "2025-01-15 18:00:01 – 2025-01-16 01:05:10",
            formatTimeRange(start, endCrossDayUtc, utc),
        )
        assertEquals(
            "2025-01-16 02:00:01",
            formatTimeRange(start, null, shanghai),
        )
        assertNull(formatTimeRange(null, null, shanghai))
    }
}
