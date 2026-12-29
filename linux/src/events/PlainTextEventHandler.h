#pragma once

#include "events/EventTypeHandler.h"

namespace EventPush {

class MessageRepository;
class RetentionCleaner;
class AppPreferences;

class PlainTextEventHandler : public EventTypeHandler
{
public:
    static constexpr auto kTypeKey = "plain_text";

    PlainTextEventHandler(MessageRepository *repository,
                          RetentionCleaner *retentionCleaner,
                          AppPreferences *preferences,
                          NotificationSink *notificationSink);

    QString typeKey() const override;
    QString displayName() const override;
    QString iconName() const override;
    bool handleIncoming(const RawEventEnvelope &envelope, QString *errorOut = nullptr) override;

private:
    MessageRepository *m_repository = nullptr;
    RetentionCleaner *m_retentionCleaner = nullptr;
    AppPreferences *m_preferences = nullptr;
    NotificationSink *m_notificationSink = nullptr;
};

} // namespace EventPush
