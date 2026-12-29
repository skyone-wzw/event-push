#include "events/EventTypeRegistry.h"

namespace EventPush {

EventTypeRegistry::EventTypeRegistry(QList<EventTypeHandler *> handlers)
    : m_handlers(std::move(handlers))
{
}

EventTypeHandler *EventTypeRegistry::find(const QString &typeKey) const
{
    for (EventTypeHandler *handler : m_handlers) {
        if (handler && handler->typeKey() == typeKey) {
            return handler;
        }
    }
    return nullptr;
}

QList<EventTypeHandler *> EventTypeRegistry::allHandlers() const
{
    return m_handlers;
}

} // namespace EventPush
