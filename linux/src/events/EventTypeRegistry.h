#pragma once

#include "events/EventTypeHandler.h"

#include <QList>
#include <QString>

namespace EventPush {

class EventTypeRegistry
{
public:
    explicit EventTypeRegistry(QList<EventTypeHandler *> handlers = {});

    EventTypeHandler *find(const QString &typeKey) const;
    QList<EventTypeHandler *> allHandlers() const;

private:
    QList<EventTypeHandler *> m_handlers;
};

} // namespace EventPush
