// SPDX-FileCopyrightText: 2026 skyone-wzw
// SPDX-License-Identifier: AGPL-3.0-only

#include "events/EventDispatcher.h"

#include "data/db/MessageRepository.h"
#include "data/db/RetentionCleaner.h"
#include "data/prefs/AppPreferences.h"
#include "events/EventTypeRegistry.h"

#include <QDateTime>
#include <QJsonDocument>

namespace EventPush {

EventDispatcher::EventDispatcher(EventTypeRegistry *registry,
                                 MessageRepository *repository,
                                 RetentionCleaner *retentionCleaner,
                                 AppPreferences *preferences,
                                 NotificationSink *notificationSink)
    : m_registry(registry)
    , m_repository(repository)
    , m_retentionCleaner(retentionCleaner)
    , m_preferences(preferences)
    , m_notificationSink(notificationSink)
{
}

bool EventDispatcher::dispatchFramed(const QByteArray &framedBytes, QString *errorOut)
{
    const auto envelopeOpt = EventJson::decodeEnvelope(framedBytes, errorOut);
    if (!envelopeOpt.has_value()) {
        return false;
    }
    return dispatchEnvelope(*envelopeOpt, errorOut);
}

bool EventDispatcher::dispatchEnvelope(const RawEventEnvelope &envelope, QString *errorOut)
{
    if (!m_registry) {
        if (errorOut) {
            *errorOut = QStringLiteral("Event registry not initialized");
        }
        return false;
    }

    EventTypeSpec *spec = m_registry->find(envelope.type);
    if (!spec) {
        if (errorOut) {
            *errorOut = QStringLiteral("Unsupported event type: %1").arg(envelope.type);
        }
        return false;
    }

    const auto parsedOpt = spec->parsePayload(envelope.payload, errorOut);
    if (!parsedOpt.has_value()) {
        return false;
    }

    const qint64 nowMs = QDateTime::currentMSecsSinceEpoch();
    MessageRecord record;
    record.id = envelope.id;
    record.type = envelope.type;
    record.title = parsedOpt->title;
    record.body = parsedOpt->body;
    record.source = envelope.source;
    record.payload = QString::fromUtf8(
        QJsonDocument(envelope.payload).toJson(QJsonDocument::Compact));
    record.createdAt = envelope.timestamp;
    record.receivedAt = nowMs;
    record.isRead = false;

    const bool inserted = m_repository && m_repository->insertIgnore(record);
    if (m_retentionCleaner) {
        m_retentionCleaner->cleanupIfNeeded(nowMs);
    }

    if (inserted
        && m_notificationSink
        && (!m_preferences || m_preferences->isTypeNotifyEnabled(envelope.type))) {
        const QString title = parsedOpt->title.trimmed().isEmpty()
            ? spec->displayName()
            : parsedOpt->title;
        const QString notifBody = parsedOpt->notificationBody.isEmpty()
            ? parsedOpt->body
            : parsedOpt->notificationBody;
        m_notificationSink->showEventNotification(
            envelope.type,
            envelope.id,
            title,
            notifBody,
            envelope.source,
            parsedOpt->isUrgent);
    }

    return true;
}

} // namespace EventPush
