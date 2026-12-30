#pragma once

#include <QList>
#include <QObject>
#include <QSettings>
#include <QString>

namespace EventPush {

struct AppConfig {
    static constexpr int kDefaultRetentionDays = 7;

    static const QList<int> &retentionOptions()
    {
        static const QList<int> opts{1, 3, 7, 14, 30, 90, 0};
        return opts;
    }

    QString serverUrl;
    QString deviceId;
    QString deviceName;
    QString distributor;
    QString endpoint;
    QString p256dh;
    QString privateKey;
    QString auth;
    QString identityPublicKey;
    QString identityPrivateKey;
    bool masterPushEnabled = true;
    int retentionDays = kDefaultRetentionDays;
    bool minimizeToTray = true;

    bool isConfigured() const
    {
        return !serverUrl.trimmed().isEmpty()
            && !deviceId.trimmed().isEmpty()
            && !endpoint.trimmed().isEmpty()
            && !p256dh.trimmed().isEmpty()
            && !privateKey.trimmed().isEmpty()
            && !auth.trimmed().isEmpty()
            && !identityPublicKey.trimmed().isEmpty()
            && !identityPrivateKey.trimmed().isEmpty();
    }
};

class AppPreferences : public QObject
{
    Q_OBJECT
public:
    explicit AppPreferences(QObject *parent = nullptr);
    explicit AppPreferences(const QString &filePath, QObject *parent = nullptr);

    AppConfig config() const;
    bool isTypeNotifyEnabled(const QString &typeKey) const;

    void saveRegistration(const QString &serverUrl,
                          const QString &deviceId,
                          const QString &deviceName,
                          const QString &distributor,
                          const QString &endpoint,
                          const QString &p256dh,
                          const QString &privateKey,
                          const QString &auth,
                          const QString &identityPublicKey,
                          const QString &identityPrivateKey,
                          bool enabled);
    void updateEndpoint(const QString &endpoint);
    void setMasterPushEnabled(bool enabled);
    void setRetentionDays(int days);
    void setMinimizeToTray(bool enabled);
    void setTypeNotifyEnabled(const QString &typeKey, bool enabled);
    void clearRegistration();

Q_SIGNALS:
    void configChanged();
    void typeNotifyEnabledChanged(const QString &typeKey, bool enabled);

private:
    mutable QSettings m_settings;
};

} // namespace EventPush
