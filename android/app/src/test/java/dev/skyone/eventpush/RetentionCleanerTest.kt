// SPDX-FileCopyrightText: 2026 skyone-wzw
// SPDX-License-Identifier: AGPL-3.0-only

package dev.skyone.eventpush

import dev.skyone.eventpush.data.db.RetentionCleaner
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Test

class RetentionCleanerTest {

    @Test
    fun computesCutoffForPositiveDays() {
        val now = 1_700_000_000_000L
        assertEquals(now - 7 * 86_400_000L, RetentionCleaner.cutoffEpochMs(now, 7))
        assertEquals(now - 1 * 86_400_000L, RetentionCleaner.cutoffEpochMs(now, 1))
    }

    @Test
    fun returnsNullWhenDisabled() {
        val now = 1_700_000_000_000L
        assertNull(RetentionCleaner.cutoffEpochMs(now, 0))
        assertNull(RetentionCleaner.cutoffEpochMs(now, -3))
    }
}
