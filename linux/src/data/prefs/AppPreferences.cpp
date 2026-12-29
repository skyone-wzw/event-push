#include "data/prefs/AppPreferences.h"

namespace EventPush {
namespace {

constexpr auto kServerUrl = "server_url";
constexpr auto kClientToken = "client_token";
constexpr auto kDeviceId = "device_id";
constexpr auto kDeviceName = "device_name";
constexpr auto kDistributor = "distributor";
constexpr auto kEndpoint = "endpoint";
constexpr auto kAesKeyB64 = "aes_key_b64";
constexpr auto kMasterPushEnabled = "master_push_enabled";
constexpr auto kRetentionDays = "retention_days";
constexpr auto kMinimizeToTray = "minimize_to_tray";

QString typeNotifyKey(const QString &typeKey)
{
    return QStringLiteral("type_%1_notify_enabled").arg(typeKey);
}

} // namespace

AppPreferences::AppPreferences(QObject *parent)
    : QObject(parent)
    , m_settings(QSettings::IniFormat,
                 QSettings::UserScope,
                 QStringLiteral("skyone.dev"),
                 QStringLiteral("eventpush"))
{
}

AppPreferences::AppPreferences(const QString &filePath, QObject *parent)
    : QObject(parent)
    , m_settings(filePath, QSettings::IniFormat)
{
}

AppConfig AppPreferences::config() const
{
    AppConfig cfg;
    cfg.serverUrl = m_settings.value(kServerUrl).toString();
    cfg.clientToken = m_settings.value(kClientToken).toString();
    cfg.deviceId = m_settings.value(kDeviceId).toString();
    cfg.deviceName = m_settings.value(kDeviceName).toString();
    cfg.distributor = m_settings.value(kDistributor).toString();
    cfg.endpoint = m_settings.value(kEndpoint).toString();
    cfg.aesKeyB64 = m_settings.value(kAesKeyB64).toString();
    cfg.masterPushEnabled = m_settings.value(kMasterPushEnabled, true).toBool();
    cfg.retentionDays = m_settings.value(kRetentionDays, AppConfig::kDefaultRetentionDays).toInt();
    cfg.minimizeToTray = m_settings.value(kMinimizeToTray, true).toBool();
    return cfg;
}

bool AppPreferences::isTypeNotifyEnabled(const QString &typeKey) const
{
    return m_settings.value(typeNotifyKey(typeKey), true).toBool();
}

void AppPreferences::saveRegistration(const QString &serverUrl,
                                      const QString &clientToken,
                                      const QString &deviceId,
                                      const QString &deviceName,
                                      const QString &distributor,
                                      const QString &endpoint,
                                      const QString &aesKeyB64,
                                      bool enabled)
{
    m_settings.setValue(kServerUrl, serverUrl);
    m_settings.setValue(kClientToken, clientToken);
    m_settings.setValue(kDeviceId, deviceId);
    m_settings.setValue(kDeviceName, deviceName);
    m_settings.setValue(kDistributor, distributor);
    m_settings.setValue(kEndpoint, endpoint);
    m_settings.setValue(kAesKeyB64, aesKeyB64);
    m_settings.setValue(kMasterPushEnabled, enabled);
    m_settings.sync();
    Q_EMIT configChanged();
}

void AppPreferences::updateEndpoint(const QString &endpoint)
{
    if (m_settings.value(kEndpoint).toString() == endpoint) {
        return;
    }
    m_settings.setValue(kEndpoint, endpoint);
    m_settings.sync();
    Q_EMIT configChanged();
}

void AppPreferences::setMasterPushEnabled(bool enabled)
{
    if (m_settings.value(kMasterPushEnabled, true).toBool() == enabled) {
        return;
    }
    m_settings.setValue(kMasterPushEnabled, enabled);
    m_settings.sync();
    Q_EMIT configChanged();
}

void AppPreferences::setRetentionDays(int days)
{
    if (m_settings.value(kRetentionDays, AppConfig::kDefaultRetentionDays).toInt() == days) {
        return;
    }
    m_settings.setValue(kRetentionDays, days);
    m_settings.sync();
    Q_EMIT configChanged();
}

void AppPreferences::setMinimizeToTray(bool enabled)
{
    if (m_settings.value(kMinimizeToTray, true).toBool() == enabled) {
        return;
    }
    m_settings.setValue(kMinimizeToTray, enabled);
    m_settings.sync();
    Q_EMIT configChanged();
}

void AppPreferences::setTypeNotifyEnabled(const QString &typeKey, bool enabled)
{
    const QString key = typeNotifyKey(typeKey);
    if (m_settings.value(key, true).toBool() == enabled) {
        return;
    }
    m_settings.setValue(key, enabled);
    m_settings.sync();
    Q_EMIT typeNotifyEnabledChanged(typeKey, enabled);
}

void AppPreferences::clearRegistration()
{
    m_settings.remove(kServerUrl);
    m_settings.remove(kClientToken);
    m_settings.remove(kDeviceId);
    m_settings.remove(kDeviceName);
    m_settings.remove(kDistributor);
    m_settings.remove(kEndpoint);
    m_settings.remove(kAesKeyB64);
    m_settings.setValue(kMasterPushEnabled, true);
    m_settings.sync();
    Q_EMIT configChanged();
}

} // namespace EventPush
