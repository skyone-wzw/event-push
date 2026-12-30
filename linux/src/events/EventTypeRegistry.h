#pragma once

#include "events/EventTypeSpec.h"

#include <QList>

namespace EventPush {

class EventTypeRegistry
{
public:
    explicit EventTypeRegistry(QList<EventTypeSpec *> specs = {});

    EventTypeSpec *find(int typeId) const;
    QList<EventTypeSpec *> allSpecs() const;

private:
    QList<EventTypeSpec *> m_specs;
};

} // namespace EventPush
