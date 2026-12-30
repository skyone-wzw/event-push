// SPDX-FileCopyrightText: 2026 skyone-wzw
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "ui/models/CategoryListModel.h"

#include <QAbstractListModel>
#include <QHash>
#include <QObject>
#include <QString>

namespace EventPush {

class AppContainer;

class AppController : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool isConfigured READ isConfigured NOTIFY configStateChanged)
    // 0 represents the settings page; positive values match EventTypeSpec::typeId().
    Q_PROPERTY(int activeEventType READ activeEventType WRITE setActiveEventType NOTIFY activeEventTypeChanged)
    Q_PROPERTY(QString highlightMessageId READ highlightMessageId NOTIFY highlightMessageIdChanged)
    Q_PROPERTY(bool masterPushEnabled READ masterPushEnabled NOTIFY configStateChanged)
    Q_PROPERTY(bool minimizeToTray READ minimizeToTray NOTIFY configStateChanged)
    Q_PROPERTY(bool activeTypeNotifyEnabled READ activeTypeNotifyEnabled NOTIFY activeTypeNotifyEnabledChanged)
    Q_PROPERTY(int totalUnreadCount READ totalUnreadCount NOTIFY unreadCountChanged)
    Q_PROPERTY(CategoryListModel *categoryModel READ categoryModel CONSTANT)

public:
    explicit AppController(AppContainer *container, QObject *parent = nullptr);

    bool isConfigured() const;
    int activeEventType() const { return m_activeEventType; }
    void setActiveEventType(int typeId);

    QString highlightMessageId() const { return m_highlightMessageId; }
    bool masterPushEnabled() const;
    bool minimizeToTray() const;
    bool activeTypeNotifyEnabled() const;
    int totalUnreadCount() const;

    CategoryListModel *categoryModel() const { return m_categoryModel; }
    Q_INVOKABLE QObject *modelForType(int typeId) const;

    Q_INVOKABLE void navigateToType(int typeId);
    Q_INVOKABLE void navigateToSettings();
    Q_INVOKABLE void openDeepLink(int eventType, const QString &messageId);
    Q_INVOKABLE void clearHighlight();

    Q_INVOKABLE void copyToClipboard(const QString &text);
    Q_INVOKABLE void markAsRead(const QString &id);
    Q_INVOKABLE void markAllRead(int typeId);
    Q_INVOKABLE void deleteMessage(const QString &id);
    Q_INVOKABLE void clearAllByType(int typeId);
    Q_INVOKABLE void setTypeNotifyEnabled(int typeId, bool enabled);
    Q_INVOKABLE void showToast(const QString &message);

    Q_INVOKABLE bool handleWindowCloseRequested();
    Q_INVOKABLE void quitApplication();

Q_SIGNALS:
    void configStateChanged();
    void activeEventTypeChanged();
    void highlightMessageIdChanged();
    void activeTypeNotifyEnabledChanged();
    void unreadCountChanged();
    void toastRequested(const QString &message);
    void showWindowRequested(const QString &xdgActivationToken);
    void toggleWindowRequested();
    void hideWindowRequested();
    void quitRequested();

private:
    void syncTrayState();

    AppContainer *m_container = nullptr;
    CategoryListModel *m_categoryModel = nullptr;
    QHash<int, QAbstractListModel *> m_typeModels;
    int m_activeEventType = 0;
    QString m_highlightMessageId;
};

} // namespace EventPush
