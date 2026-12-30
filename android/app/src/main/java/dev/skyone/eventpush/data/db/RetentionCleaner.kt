// SPDX-FileCopyrightText: 2026 skyone-wzw
// SPDX-License-Identifier: AGPL-3.0-only

package dev.skyone.eventpush.data.db

import dev.skyone.eventpush.data.prefs.AppPreferences
import kotlinx.coroutines.flow.first

class RetentionCleaner(
    private val messageDao: MessageDao,
    private val preferences: AppPreferences,
) {
    suspend fun cleanupIfNeeded(nowMs: Long = System.currentTimeMillis()): Int {
        val retentionDays = preferences.configFlow.first().retentionDays
        val cutoff = cutoffEpochMs(nowMs, retentionDays) ?: return 0
        return messageDao.deleteOlderThan(cutoff)
    }

    companion object {
        private const val MILLIS_PER_DAY = 86_400_000L

        fun cutoffEpochMs(nowMs: Long, retentionDays: Int): Long? {
            if (retentionDays <= 0) return null
            return nowMs - retentionDays * MILLIS_PER_DAY
        }
    }
}
