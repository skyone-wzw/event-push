#include "ui/controllers/AppController.h"

#include "AppContainer.h"
#include "data/db/MessageRepository.h"
#include "data/prefs/AppPreferences.h"
#include "events/PlainTextEventHandler.h"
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
    , m_categoryModel(new CategoryListModel(container->eventTypeRegistry.get(),
                                            container->repository,
                                            container->preferences,
                                            this))
    , m_plainTextModel(new PlainTextListModel(container->repository, this))
    , m_backupReportModel(new BackupReportListModel(container->repository, this))
    , m_activePage(QString::fromLatin1(PlainTextEventHandler::kTypeKey))
{
    connect(m_container->preferences, &AppPreferences::configChanged, this, [this]() {
        syncTrayState();
        Q_EMIT configStateChanged();
    });

    connect(m_container->preferences,
            &AppPreferences::typeNotifyEnabledChanged,
            this,
            [this](const QString &typeKey, bool) {
                if (typeKey == m_activePage) {
                    Q_EMIT activeTypeNotifyEnabledChanged();
                }
            });

    connect(m_container->repository,
            &MessageRepository::messagesChanged,
            this,
            [this](const QString &) {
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
                navigateTo(QStringLiteral("settings"));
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

void AppController::setActivePage(const QString &page)
{
    if (m_activePage == page) {
        return;
    }
    m_activePage = page;
    m_highlightMessageId.clear();
    Q_EMIT activePageChanged();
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
    if (m_activePage == QStringLiteral("settings")) {
        return true;
    }
    return m_container->preferences->isTypeNotifyEnabled(m_activePage);
}

int AppController::totalUnreadCount() const
{
    return m_container->repository->totalUnreadCount();
}

void AppController::navigateTo(const QString &page)
{
    setActivePage(page);
}

void AppController::openDeepLink(const QString &eventType, const QString &messageId)
{
    if (m_activePage != eventType) {
        m_activePage = eventType;
        Q_EMIT activePageChanged();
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

void AppController::markAllRead(const QString &typeKey)
{
    const int count = m_container->repository->markAllReadByType(typeKey);
    if (count > 0) {
        showToast(QStringLiteral("已将 %1 条消息标为已读").arg(count));
    }
}

void AppController::deleteMessage(const QString &id)
{
    m_container->repository->deleteById(id);
}

void AppController::clearAllByType(const QString &typeKey)
{
    m_container->repository->deleteAllByType(typeKey);
}

void AppController::setTypeNotifyEnabled(const QString &typeKey, bool enabled)
{
    m_container->preferences->setTypeNotifyEnabled(typeKey, enabled);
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
