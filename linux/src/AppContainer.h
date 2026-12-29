#pragma once

#include <QObject>

#include <memory>

namespace EventPush {

class AppPreferences;
class MessageRepository;
class RetentionCleaner;
class GatewayApiClient;
class NotificationHelper;
class PlainTextEventHandler;
class BackupReportEventHandler;
class EventTypeRegistry;
class UnifiedPushManager;
class TrayManager;

class AppContainer : public QObject
{
    Q_OBJECT
public:
    explicit AppContainer(QObject *parent = nullptr);
    ~AppContainer() override;

    AppPreferences *preferences = nullptr;
    MessageRepository *repository = nullptr;
    RetentionCleaner *retentionCleaner = nullptr;
    GatewayApiClient *apiClient = nullptr;
    NotificationHelper *notificationHelper = nullptr;
    std::unique_ptr<PlainTextEventHandler> plainTextHandler;
    std::unique_ptr<BackupReportEventHandler> backupReportHandler;
    std::unique_ptr<EventTypeRegistry> eventTypeRegistry;
    UnifiedPushManager *pushManager = nullptr;
    TrayManager *trayManager = nullptr;
};

} // namespace EventPush
