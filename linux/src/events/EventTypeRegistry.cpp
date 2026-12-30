// SPDX-FileCopyrightText: 2026 skyone-wzw
// SPDX-License-Identifier: AGPL-3.0-only

#include "events/EventTypeRegistry.h"

namespace EventPush {

EventTypeRegistry::EventTypeRegistry(QList<EventTypeSpec *> specs)
    : m_specs(std::move(specs))
{
}

EventTypeSpec *EventTypeRegistry::find(int typeId) const
{
    for (EventTypeSpec *spec : m_specs) {
        if (spec && spec->typeId() == typeId) {
            return spec;
        }
    }
    return nullptr;
}

QList<EventTypeSpec *> EventTypeRegistry::allSpecs() const
{
    return m_specs;
}

} // namespace EventPush
