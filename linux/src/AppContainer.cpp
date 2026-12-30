// SPDX-FileCopyrightText: 2026 skyone-wzw
// SPDX-License-Identifier: AGPL-3.0-only

#include "AppContainer.h"

#include "data/db/MessageRepository.h"
#include "data/db/RetentionCleaner.h"
#include "data/network/GatewayApiClient.h"
#include "data/prefs/AppPreferences.h"
#include "events/EventDispatcher.h"
#include "events/EventTypeRegistry.h"
#include "events/types/BackupReportEventSpec.h"
#include "events/types/PlainTextEventSpec.h"
#include "push/NotificationHelper.h"
#include "push/TrayManager.h"
#include "push/UnifiedPushManager.h"

#include <QDir>
#include <QFile>
#include <QFileDevice>
#include <QStandardPaths>

namespace EventPush {

AppContainer::AppContainer(QObject *parent)
    : QObject(parent)
{
    preferences = new AppPreferences(this);

    const QString dataDir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(dataDir);
    QFile::setPermissions(dataDir,
                          QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    const QString dbPath = dataDir + QStringLiteral("/eventpush.db");
    repository = new MessageRepository(dbPath, this);

    retentionCleaner = new RetentionCleaner(repository, preferences, this);
    retentionCleaner->cleanupIfNeeded();
    retentionCleaner->startPeriodicCleanup();

    apiClient = new GatewayApiClient(this);
    notificationHelper = new NotificationHelper(this);

    plainTextSpec = std::make_unique<PlainTextEventSpec>();
    backupReportSpec = std::make_unique<BackupReportEventSpec>();

    eventTypeRegistry = std::make_unique<EventTypeRegistry>(
        QList<EventTypeSpec *>{plainTextSpec.get(), backupReportSpec.get()});
    eventDispatcher = std::make_unique<EventDispatcher>(
        eventTypeRegistry.get(), repository, retentionCleaner, preferences, notificationHelper);

    // Export /org/unifiedpush/Connector immediately during AppContainer construction
    // (before QApplication::exec()) so D-Bus activation delivers queued messages reliably.
    pushManager = new UnifiedPushManager(preferences, apiClient, eventDispatcher.get(), this);

    trayManager = new TrayManager(this);
}

AppContainer::~AppContainer() = default;

} // namespace EventPush
