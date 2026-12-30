// SPDX-FileCopyrightText: 2026 skyone-wzw
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "events/EventEnvelope.h"

#include <QByteArray>
#include <QString>

namespace EventPush {

class EventTypeRegistry;
class MessageRepository;
class RetentionCleaner;
class AppPreferences;
class NotificationSink;

class EventDispatcher
{
public:
    EventDispatcher(EventTypeRegistry *registry,
                    MessageRepository *repository,
                    RetentionCleaner *retentionCleaner,
                    AppPreferences *preferences,
                    NotificationSink *notificationSink);

    bool dispatchFramed(const QByteArray &framedBytes, QString *errorOut = nullptr);
    bool dispatchEnvelope(const RawEventEnvelope &envelope, QString *errorOut = nullptr);

private:
    EventTypeRegistry *m_registry = nullptr;
    MessageRepository *m_repository = nullptr;
    RetentionCleaner *m_retentionCleaner = nullptr;
    AppPreferences *m_preferences = nullptr;
    NotificationSink *m_notificationSink = nullptr;
};

} // namespace EventPush
