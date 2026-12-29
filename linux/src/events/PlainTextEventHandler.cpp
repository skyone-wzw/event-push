#include "events/PlainTextEventHandler.h"

#include "data/db/MessageRepository.h"
#include "data/db/RetentionCleaner.h"
#include "data/prefs/AppPreferences.h"

#include <QDateTime>
#include <QJsonDocument>

namespace EventPush {

PlainTextEventHandler::PlainTextEventHandler(MessageRepository *repository,
                                             RetentionCleaner *retentionCleaner,
                                             AppPreferences *preferences,
                                             NotificationSink *notificationSink)
    : m_repository(repository)
    , m_retentionCleaner(retentionCleaner)
    , m_preferences(preferences)
    , m_notificationSink(notificationSink)
{
}

QString PlainTextEventHandler::typeKey() const
{
    return QString::fromLatin1(kTypeKey);
}

QString PlainTextEventHandler::displayName() const
{
    return QStringLiteral("纯文本消息");
}

QString PlainTextEventHandler::iconName() const
{
    return QStringLiteral("dialog-messages");
}

bool PlainTextEventHandler::handleIncoming(const RawEventEnvelope &envelope, QString *errorOut)
{
    const auto payloadOpt = EventJson::decodePlainTextPayload(envelope, errorOut);
    if (!payloadOpt.has_value()) {
        return false;
    }

    const qint64 nowMs = QDateTime::currentMSecsSinceEpoch();
    MessageRecord record;
    record.id = envelope.id;
    record.type = typeKey();
    record.title = payloadOpt->title;
    record.body = payloadOpt->body;
    record.source = envelope.source;
    record.rawPayloadJson = QString::fromUtf8(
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
        && (!m_preferences || m_preferences->isTypeNotifyEnabled(typeKey()))) {
        const QString title = payloadOpt->title.trimmed().isEmpty()
            ? displayName()
            : payloadOpt->title;
        m_notificationSink->showEventNotification(
            typeKey(),
            envelope.id,
            title,
            payloadOpt->body,
            envelope.source,
            false);
    }

    return true;
}

} // namespace EventPush
