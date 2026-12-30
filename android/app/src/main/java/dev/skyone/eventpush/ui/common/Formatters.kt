// SPDX-FileCopyrightText: 2026 skyone-wzw
// SPDX-License-Identifier: AGPL-3.0-only

package dev.skyone.eventpush.ui.common

import java.time.Instant
import java.time.LocalDate
import java.time.ZoneId
import java.time.format.DateTimeFormatter

private val TIME_ONLY = DateTimeFormatter.ofPattern("HH:mm")
private val TIME_SECONDS = DateTimeFormatter.ofPattern("HH:mm:ss")
private val MONTH_DAY_TIME = DateTimeFormatter.ofPattern("MM-dd HH:mm")
private val FULL_DATE_TIME = DateTimeFormatter.ofPattern("yyyy-MM-dd HH:mm")
private val FULL_DATE_TIME_SECONDS = DateTimeFormatter.ofPattern("yyyy-MM-dd HH:mm:ss")

fun formatTimestamp(epochMs: Long): String {
    val zone = ZoneId.systemDefault()
    val dateTime = Instant.ofEpochMilli(epochMs).atZone(zone)
    val today = LocalDate.now(zone)
    return when {
        dateTime.toLocalDate() == today -> dateTime.format(TIME_ONLY)
        dateTime.year == today.year -> dateTime.format(MONTH_DAY_TIME)
        else -> dateTime.format(FULL_DATE_TIME)
    }
}

fun formatDurationSecs(seconds: Long): String {
    val safe = seconds.coerceAtLeast(0L)
    val hours = safe / 3600L
    val minutes = (safe % 3600L) / 60L
    val secs = safe % 60L
    return when {
        hours > 0L -> "${hours}h ${minutes}m ${secs}s"
        minutes > 0L -> "${minutes}m ${secs}s"
        else -> "${secs}s"
    }
}

fun formatLocalDateTimeSeconds(
    epochSeconds: Long,
    zone: ZoneId = ZoneId.systemDefault(),
): String = Instant.ofEpochSecond(epochSeconds).atZone(zone).format(FULL_DATE_TIME_SECONDS)

fun formatTimeRange(
    startedAtSec: Long?,
    finishedAtSec: Long?,
    zone: ZoneId = ZoneId.systemDefault(),
): String? = when {
    startedAtSec == null && finishedAtSec == null -> null
    startedAtSec != null && finishedAtSec == null -> formatLocalDateTimeSeconds(startedAtSec, zone)
    startedAtSec == null && finishedAtSec != null -> formatLocalDateTimeSeconds(finishedAtSec, zone)
    else -> {
        val start = Instant.ofEpochSecond(startedAtSec!!).atZone(zone)
        val end = Instant.ofEpochSecond(finishedAtSec!!).atZone(zone)
        if (start.toLocalDate() == end.toLocalDate()) {
            "${start.format(FULL_DATE_TIME_SECONDS)} – ${end.format(TIME_SECONDS)}"
        } else {
            "${start.format(FULL_DATE_TIME_SECONDS)} – ${end.format(FULL_DATE_TIME_SECONDS)}"
        }
    }
}

fun formatRetentionLabel(days: Int): String = when {
    days <= 0 -> "永久保留"
    else -> "$days 天"
}
