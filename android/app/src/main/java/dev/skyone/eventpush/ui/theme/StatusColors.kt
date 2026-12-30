// SPDX-FileCopyrightText: 2026 skyone-wzw
// SPDX-License-Identifier: AGPL-3.0-only

package dev.skyone.eventpush.ui.theme

import androidx.compose.foundation.isSystemInDarkTheme
import androidx.compose.material3.MaterialTheme
import androidx.compose.runtime.Composable
import androidx.compose.ui.graphics.Color
import dev.skyone.eventpush.events.types.BackupStatus
import dev.skyone.eventpush.events.types.BackupTaskStatus

data class StatusTone(
    val container: Color,
    val onContainer: Color,
    val accent: Color,
)

@Composable
fun rememberStatusTone(status: BackupStatus): StatusTone {
    val dark = isSystemInDarkTheme()
    return when (status) {
        BackupStatus.SUCCESS -> if (dark) {
            StatusTone(
                container = Color(0xFF133320),
                onContainer = Color(0xFFA8DAB5),
                accent = Color(0xFF81C995),
            )
        } else {
            StatusTone(
                container = Color(0xFFE6F4EA),
                onContainer = Color(0xFF137333),
                accent = Color(0xFF1E8E3E),
            )
        }

        BackupStatus.PARTIAL -> if (dark) {
            StatusTone(
                container = Color(0xFF3A280A),
                onContainer = Color(0xFFFDE68A),
                accent = Color(0xFFFBBF24),
            )
        } else {
            StatusTone(
                container = Color(0xFFFEF3C7),
                onContainer = Color(0xFF92400E),
                accent = Color(0xFFD97706),
            )
        }

        BackupStatus.FAILED -> StatusTone(
            container = MaterialTheme.colorScheme.errorContainer,
            onContainer = MaterialTheme.colorScheme.onErrorContainer,
            accent = MaterialTheme.colorScheme.error,
        )
    }
}

@Composable
fun rememberTaskStatusColor(status: BackupTaskStatus): Color {
    val dark = isSystemInDarkTheme()
    return when (status) {
        BackupTaskStatus.SUCCESS -> if (dark) Color(0xFF81C995) else Color(0xFF1E8E3E)
        BackupTaskStatus.FAILED -> MaterialTheme.colorScheme.error
        BackupTaskStatus.SKIPPED -> MaterialTheme.colorScheme.onSurfaceVariant
    }
}
