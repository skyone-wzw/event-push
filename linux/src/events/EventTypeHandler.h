#pragma once

#include "events/EventEnvelope.h"

#include <QString>

#include <optional>

namespace EventPush {

class NotificationSink
{
public:
    virtual ~NotificationSink() = default;

    virtual void showEventNotification(const QString &eventType,
                                       const QString &eventId,
                                       const QString &title,
                                       const QString &body,
                                       const std::optional<QString> &source,
                                       bool isUrgent) = 0;
};

class EventTypeHandler
{
public:
    virtual ~EventTypeHandler() = default;

    virtual QString typeKey() const = 0;
    virtual QString displayName() const = 0;
    virtual QString iconName() const = 0;

    virtual bool handleIncoming(const RawEventEnvelope &envelope, QString *errorOut = nullptr) = 0;
};

} // namespace EventPush
