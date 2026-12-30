// SPDX-FileCopyrightText: 2026 skyone-wzw
// SPDX-License-Identifier: AGPL-3.0-only

#include "ui/controllers/SetupController.h"

#include "AppContainer.h"
#include "crypto/DeviceIdentityCrypto.h"
#include "crypto/WebPushCrypto.h"
#include "data/network/GatewayApiClient.h"
#include "data/prefs/AppPreferences.h"
#include "push/UnifiedPushManager.h"

#include <QSysInfo>

namespace EventPush {

SetupController::SetupController(AppContainer *container, QObject *parent)
    : QObject(parent)
    , m_container(container)
{
    const QString host = QSysInfo::machineHostName().trimmed();
    m_deviceName = host.isEmpty() ? QStringLiteral("Linux") : host;

    connect(m_container->pushManager,
            &UnifiedPushManager::distributorStateChanged,
            this,
            &SetupController::refreshDistributor);
    refreshDistributor();
}

void SetupController::setServerUrl(const QString &value)
{
    if (m_serverUrl == value) {
        return;
    }
    m_serverUrl = value;
    setError({});
    Q_EMIT serverUrlChanged();
}

void SetupController::setPairingCode(const QString &value)
{
    if (m_pairingCode == value) {
        return;
    }
    m_pairingCode = value;
    setError({});
    Q_EMIT pairingCodeChanged();
}

void SetupController::setDeviceName(const QString &value)
{
    if (m_deviceName == value) {
        return;
    }
    m_deviceName = value;
    setError({});
    Q_EMIT deviceNameChanged();
}

void SetupController::connectAndProceed()
{
    const QString rawUrl = m_serverUrl.trimmed();
    if (rawUrl.isEmpty()) {
        setError(QStringLiteral("请填写服务器地址"));
        return;
    }

    QString normalizeError;
    const auto normalized = GatewayApiClient::normalizeBaseUrl(rawUrl, &normalizeError);
    if (!normalized.has_value()) {
        setError(normalizeError);
        return;
    }

    setLoading(true);
    setError({});

    m_container->apiClient->checkHealth(
        *normalized,
        [this, normalizedUrl = *normalized](ApiResult<EmptyValue> result) {
            if (!result.ok) {
                setLoading(false);
                setError(result.error.isEmpty() ? QStringLiteral("无法连接服务器") : result.error);
                return;
            }
            if (m_serverUrl != normalizedUrl) {
                m_serverUrl = normalizedUrl;
                Q_EMIT serverUrlChanged();
            }
            refreshDistributor();
            m_step = Device;
            Q_EMIT stepChanged();
            setLoading(false);
        });
}

void SetupController::backToAuth()
{
    if (m_isLoading) {
        return;
    }
    m_step = Auth;
    setError({});
    Q_EMIT stepChanged();
}

void SetupController::refreshDistributor()
{
    const DistributorStatus status = m_container->pushManager->inspectDistributor();
    m_distributorFound = status.found;
    m_distributorName = status.displayName;
    m_distributorDetail = status.detail;
    Q_EMIT distributorChanged();
}

void SetupController::registerDevice()
{
    const QString pairingCode = m_pairingCode.trimmed();
    const QString name = m_deviceName.trimmed();
    if (pairingCode.isEmpty()) {
        setError(QStringLiteral("请填写配对码"));
        return;
    }
    if (name.isEmpty()) {
        setError(QStringLiteral("请填写设备名称"));
        return;
    }

    refreshDistributor();
    if (!m_distributorFound) {
        setError(QStringLiteral("未检测到可用的推送服务"));
        return;
    }

    setLoading(true);
    setError({});

    const QString serverUrl = m_serverUrl.trimmed();

    m_container->pushManager->requestRegistration(
        QStringLiteral("EventPush (%1)").arg(name),
        [this, serverUrl, pairingCode, name](RegistrationResult regResult) {
            if (!regResult.ok) {
                setLoading(false);
                setError(regResult.error.isEmpty() ? QStringLiteral("注册失败") : regResult.error);
                return;
            }

            const auto pushKeysOpt = WebPushCrypto::generateKeySet();
            const auto identityKeysOpt = DeviceIdentityCrypto::generateKeyPair();
            if (!pushKeysOpt.has_value() || !identityKeysOpt.has_value()) {
                setLoading(false);
                setError(QStringLiteral("推送通道初始化失败，请重试"));
                return;
            }
            const WebPushKeySet pushKeys = *pushKeysOpt;
            const DeviceIdentityKeyPair identityKeys = *identityKeysOpt;

            RegisterDeviceRequest req;
            req.pairingCode = pairingCode;
            req.name = name;
            req.endpoint = regResult.endpoint;
            req.p256dh = pushKeys.publicKeyB64Url;
            req.auth = pushKeys.authSecretB64Url;
            req.identityPublicKey = identityKeys.publicKeyB64Url;
            req.distributor = regResult.distributor;

            m_container->apiClient->registerDevice(
                serverUrl,
                identityKeys,
                req,
                [this, serverUrl, name, regResult, pushKeys, identityKeys](
                    ApiResult<RegisterDeviceResponse> apiResp) {
                    if (!apiResp.ok) {
                        setLoading(false);
                        setError(apiResp.error.isEmpty() ? QStringLiteral("注册设备失败")
                                                         : apiResp.error);
                        return;
                    }

                    m_container->preferences->saveRegistration(
                        serverUrl,
                        apiResp.value.deviceId,
                        name,
                        regResult.distributor,
                        regResult.endpoint,
                        pushKeys.publicKeyB64Url,
                        pushKeys.privateKeyB64Url,
                        pushKeys.authSecretB64Url,
                        identityKeys.publicKeyB64Url,
                        identityKeys.privateKeyB64Url,
                        apiResp.value.enabled);

                    m_step = Auth;
                    m_pairingCode.clear();
                    Q_EMIT pairingCodeChanged();
                    Q_EMIT stepChanged();
                    setLoading(false);
                    Q_EMIT setupCompleted();
                });
        });
}

void SetupController::setLoading(bool loading)
{
    if (m_isLoading == loading) {
        return;
    }
    m_isLoading = loading;
    Q_EMIT isLoadingChanged();
}

void SetupController::setError(const QString &error)
{
    if (m_errorMessage == error) {
        return;
    }
    m_errorMessage = error;
    Q_EMIT errorMessageChanged();
}

} // namespace EventPush
