#pragma once

#include <QObject>

#include <memory>

namespace EventPush {

class AppPreferences;
class MessageRepository;
class RetentionCleaner;
class GatewayApiClient;
class NotificationHelper;
class PlainTextEventSpec;
class BackupReportEventSpec;
class EventTypeRegistry;
class EventDispatcher;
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
    std::unique_ptr<PlainTextEventSpec> plainTextSpec;
    std::unique_ptr<BackupReportEventSpec> backupReportSpec;
    std::unique_ptr<EventTypeRegistry> eventTypeRegistry;
    std::unique_ptr<EventDispatcher> eventDispatcher;
    UnifiedPushManager *pushManager = nullptr;
    TrayManager *trayManager = nullptr;
};

} // namespace EventPush
