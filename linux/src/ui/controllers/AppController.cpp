// SPDX-FileCopyrightText: 2026 skyone-wzw
// SPDX-License-Identifier: AGPL-3.0-only

#include "ui/controllers/AppController.h"

#include "AppContainer.h"
#include "data/db/MessageRepository.h"
#include "data/prefs/AppPreferences.h"
#include "events/EventTypeRegistry.h"
#include "events/types/BackupReportEventSpec.h"
#include "events/types/PlainTextEventSpec.h"
#include "push/TrayManager.h"
#include "ui/models/BackupReportListModel.h"
#include "ui/models/CategoryListModel.h"
#include "ui/models/PlainTextListModel.h"

#include <QClipboard>
#include <QGuiApplication>

namespace EventPush {

AppController::AppController(AppContainer *container, QObject *parent)
    : QObject(parent)
    , m_container(container)
{
    m_typeModels.insert(PlainTextEventSpec::kTypeId,
                        new PlainTextListModel(container->repository, this));
    m_typeModels.insert(BackupReportEventSpec::kTypeId,
                        new BackupReportListModel(container->repository, this));

    const QHash<int, QString> paneSources{
        {PlainTextEventSpec::kTypeId, QStringLiteral("PlainTextPane.qml")},
        {BackupReportEventSpec::kTypeId, QStringLiteral("BackupPane.qml")},
    };

    m_categoryModel = new CategoryListModel(container->eventTypeRegistry.get(),
                                            container->repository,
                                            container->preferences,
                                            paneSources,
                                            this);

    const auto specs = container->eventTypeRegistry->allSpecs();
    if (!specs.isEmpty() && specs.first()) {
        m_activeEventType = specs.first()->typeId();
    }

    connect(m_container->preferences, &AppPreferences::configChanged, this, [this]() {
        syncTrayState();
        Q_EMIT configStateChanged();
    });

    connect(m_container->preferences,
            &AppPreferences::typeNotifyEnabledChanged,
            this,
            [this](int typeId, bool) {
                if (typeId == m_activeEventType) {
                    Q_EMIT activeTypeNotifyEnabledChanged();
                }
            });

    connect(m_container->repository,
            &MessageRepository::messagesChanged,
            this,
            [this](int) {
                syncTrayState();
                Q_EMIT unreadCountChanged();
            });

    connect(m_container->trayManager,
            &TrayManager::openWindowRequested,
            this,
            [this]() {
                Q_EMIT showWindowRequested({});
            });

    connect(m_container->trayManager,
            &TrayManager::toggleWindowRequested,
            this,
            &AppController::toggleWindowRequested);

    connect(m_container->trayManager,
            &TrayManager::openSettingsRequested,
            this,
            [this]() {
                navigateToSettings();
                Q_EMIT showWindowRequested({});
            });

    connect(m_container->trayManager,
            &TrayManager::quitRequested,
            this,
            &AppController::quitRequested);

    syncTrayState();
}

bool AppController::isConfigured() const
{
    return m_container->preferences->config().isConfigured();
}

void AppController::setActiveEventType(int typeId)
{
    if (m_activeEventType == typeId) {
        return;
    }
    m_activeEventType = typeId;
    m_highlightMessageId.clear();
    Q_EMIT activeEventTypeChanged();
    Q_EMIT activeTypeNotifyEnabledChanged();
    Q_EMIT highlightMessageIdChanged();
}

bool AppController::masterPushEnabled() const
{
    return m_container->preferences->config().masterPushEnabled;
}

bool AppController::minimizeToTray() const
{
    return m_container->preferences->config().minimizeToTray;
}

bool AppController::activeTypeNotifyEnabled() const
{
    if (m_activeEventType <= 0) {
        return true;
    }
    return m_container->preferences->isTypeNotifyEnabled(m_activeEventType);
}

int AppController::totalUnreadCount() const
{
    return m_container->repository->totalUnreadCount();
}

QObject *AppController::modelForType(int typeId) const
{
    return m_typeModels.value(typeId, nullptr);
}

void AppController::navigateToType(int typeId)
{
    setActiveEventType(typeId);
}

void AppController::navigateToSettings()
{
    setActiveEventType(0);
}

void AppController::openDeepLink(int eventType, const QString &messageId)
{
    if (eventType <= 0) {
        return;
    }
    if (m_activeEventType != eventType) {
        m_activeEventType = eventType;
        Q_EMIT activeEventTypeChanged();
        Q_EMIT activeTypeNotifyEnabledChanged();
    }
    if (!messageId.isEmpty()) {
        m_highlightMessageId = messageId;
        Q_EMIT highlightMessageIdChanged();
    }
}

void AppController::clearHighlight()
{
    if (m_highlightMessageId.isEmpty()) {
        return;
    }
    m_highlightMessageId.clear();
    Q_EMIT highlightMessageIdChanged();
}

void AppController::copyToClipboard(const QString &text)
{
    if (auto *clipboard = QGuiApplication::clipboard()) {
        clipboard->setText(text);
        showToast(QStringLiteral("已复制"));
    }
}

void AppController::markAsRead(const QString &id)
{
    m_container->repository->markAsRead(id);
}

void AppController::markAllRead(int typeId)
{
    const int count = m_container->repository->markAllReadByType(typeId);
    if (count > 0) {
        showToast(QStringLiteral("已将 %1 条消息标为已读").arg(count));
    }
}

void AppController::deleteMessage(const QString &id)
{
    m_container->repository->deleteById(id);
}

void AppController::clearAllByType(int typeId)
{
    m_container->repository->deleteAllByType(typeId);
}

void AppController::setTypeNotifyEnabled(int typeId, bool enabled)
{
    m_container->preferences->setTypeNotifyEnabled(typeId, enabled);
}

void AppController::showToast(const QString &message)
{
    if (!message.trimmed().isEmpty()) {
        Q_EMIT toastRequested(message);
    }
}

bool AppController::handleWindowCloseRequested()
{
    if (m_container->preferences->config().minimizeToTray) {
        Q_EMIT hideWindowRequested();
        return true;
    }
    Q_EMIT quitRequested();
    return false;
}

void AppController::quitApplication()
{
    Q_EMIT quitRequested();
}

void AppController::syncTrayState()
{
    const AppConfig cfg = m_container->preferences->config();
    m_container->trayManager->setEnabled(cfg.minimizeToTray);
    m_container->trayManager->updateState(m_container->repository->totalUnreadCount(),
                                          cfg.isConfigured(),
                                          cfg.masterPushEnabled);
}

} // namespace EventPush
