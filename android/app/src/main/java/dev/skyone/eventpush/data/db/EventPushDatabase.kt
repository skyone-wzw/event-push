// SPDX-FileCopyrightText: 2026 skyone-wzw
// SPDX-License-Identifier: AGPL-3.0-only

package dev.skyone.eventpush.data.db

import android.content.Context
import androidx.room.Database
import androidx.room.Room
import androidx.room.RoomDatabase

@Database(
    entities = [MessageEntity::class],
    version = 1,
    exportSchema = false,
)
abstract class EventPushDatabase : RoomDatabase() {
    abstract fun messageDao(): MessageDao

    companion object {
        fun build(context: Context): EventPushDatabase =
            Room.databaseBuilder(
                context.applicationContext,
                EventPushDatabase::class.java,
                "event_push.db",
            ).build()
    }
}
