package dev.skyone.eventpush.ui.common

import java.time.Instant
import java.time.LocalDate
import java.time.ZoneId
import java.time.format.DateTimeFormatter

private val TIME_ONLY = DateTimeFormatter.ofPattern("HH:mm")
private val MONTH_DAY_TIME = DateTimeFormatter.ofPattern("MM-dd HH:mm")
private val FULL_DATE_TIME = DateTimeFormatter.ofPattern("yyyy-MM-dd HH:mm")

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

fun formatRetentionLabel(days: Int): String = when {
    days <= 0 -> "永久保留"
    else -> "$days 天"
}
