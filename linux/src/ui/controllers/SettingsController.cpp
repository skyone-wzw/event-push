// SPDX-FileCopyrightText: 2026 skyone-wzw
// SPDX-License-Identifier: AGPL-3.0-only

#include "ui/controllers/SettingsController.h"

#include "AppContainer.h"
#include "data/db/RetentionCleaner.h"
#include "data/network/GatewayApiClient.h"
#include "data/prefs/AppPreferences.h"
#include "push/TrayManager.h"
#include "push/UnifiedPushManager.h"
#include "ui/common/Formatters.h"

#include <QVariantMap>

namespace EventPush {

SettingsController::SettingsController(AppContainer *container, QObject *parent)
    : QObject(parent)
    , m_container(container)
{
    connect(m_container->preferences,
            &AppPreferences::configChanged,
            this,
            &SettingsController::stateChanged);

    connect(m_container->trayManager,
            &TrayManager::toggleMasterPushRequested,
            this,
            &SettingsController::toggleMasterPush);
}

bool SettingsController::masterPushEnabled() const
{
    return m_container->preferences->config().masterPushEnabled;
}

int SettingsController::retentionDays() const
{
    return m_container->preferences->config().retentionDays;
}

bool SettingsController::minimizeToTray() const
{
    return m_container->preferences->config().minimizeToTray;
}

QString SettingsController::deviceName() const
{
    const QString val = m_container->preferences->config().deviceName;
    return val.isEmpty() ? QStringLiteral("-") : val;
}

QString SettingsController::serverUrl() const
{
    const QString val = m_container->preferences->config().serverUrl;
    return val.isEmpty() ? QStringLiteral("-") : val;
}

QString SettingsController::distributor() const
{
    const QString val = m_container->preferences->config().distributor;
    return val.isEmpty() ? QStringLiteral("-") : val;
}

QVariantList SettingsController::retentionOptions() const
{
    QVariantList list;
    for (int days : AppConfig::retentionOptions()) {
        QVariantMap item;
        item.insert(QStringLiteral("days"), days);
        item.insert(QStringLiteral("label"), Formatters::formatRetentionLabel(days));
        list.append(item);
    }
    return list;
}

void SettingsController::syncFromServer()
{
    const AppConfig cfg = m_container->preferences->config();
    if (!cfg.isConfigured()) {
        return;
    }

    const DeviceIdentityKeyPair idKeys{cfg.identityPublicKey, cfg.identityPrivateKey};
    m_container->apiClient->getDevice(
        cfg.serverUrl,
        idKeys,
        cfg.deviceId,
        [this](ApiResult<DeviceInfoResponse> result) {
            if (!result.ok) {
                return;
            }
            if (m_container->preferences->config().masterPushEnabled != result.value.enabled) {
                m_container->preferences->setMasterPushEnabled(result.value.enabled);
            }
        });
}

void SettingsController::toggleMasterPush(bool enabled)
{
    const AppConfig cfg = m_container->preferences->config();
    if (!cfg.isConfigured() || m_isUpdatingSwitch) {
        return;
    }

    m_isUpdatingSwitch = true;
    Q_EMIT isUpdatingSwitchChanged();

    UpdateDeviceRequest patch;
    patch.enabled = enabled;
    const DeviceIdentityKeyPair idKeys{cfg.identityPublicKey, cfg.identityPrivateKey};
    m_container->apiClient->updateDevice(
        cfg.serverUrl,
        idKeys,
        cfg.deviceId,
        patch,
        [this](ApiResult<DeviceInfoResponse> result) {
            m_isUpdatingSwitch = false;
            Q_EMIT isUpdatingSwitchChanged();

            if (result.ok) {
                m_container->preferences->setMasterPushEnabled(result.value.enabled);
            } else {
                Q_EMIT feedbackMessage(result.error.isEmpty() ? QStringLiteral("更新失败")
                                                              : result.error);
            }
        });
}

void SettingsController::setRetentionDays(int days)
{
    m_container->preferences->setRetentionDays(days);
    m_container->retentionCleaner->cleanupIfNeeded();
}

void SettingsController::setMinimizeToTray(bool enabled)
{
    m_container->preferences->setMinimizeToTray(enabled);
}

void SettingsController::unbind(bool forceLocal)
{
    if (m_isUnbinding) {
        return;
    }

    const AppConfig cfg = m_container->preferences->config();
    m_isUnbinding = true;
    Q_EMIT isUnbindingChanged();

    auto finishLocalUnbind = [this]() {
        m_container->preferences->clearRegistration();
        m_container->pushManager->unregister();
        m_isUnbinding = false;
        Q_EMIT isUnbindingChanged();
        Q_EMIT unbound();
    };

    if (!forceLocal && cfg.isConfigured()) {
        const DeviceIdentityKeyPair idKeys{cfg.identityPublicKey, cfg.identityPrivateKey};
        m_container->apiClient->deleteDevice(
            cfg.serverUrl,
            idKeys,
            cfg.deviceId,
            [this, finishLocalUnbind](ApiResult<EmptyValue> result) {
                if (!result.ok && result.statusCode != 401 && result.statusCode != 404) {
                    m_isUnbinding = false;
                    Q_EMIT isUnbindingChanged();
                    Q_EMIT unbindFailed(
                        result.error.isEmpty() ? QStringLiteral("无法通知服务器解除绑定")
                                               : result.error);
                    return;
                }
                finishLocalUnbind();
            });
    } else {
        finishLocalUnbind();
    }
}

} // namespace EventPush
