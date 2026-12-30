// SPDX-FileCopyrightText: 2026 skyone-wzw
// SPDX-License-Identifier: AGPL-3.0-only

package dev.skyone.eventpush.events

class EventTypeRegistry(
    private val specs: List<EventTypeSpec>,
) {
    private val specMap: Map<Int, EventTypeSpec> = specs.associateBy { it.typeId }

    fun allSpecs(): List<EventTypeSpec> = specs

    fun find(typeId: Int): EventTypeSpec? = specMap[typeId]
}
