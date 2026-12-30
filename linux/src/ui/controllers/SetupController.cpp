#include "ui/controllers/SetupController.h"

#include "AppContainer.h"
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

void SetupController::setToken(const QString &value)
{
    if (m_token == value) {
        return;
    }
    m_token = value;
    setError({});
    Q_EMIT tokenChanged();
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

void SetupController::verifyAndProceed()
{
    const QString rawUrl = m_serverUrl.trimmed();
    const QString trimmedToken = m_token.trimmed();
    if (rawUrl.isEmpty() || trimmedToken.isEmpty()) {
        setError(QStringLiteral("请填写服务器地址和访问令牌"));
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

    m_container->apiClient->verifyAuth(
        *normalized,
        trimmedToken,
        [this, normalizedUrl = *normalized](ApiResult<AuthVerifyResponse> result) {
            if (!result.ok) {
                setLoading(false);
                setError(result.error.isEmpty() ? QStringLiteral("验证失败") : result.error);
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
    const QString name = m_deviceName.trimmed();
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
    const QString token = m_token.trimmed();

    m_container->pushManager->requestRegistration(
        QStringLiteral("EventPush (%1)").arg(name),
        [this, serverUrl, token, name](RegistrationResult regResult) {
            if (!regResult.ok) {
                setLoading(false);
                setError(regResult.error.isEmpty() ? QStringLiteral("注册失败") : regResult.error);
                return;
            }

            const auto keySetOpt = WebPushCrypto::generateKeySet();
            if (!keySetOpt.has_value()) {
                setLoading(false);
                setError(QStringLiteral("推送通道初始化失败，请重试"));
                return;
            }
            const WebPushKeySet keySet = *keySetOpt;

            RegisterDeviceRequest req;
            req.name = name;
            req.endpoint = regResult.endpoint;
            req.p256dh = keySet.publicKeyB64Url;
            req.auth = keySet.authSecretB64Url;
            req.distributor = regResult.distributor;

            m_container->apiClient->registerDevice(
                serverUrl,
                token,
                req,
                [this, serverUrl, token, name, regResult, keySet](
                    ApiResult<RegisterDeviceResponse> apiResp) {
                    if (!apiResp.ok) {
                        setLoading(false);
                        setError(apiResp.error.isEmpty() ? QStringLiteral("注册设备失败")
                                                         : apiResp.error);
                        return;
                    }

                    m_container->preferences->saveRegistration(
                        serverUrl,
                        token,
                        apiResp.value.deviceId,
                        name,
                        regResult.distributor,
                        regResult.endpoint,
                        keySet.publicKeyB64Url,
                        keySet.privateKeyB64Url,
                        keySet.authSecretB64Url,
                        apiResp.value.enabled);

                    m_step = Auth;
                    m_token.clear();
                    Q_EMIT tokenChanged();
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
