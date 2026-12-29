#pragma once

#include "events/EventTypeHandler.h"

namespace EventPush {

class MessageRepository;
class RetentionCleaner;
class AppPreferences;

class BackupReportEventHandler : public EventTypeHandler
{
public:
    static constexpr auto kTypeKey = "backup_report";

    BackupReportEventHandler(MessageRepository *repository,
                             RetentionCleaner *retentionCleaner,
                             AppPreferences *preferences,
                             NotificationSink *notificationSink);

    QString typeKey() const override;
    QString displayName() const override;
    QString iconName() const override;
    bool handleIncoming(const RawEventEnvelope &envelope, QString *errorOut = nullptr) override;

    static QString statusLabel(BackupStatus status);
    static QString buildSummaryTitle(const BackupReportPayload &payload);
    static QString buildSummaryBody(const BackupReportPayload &payload);
    static QString buildNotificationBigText(const BackupReportPayload &payload);

private:
    MessageRepository *m_repository = nullptr;
    RetentionCleaner *m_retentionCleaner = nullptr;
    AppPreferences *m_preferences = nullptr;
    NotificationSink *m_notificationSink = nullptr;
};

} // namespace EventPush
