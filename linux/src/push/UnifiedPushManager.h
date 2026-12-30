// SPDX-FileCopyrightText: 2026 skyone-wzw
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <QByteArray>
#include <QObject>
#include <QString>
#include <QTimer>

#include <functional>

namespace KUnifiedPush {
class Connector;
}

namespace EventPush {

class AppPreferences;
class GatewayApiClient;
class EventDispatcher;

struct DistributorStatus {
    bool found = false;
    QString serviceName;
    QString displayName;
    QString detail;
};

struct RegistrationResult {
    bool ok = false;
    QString endpoint;
    QString distributor;
    QString error;
};

class UnifiedPushManager : public QObject
{
    Q_OBJECT
public:
    static constexpr auto kServiceName = "dev.skyone.eventpush";
    static constexpr int kDefaultRegistrationTimeoutMs = 20'000;

    UnifiedPushManager(AppPreferences *preferences,
                       GatewayApiClient *apiClient,
                       EventDispatcher *dispatcher,
                       QObject *parent = nullptr);

    DistributorStatus inspectDistributor() const;

    void requestRegistration(const QString &description,
                             std::function<void(RegistrationResult)> callback,
                             int timeoutMs = kDefaultRegistrationTimeoutMs);
    void cancelPendingRegistration();
    void unregister();

Q_SIGNALS:
    void messageProcessed();
    void distributorStateChanged();

private:
    void handleEndpointChanged(const QString &endpoint);
    void handleMessageReceived(const QByteArray &rawMessage);
    void handleConnectorStateChanged();
    void completePendingSuccess(const QString &endpoint);
    void completePendingFailure(const QString &error);

    AppPreferences *m_preferences = nullptr;
    GatewayApiClient *m_apiClient = nullptr;
    EventDispatcher *m_dispatcher = nullptr;
    KUnifiedPush::Connector *m_connector = nullptr;

    QTimer m_registrationTimer;
    std::function<void(RegistrationResult)> m_pendingCallback;
    QString m_pendingDistributor;
};

} // namespace EventPush
