// SPDX-FileCopyrightText: 2026 skyone-wzw
// SPDX-License-Identifier: AGPL-3.0-only

#include "push/TrayManager.h"

#include <KStatusNotifierItem>

#include <QAction>
#include <QIcon>
#include <QMenu>
#include <QMetaObject>

namespace EventPush {

TrayManager::TrayManager(QObject *parent)
    : QObject(parent)
{
}

TrayManager::~TrayManager()
{
    destroyItem();
}

void TrayManager::setEnabled(bool enabled)
{
    if (m_enabled == enabled) {
        return;
    }
    m_enabled = enabled;
    if (m_enabled) {
        ensureCreated();
        applyVisualState();
    } else {
        destroyItem();
    }
}

void TrayManager::updateState(int unreadCount, bool isConfigured, bool masterPushEnabled)
{
    m_unreadCount = unreadCount;
    m_isConfigured = isConfigured;
    m_masterPushEnabled = masterPushEnabled;
    if (m_sni) {
        applyVisualState();
    }
}

void TrayManager::ensureCreated()
{
    if (m_sni) {
        return;
    }

    m_sni = new KStatusNotifierItem(QStringLiteral("dev.skyone.eventpush"), this);
    m_sni->setCategory(KStatusNotifierItem::Communications);
    m_sni->setTitle(QStringLiteral("EventPush"));
    m_sni->setStandardActionsEnabled(false);

    const QString iconName = QStringLiteral("dev.skyone.eventpush");
    if (QIcon::hasThemeIcon(iconName)) {
        m_sni->setIconByName(iconName);
    } else {
        m_sni->setIconByPixmap(QIcon(QStringLiteral(":/icons/dev.skyone.eventpush.svg")));
    }

    // KStatusNotifierItem takes ownership of the QMenu passed to setContextMenu().
    auto *menu = new QMenu();
    auto *openAction = menu->addAction(QStringLiteral("打开 EventPush"));
    connect(openAction, &QAction::triggered, this, &TrayManager::openWindowRequested);

    menu->addSeparator();

    m_pushAction = menu->addAction(QStringLiteral("接收推送"));
    m_pushAction->setCheckable(true);
    connect(m_pushAction, &QAction::triggered, this, [this](bool checked) {
        Q_EMIT toggleMasterPushRequested(checked);
    });

    auto *settingsAction = menu->addAction(QStringLiteral("设置"));
    connect(settingsAction, &QAction::triggered, this, &TrayManager::openSettingsRequested);

    menu->addSeparator();

    auto *quitAction = menu->addAction(QStringLiteral("退出"));
    connect(quitAction, &QAction::triggered, this, [this]() {
        QMetaObject::invokeMethod(this, &TrayManager::quitRequested, Qt::QueuedConnection);
    });

    m_menu = menu;
    m_sni->setContextMenu(menu);

    connect(m_sni,
            &KStatusNotifierItem::activateRequested,
            this,
            [this](bool, const QPoint &) {
                Q_EMIT toggleWindowRequested();
            });
}

void TrayManager::destroyItem()
{
    if (m_sni) {
        delete m_sni;
        m_sni = nullptr;
    }
    m_menu = nullptr;
    m_pushAction = nullptr;
}

void TrayManager::applyVisualState()
{
    if (!m_sni) {
        return;
    }

    const QString iconName = QStringLiteral("dev.skyone.eventpush");
    if (m_unreadCount > 0) {
        m_sni->setStatus(KStatusNotifierItem::NeedsAttention);
        if (QIcon::hasThemeIcon(iconName)) {
            m_sni->setAttentionIconByName(iconName);
        } else {
            m_sni->setAttentionIconByPixmap(QIcon(QStringLiteral(":/icons/dev.skyone.eventpush.svg")));
        }
        m_sni->setToolTip(iconName,
                          QStringLiteral("EventPush"),
                          QStringLiteral("%1 条未读消息").arg(m_unreadCount));
    } else if (m_isConfigured && !m_masterPushEnabled) {
        m_sni->setStatus(KStatusNotifierItem::Active);
        m_sni->setToolTip(iconName,
                          QStringLiteral("EventPush"),
                          QStringLiteral("已暂停接收新推送"));
    } else {
        m_sni->setStatus(KStatusNotifierItem::Active);
        m_sni->setToolTip(iconName,
                          QStringLiteral("EventPush"),
                          QString());
    }

    if (m_pushAction) {
        m_pushAction->setEnabled(m_isConfigured);
        m_pushAction->setChecked(m_masterPushEnabled);
    }
}

} // namespace EventPush
