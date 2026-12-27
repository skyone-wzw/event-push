package dev.skyone.eventpush.events

class EventTypeRegistry(
    private val handlers: List<EventTypeHandler>,
) {
    private val handlerMap: Map<String, EventTypeHandler> = handlers.associateBy { it.typeKey }

    fun allHandlers(): List<EventTypeHandler> = handlers

    fun find(typeKey: String): EventTypeHandler? = handlerMap[typeKey]
}
