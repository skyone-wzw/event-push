// SPDX-FileCopyrightText: 2026 skyone-wzw
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <QObject>
#include <QString>
#include <QVariantList>

namespace EventPush {

class AppContainer;

class SettingsController : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool masterPushEnabled READ masterPushEnabled NOTIFY stateChanged)
    Q_PROPERTY(int retentionDays READ retentionDays NOTIFY stateChanged)
    Q_PROPERTY(bool minimizeToTray READ minimizeToTray NOTIFY stateChanged)
    Q_PROPERTY(QString deviceName READ deviceName NOTIFY stateChanged)
    Q_PROPERTY(QString serverUrl READ serverUrl NOTIFY stateChanged)
    Q_PROPERTY(QString distributor READ distributor NOTIFY stateChanged)
    Q_PROPERTY(bool isUpdatingSwitch READ isUpdatingSwitch NOTIFY isUpdatingSwitchChanged)
    Q_PROPERTY(bool isUnbinding READ isUnbinding NOTIFY isUnbindingChanged)

public:
    explicit SettingsController(AppContainer *container, QObject *parent = nullptr);

    bool masterPushEnabled() const;
    int retentionDays() const;
    bool minimizeToTray() const;
    QString deviceName() const;
    QString serverUrl() const;
    QString distributor() const;

    bool isUpdatingSwitch() const { return m_isUpdatingSwitch; }
    bool isUnbinding() const { return m_isUnbinding; }

    Q_INVOKABLE QVariantList retentionOptions() const;
    Q_INVOKABLE void syncFromServer();
    Q_INVOKABLE void toggleMasterPush(bool enabled);
    Q_INVOKABLE void setRetentionDays(int days);
    Q_INVOKABLE void setMinimizeToTray(bool enabled);
    Q_INVOKABLE void unbind(bool forceLocal = false);

Q_SIGNALS:
    void stateChanged();
    void isUpdatingSwitchChanged();
    void isUnbindingChanged();
    void feedbackMessage(const QString &message);
    void unbindFailed(const QString &message);
    void unbound();

private:
    AppContainer *m_container = nullptr;
    bool m_isUpdatingSwitch = false;
    bool m_isUnbinding = false;
};

} // namespace EventPush
