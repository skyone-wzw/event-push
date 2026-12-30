// SPDX-FileCopyrightText: 2026 skyone-wzw
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <QObject>
#include <QPointer>

class KStatusNotifierItem;
class QAction;
class QMenu;

namespace EventPush {

class TrayManager : public QObject
{
    Q_OBJECT
public:
    explicit TrayManager(QObject *parent = nullptr);
    ~TrayManager() override;

    void setEnabled(bool enabled);
    bool isEnabled() const { return m_enabled; }

    void updateState(int unreadCount, bool isConfigured, bool masterPushEnabled);

Q_SIGNALS:
    void toggleWindowRequested();
    void openWindowRequested();
    void toggleMasterPushRequested(bool enabled);
    void openSettingsRequested();
    void quitRequested();

private:
    void ensureCreated();
    void destroyItem();
    void applyVisualState();

    bool m_enabled = false;
    int m_unreadCount = 0;
    bool m_isConfigured = false;
    bool m_masterPushEnabled = true;

    KStatusNotifierItem *m_sni = nullptr;
    QPointer<QMenu> m_menu;
    QAction *m_pushAction = nullptr;
};

} // namespace EventPush
