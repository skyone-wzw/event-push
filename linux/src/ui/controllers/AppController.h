#pragma once

#include "ui/models/BackupReportListModel.h"
#include "ui/models/CategoryListModel.h"
#include "ui/models/PlainTextListModel.h"

#include <QObject>
#include <QString>

namespace EventPush {

class AppContainer;

class AppController : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool isConfigured READ isConfigured NOTIFY configStateChanged)
    Q_PROPERTY(QString activePage READ activePage WRITE setActivePage NOTIFY activePageChanged)
    Q_PROPERTY(QString highlightMessageId READ highlightMessageId NOTIFY highlightMessageIdChanged)
    Q_PROPERTY(bool masterPushEnabled READ masterPushEnabled NOTIFY configStateChanged)
    Q_PROPERTY(bool minimizeToTray READ minimizeToTray NOTIFY configStateChanged)
    Q_PROPERTY(bool activeTypeNotifyEnabled READ activeTypeNotifyEnabled NOTIFY activeTypeNotifyEnabledChanged)
    Q_PROPERTY(int totalUnreadCount READ totalUnreadCount NOTIFY unreadCountChanged)
    Q_PROPERTY(CategoryListModel *categoryModel READ categoryModel CONSTANT)
    Q_PROPERTY(PlainTextListModel *plainTextModel READ plainTextModel CONSTANT)
    Q_PROPERTY(BackupReportListModel *backupReportModel READ backupReportModel CONSTANT)

public:
    explicit AppController(AppContainer *container, QObject *parent = nullptr);

    bool isConfigured() const;
    QString activePage() const { return m_activePage; }
    void setActivePage(const QString &page);

    QString highlightMessageId() const { return m_highlightMessageId; }
    bool masterPushEnabled() const;
    bool minimizeToTray() const;
    bool activeTypeNotifyEnabled() const;
    int totalUnreadCount() const;

    CategoryListModel *categoryModel() const { return m_categoryModel; }
    PlainTextListModel *plainTextModel() const { return m_plainTextModel; }
    BackupReportListModel *backupReportModel() const { return m_backupReportModel; }

    Q_INVOKABLE void navigateTo(const QString &page);
    Q_INVOKABLE void openDeepLink(const QString &eventType, const QString &messageId);
    Q_INVOKABLE void clearHighlight();

    Q_INVOKABLE void copyToClipboard(const QString &text);
    Q_INVOKABLE void markAsRead(const QString &id);
    Q_INVOKABLE void markAllRead(const QString &typeKey);
    Q_INVOKABLE void deleteMessage(const QString &id);
    Q_INVOKABLE void clearAllByType(const QString &typeKey);
    Q_INVOKABLE void setTypeNotifyEnabled(const QString &typeKey, bool enabled);
    Q_INVOKABLE void showToast(const QString &message);

    Q_INVOKABLE bool handleWindowCloseRequested();
    Q_INVOKABLE void quitApplication();

Q_SIGNALS:
    void configStateChanged();
    void activePageChanged();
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
    PlainTextListModel *m_plainTextModel = nullptr;
    BackupReportListModel *m_backupReportModel = nullptr;
    QString m_activePage;
    QString m_highlightMessageId;
};

} // namespace EventPush
