#include "push/UnifiedPushManager.h"

#include "crypto/WebPushCrypto.h"
#include "data/network/GatewayApiClient.h"
#include "data/prefs/AppPreferences.h"
#include "events/EventEnvelope.h"
#include "events/EventTypeRegistry.h"

#include <KUnifiedPush/Connector>

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusInterface>
#include <QDBusReply>
#include <QLoggingCategory>
#include <QStringList>

namespace EventPush {
namespace {

QString distributorPrefix()
{
    return QStringLiteral("org.unifiedpush.Distributor.");
}

QString kdeDistributorService()
{
    return QStringLiteral("org.unifiedpush.Distributor.kde");
}

QString kdeProviderStatusText(int status)
{
    // Matches KUnifiedPush Distributor status enum values observed via D-Bus.
    switch (status) {
    case 0:
        return QStringLiteral("未配置");
    case 1:
        return QStringLiteral("已连接");
    case 2:
        return QStringLiteral("连接中");
    case 3:
        return QStringLiteral("已断开");
    default:
        return {};
    }
}

} // namespace

UnifiedPushManager::UnifiedPushManager(AppPreferences *preferences,
                                       GatewayApiClient *apiClient,
                                       EventTypeRegistry *registry,
                                       QObject *parent)
    : QObject(parent)
    , m_preferences(preferences)
    , m_apiClient(apiClient)
    , m_registry(registry)
    , m_connector(new KUnifiedPush::Connector(QString::fromLatin1(kServiceName), this))
{
    // IMPORTANT: Do NOT call contentEncryptionPublicKey() or contentEncryptionAuthSecret().
    // KUnifiedPush::Connector::messageReceived() silently falls back to emitting raw bytes
    // when decryption fails, without exposing whether decryption succeeded. EventPush performs
    // RFC 8291 decryption directly via WebPushCrypto so unencrypted/invalid messages are rejected.
    m_registrationTimer.setSingleShot(true);
    connect(&m_registrationTimer, &QTimer::timeout, this, [this]() {
        completePendingFailure(QStringLiteral("获取推送通道超时，请重试"));
    });

    connect(m_connector,
            &KUnifiedPush::Connector::endpointChanged,
            this,
            &UnifiedPushManager::handleEndpointChanged);
    connect(m_connector,
            &KUnifiedPush::Connector::messageReceived,
            this,
            &UnifiedPushManager::handleMessageReceived);
    connect(m_connector,
            &KUnifiedPush::Connector::stateChanged,
            this,
            &UnifiedPushManager::handleConnectorStateChanged);
}

DistributorStatus UnifiedPushManager::inspectDistributor() const
{
    DistributorStatus info;

    const QDBusConnection bus = QDBusConnection::sessionBus();
    auto *iface = bus.interface();
    if (!bus.isConnected() || !iface) {
        info.detail = QStringLiteral("无法连接系统推送服务");
        return info;
    }

    const QDBusReply<QStringList> namesReply = iface->registeredServiceNames();
    QStringList distributors;
    if (namesReply.isValid()) {
        const QString prefix = distributorPrefix();
        for (const QString &name : namesReply.value()) {
            if (name.startsWith(prefix)) {
                distributors.append(name);
            }
        }
    }

    if (distributors.isEmpty()) {
        info.found = false;
        info.detail = QStringLiteral("请先开启系统推送服务后点击刷新");
        return info;
    }

    const QString kdeSvc = kdeDistributorService();
    const QString chosen = distributors.contains(kdeSvc) ? kdeSvc : distributors.first();
    info.found = true;
    info.serviceName = chosen;

    if (chosen == kdeSvc) {
        QDBusInterface mgmt(kdeSvc,
                            QStringLiteral("/Management"),
                            QStringLiteral("org.kde.kunifiedpush.Management"),
                            bus);
        QString providerId;
        QString statusText;
        if (mgmt.isValid()) {
            const QDBusReply<QString> providerReply = mgmt.call(QStringLiteral("pushProviderId"));
            if (providerReply.isValid()) {
                providerId = providerReply.value().trimmed();
            }
            const QDBusReply<int> statusReply = mgmt.call(QStringLiteral("status"));
            if (statusReply.isValid()) {
                statusText = kdeProviderStatusText(statusReply.value());
            }
        }
        info.displayName = !providerId.isEmpty()
            ? QStringLiteral("KDE 推送服务 (%1)").arg(providerId)
            : QStringLiteral("KDE 推送服务");
        info.detail = statusText;
    } else {
        info.displayName = chosen.mid(distributorPrefix().size());
        info.detail = QString();
    }

    return info;
}

void UnifiedPushManager::requestRegistration(const QString &description,
                                             std::function<void(RegistrationResult)> callback,
                                             int timeoutMs)
{
    cancelPendingRegistration();

    const DistributorStatus status = inspectDistributor();
    if (!status.found || m_connector->state() == KUnifiedPush::Connector::NoDistributor) {
        callback(RegistrationResult{
            false,
            {},
            {},
            QStringLiteral("未检测到可用的推送服务"),
        });
        return;
    }

    // If already registered with a non-empty endpoint, return it immediately since
    // registerClient() may not emit endpointChanged when the endpoint is unchanged.
    if (m_connector->state() == KUnifiedPush::Connector::Registered
        && !m_connector->endpoint().trimmed().isEmpty()) {
        callback(RegistrationResult{
            true,
            m_connector->endpoint().trimmed(),
            status.serviceName,
            {},
        });
        return;
    }

    m_pendingCallback = std::move(callback);
    m_pendingDistributor = status.serviceName;
    m_registrationTimer.start(timeoutMs);
    m_connector->registerClient(description);
}

void UnifiedPushManager::cancelPendingRegistration()
{
    m_registrationTimer.stop();
    m_pendingCallback = nullptr;
    m_pendingDistributor.clear();
}

void UnifiedPushManager::unregister()
{
    cancelPendingRegistration();
    m_connector->unregisterClient();
    m_connector->removeState();
}

void UnifiedPushManager::handleEndpointChanged(const QString &endpoint)
{
    const QString trimmed = endpoint.trimmed();
    if (trimmed.isEmpty()) {
        return;
    }

    if (m_pendingCallback) {
        completePendingSuccess(trimmed);
        return;
    }

    if (!m_preferences || !m_apiClient) {
        return;
    }

    const AppConfig cfg = m_preferences->config();
    if (!cfg.isConfigured() || cfg.endpoint == trimmed) {
        return;
    }

    UpdateDeviceRequest patch;
    patch.endpoint = trimmed;
    const DeviceIdentityKeyPair idKeys{cfg.identityPublicKey, cfg.identityPrivateKey};
    m_apiClient->updateDevice(
        cfg.serverUrl,
        idKeys,
        cfg.deviceId,
        patch,
        [this, trimmed](ApiResult<DeviceInfoResponse> result) {
            if (result.ok) {
                if (m_preferences) {
                    m_preferences->updateEndpoint(trimmed);
                }
            } else {
                qWarning("Failed to sync updated endpoint: %s", qPrintable(result.error));
            }
        });
}

void UnifiedPushManager::handleMessageReceived(const QByteArray &rawMessage)
{
    if (!m_preferences || !m_registry) {
        return;
    }

    const AppConfig cfg = m_preferences->config();
    if (!cfg.isConfigured()) {
        qWarning("Received push message before configuration completed");
        return;
    }

    const WebPushKeySet keys{cfg.p256dh, cfg.privateKey, cfg.auth};
    const CryptoResult decrypted = WebPushCrypto::decrypt(rawMessage, keys);
    if (!decrypted.ok) {
        qWarning("Failed to decrypt push message: %s", qPrintable(decrypted.error));
        return;
    }

    // Decryption layer outputs opaque bytes; payload decoding stays decoupled.
    QString error;
    const auto envelopeOpt = EventJson::decodeEnvelope(decrypted.data, &error);
    if (!envelopeOpt.has_value()) {
        qWarning("Failed to decode event envelope: %s", qPrintable(error));
        return;
    }

    EventTypeHandler *handler = m_registry->find(envelopeOpt->type);
    if (!handler) {
        qWarning("Unsupported event type: %s", qPrintable(envelopeOpt->type));
        return;
    }

    if (!handler->handleIncoming(*envelopeOpt, &error)) {
        qWarning("Failed to handle event %s: %s",
                 qPrintable(envelopeOpt->id),
                 qPrintable(error));
        return;
    }

    Q_EMIT messageProcessed();
}

void UnifiedPushManager::handleConnectorStateChanged()
{
    const auto state = m_connector->state();
    if (m_pendingCallback) {
        if (state == KUnifiedPush::Connector::NoDistributor) {
            completePendingFailure(QStringLiteral("未检测到可用的推送服务"));
        } else if (state == KUnifiedPush::Connector::Error) {
            completePendingFailure(QStringLiteral("推送服务注册失败，请重试"));
        }
    }
    Q_EMIT distributorStateChanged();
}

void UnifiedPushManager::completePendingSuccess(const QString &endpoint)
{
    m_registrationTimer.stop();
    auto cb = std::move(m_pendingCallback);
    const QString distributor = std::move(m_pendingDistributor);
    m_pendingCallback = nullptr;
    m_pendingDistributor.clear();
    if (cb) {
        cb(RegistrationResult{true, endpoint, distributor, {}});
    }
}

void UnifiedPushManager::completePendingFailure(const QString &error)
{
    m_registrationTimer.stop();
    auto cb = std::move(m_pendingCallback);
    m_pendingCallback = nullptr;
    m_pendingDistributor.clear();
    if (cb) {
        cb(RegistrationResult{false, {}, {}, error});
    }
}

} // namespace EventPush
