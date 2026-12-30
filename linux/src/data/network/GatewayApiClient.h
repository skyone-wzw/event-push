#pragma once

#include <QNetworkAccessManager>
#include <QObject>
#include <QString>

#include <functional>
#include <optional>

namespace EventPush {

template <typename T>
struct ApiResult {
    bool ok = false;
    T value{};
    QString error;
    std::optional<int> statusCode;

    static ApiResult success(T val, std::optional<int> code = std::nullopt)
    {
        return ApiResult{true, std::move(val), {}, code};
    }

    static ApiResult failure(QString message, std::optional<int> code = std::nullopt)
    {
        return ApiResult{false, {}, std::move(message), code};
    }
};

struct EmptyValue {};

struct AuthVerifyResponse {
    bool ok = false;
    int protocolVersion = 0;
    QString serverVersion;
};

struct RegisterDeviceRequest {
    QString name;
    QString endpoint;
    QString p256dh;
    QString auth;
    std::optional<QString> distributor;
};

struct RegisterDeviceResponse {
    QString deviceId;
    bool enabled = true;
};

struct UpdateDeviceRequest {
    std::optional<QString> name;
    std::optional<QString> endpoint;
    std::optional<QString> p256dh;
    std::optional<QString> auth;
    std::optional<QString> distributor;
    std::optional<bool> enabled;
};

struct DeviceInfoResponse {
    QString deviceId;
    QString name;
    QString endpoint;
    std::optional<QString> distributor;
    bool enabled = true;
};

class GatewayApiClient : public QObject
{
    Q_OBJECT
public:
    explicit GatewayApiClient(QObject *parent = nullptr);

    static std::optional<QString> normalizeBaseUrl(const QString &raw, QString *errorOut = nullptr);

    void verifyAuth(const QString &baseUrl,
                    const QString &token,
                    std::function<void(ApiResult<AuthVerifyResponse>)> callback);

    void registerDevice(const QString &baseUrl,
                        const QString &token,
                        const RegisterDeviceRequest &body,
                        std::function<void(ApiResult<RegisterDeviceResponse>)> callback);

    void getDevice(const QString &baseUrl,
                   const QString &token,
                   const QString &deviceId,
                   std::function<void(ApiResult<DeviceInfoResponse>)> callback);

    void updateDevice(const QString &baseUrl,
                      const QString &token,
                      const QString &deviceId,
                      const UpdateDeviceRequest &patch,
                      std::function<void(ApiResult<DeviceInfoResponse>)> callback);

    void deleteDevice(const QString &baseUrl,
                      const QString &token,
                      const QString &deviceId,
                      std::function<void(ApiResult<EmptyValue>)> callback);

private:
    QString mapHttpError(int statusCode) const;
    QNetworkRequest buildRequest(const QString &url, const QString &token) const;

    QNetworkAccessManager m_nam;
};

} // namespace EventPush
