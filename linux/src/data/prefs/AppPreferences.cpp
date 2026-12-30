// SPDX-FileCopyrightText: 2026 skyone-wzw
// SPDX-License-Identifier: AGPL-3.0-only

#include "data/prefs/AppPreferences.h"

#include <QDir>
#include <QFile>
#include <QFileDevice>
#include <QFileInfo>

namespace EventPush {
namespace {

constexpr auto kServerUrl = "server_url";
constexpr auto kDeviceId = "device_id";
constexpr auto kDeviceName = "device_name";
constexpr auto kDistributor = "distributor";
constexpr auto kEndpoint = "endpoint";
constexpr auto kWebPushP256dh = "webpush_p256dh";
constexpr auto kWebPushPrivateKey = "webpush_private_key";
constexpr auto kWebPushAuth = "webpush_auth";
constexpr auto kIdentityPublicKey = "identity_public_key";
constexpr auto kIdentityPrivateKey = "identity_private_key";
constexpr auto kMasterPushEnabled = "master_push_enabled";
constexpr auto kRetentionDays = "retention_days";
constexpr auto kMinimizeToTray = "minimize_to_tray";

void restrictConfigPermissions(const QString &filePath)
{
    if (filePath.isEmpty()) {
        return;
    }
    const QFileInfo fi(filePath);
    const QString dirPath = fi.absolutePath();
    QDir().mkpath(dirPath);
    QFile::setPermissions(dirPath,
                          QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    if (QFile::exists(filePath)) {
        QFile::setPermissions(filePath, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    }
}

QString typeNotifyKey(int typeId)
{
    return QStringLiteral("type_%1_notify_enabled").arg(typeId);
}

} // namespace

AppPreferences::AppPreferences(QObject *parent)
    : QObject(parent)
    , m_settings(QSettings::IniFormat,
                 QSettings::UserScope,
                 QStringLiteral("skyone.dev"),
                 QStringLiteral("eventpush"))
{
    restrictConfigPermissions(m_settings.fileName());
}

AppPreferences::AppPreferences(const QString &filePath, QObject *parent)
    : QObject(parent)
    , m_settings(filePath, QSettings::IniFormat)
{
    restrictConfigPermissions(m_settings.fileName());
}

AppConfig AppPreferences::config() const
{
    AppConfig cfg;
    cfg.serverUrl = m_settings.value(kServerUrl).toString();
    cfg.deviceId = m_settings.value(kDeviceId).toString();
    cfg.deviceName = m_settings.value(kDeviceName).toString();
    cfg.distributor = m_settings.value(kDistributor).toString();
    cfg.endpoint = m_settings.value(kEndpoint).toString();
    cfg.p256dh = m_settings.value(kWebPushP256dh).toString();
    cfg.privateKey = m_settings.value(kWebPushPrivateKey).toString();
    cfg.auth = m_settings.value(kWebPushAuth).toString();
    cfg.identityPublicKey = m_settings.value(kIdentityPublicKey).toString();
    cfg.identityPrivateKey = m_settings.value(kIdentityPrivateKey).toString();
    cfg.masterPushEnabled = m_settings.value(kMasterPushEnabled, true).toBool();
    cfg.retentionDays = m_settings.value(kRetentionDays, AppConfig::kDefaultRetentionDays).toInt();
    cfg.minimizeToTray = m_settings.value(kMinimizeToTray, true).toBool();
    return cfg;
}

bool AppPreferences::isTypeNotifyEnabled(int typeId) const
{
    return m_settings.value(typeNotifyKey(typeId), true).toBool();
}

void AppPreferences::saveRegistration(const QString &serverUrl,
                                      const QString &deviceId,
                                      const QString &deviceName,
                                      const QString &distributor,
                                      const QString &endpoint,
                                      const QString &p256dh,
                                      const QString &privateKey,
                                      const QString &auth,
                                      const QString &identityPublicKey,
                                      const QString &identityPrivateKey,
                                      bool enabled)
{
    m_settings.setValue(kServerUrl, serverUrl);
    m_settings.setValue(kDeviceId, deviceId);
    m_settings.setValue(kDeviceName, deviceName);
    m_settings.setValue(kDistributor, distributor);
    m_settings.setValue(kEndpoint, endpoint);
    m_settings.setValue(kWebPushP256dh, p256dh);
    m_settings.setValue(kWebPushPrivateKey, privateKey);
    m_settings.setValue(kWebPushAuth, auth);
    m_settings.setValue(kIdentityPublicKey, identityPublicKey);
    m_settings.setValue(kIdentityPrivateKey, identityPrivateKey);
    m_settings.setValue(kMasterPushEnabled, enabled);
    m_settings.sync();
    restrictConfigPermissions(m_settings.fileName());
    Q_EMIT configChanged();
}

void AppPreferences::updateEndpoint(const QString &endpoint)
{
    if (m_settings.value(kEndpoint).toString() == endpoint) {
        return;
    }
    m_settings.setValue(kEndpoint, endpoint);
    m_settings.sync();
    restrictConfigPermissions(m_settings.fileName());
    Q_EMIT configChanged();
}

void AppPreferences::setMasterPushEnabled(bool enabled)
{
    if (m_settings.value(kMasterPushEnabled, true).toBool() == enabled) {
        return;
    }
    m_settings.setValue(kMasterPushEnabled, enabled);
    m_settings.sync();
    restrictConfigPermissions(m_settings.fileName());
    Q_EMIT configChanged();
}

void AppPreferences::setRetentionDays(int days)
{
    if (m_settings.value(kRetentionDays, AppConfig::kDefaultRetentionDays).toInt() == days) {
        return;
    }
    m_settings.setValue(kRetentionDays, days);
    m_settings.sync();
    restrictConfigPermissions(m_settings.fileName());
    Q_EMIT configChanged();
}

void AppPreferences::setMinimizeToTray(bool enabled)
{
    if (m_settings.value(kMinimizeToTray, true).toBool() == enabled) {
        return;
    }
    m_settings.setValue(kMinimizeToTray, enabled);
    m_settings.sync();
    restrictConfigPermissions(m_settings.fileName());
    Q_EMIT configChanged();
}

void AppPreferences::setTypeNotifyEnabled(int typeId, bool enabled)
{
    const QString key = typeNotifyKey(typeId);
    if (m_settings.value(key, true).toBool() == enabled) {
        return;
    }
    m_settings.setValue(key, enabled);
    m_settings.sync();
    restrictConfigPermissions(m_settings.fileName());
    Q_EMIT typeNotifyEnabledChanged(typeId, enabled);
}

void AppPreferences::clearRegistration()
{
    m_settings.remove(kServerUrl);
    m_settings.remove(kDeviceId);
    m_settings.remove(kDeviceName);
    m_settings.remove(kDistributor);
    m_settings.remove(kEndpoint);
    m_settings.remove(kWebPushP256dh);
    m_settings.remove(kWebPushPrivateKey);
    m_settings.remove(kWebPushAuth);
    m_settings.remove(kIdentityPublicKey);
    m_settings.remove(kIdentityPrivateKey);
    m_settings.setValue(kMasterPushEnabled, true);
    m_settings.sync();
    restrictConfigPermissions(m_settings.fileName());
    Q_EMIT configChanged();
}

} // namespace EventPush
