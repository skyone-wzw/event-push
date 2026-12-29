#include "AppContainer.h"

#include "data/db/MessageRepository.h"
#include "data/db/RetentionCleaner.h"
#include "data/network/GatewayApiClient.h"
#include "data/prefs/AppPreferences.h"
#include "events/BackupReportEventHandler.h"
#include "events/EventTypeRegistry.h"
#include "events/PlainTextEventHandler.h"
#include "push/NotificationHelper.h"
#include "push/TrayManager.h"
#include "push/UnifiedPushManager.h"

#include <QDir>
#include <QStandardPaths>

namespace EventPush {

AppContainer::AppContainer(QObject *parent)
    : QObject(parent)
{
    preferences = new AppPreferences(this);

    const QString dataDir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(dataDir);
    const QString dbPath = dataDir + QStringLiteral("/eventpush.db");
    repository = new MessageRepository(dbPath, this);

    retentionCleaner = new RetentionCleaner(repository, preferences, this);
    retentionCleaner->cleanupIfNeeded();
    retentionCleaner->startPeriodicCleanup();

    apiClient = new GatewayApiClient(this);
    notificationHelper = new NotificationHelper(this);

    plainTextHandler = std::make_unique<PlainTextEventHandler>(
        repository, retentionCleaner, preferences, notificationHelper);
    backupReportHandler = std::make_unique<BackupReportEventHandler>(
        repository, retentionCleaner, preferences, notificationHelper);

    eventTypeRegistry = std::make_unique<EventTypeRegistry>(
        QList<EventTypeHandler *>{plainTextHandler.get(), backupReportHandler.get()});

    // Export /org/unifiedpush/Connector immediately during AppContainer construction
    // (before QApplication::exec()) so D-Bus activation delivers queued messages reliably.
    pushManager = new UnifiedPushManager(preferences, apiClient, eventTypeRegistry.get(), this);

    trayManager = new TrayManager(this);
}

AppContainer::~AppContainer() = default;

} // namespace EventPush
