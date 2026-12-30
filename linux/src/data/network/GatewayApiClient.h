// SPDX-FileCopyrightText: 2026 skyone-wzw
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "crypto/DeviceIdentityCrypto.h"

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

struct RegisterDeviceRequest {
    QString pairingCode;
    QString name;
    QString endpoint;
    QString p256dh;
    QString auth;
    QString identityPublicKey;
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

    void checkHealth(const QString &baseUrl,
                     std::function<void(ApiResult<EmptyValue>)> callback);

    void registerDevice(const QString &baseUrl,
                        const DeviceIdentityKeyPair &identityKeys,
                        const RegisterDeviceRequest &body,
                        std::function<void(ApiResult<RegisterDeviceResponse>)> callback);

    void getDevice(const QString &baseUrl,
                   const DeviceIdentityKeyPair &identityKeys,
                   const QString &deviceId,
                   std::function<void(ApiResult<DeviceInfoResponse>)> callback);

    void updateDevice(const QString &baseUrl,
                      const DeviceIdentityKeyPair &identityKeys,
                      const QString &deviceId,
                      const UpdateDeviceRequest &patch,
                      std::function<void(ApiResult<DeviceInfoResponse>)> callback);

    void deleteDevice(const QString &baseUrl,
                      const DeviceIdentityKeyPair &identityKeys,
                      const QString &deviceId,
                      std::function<void(ApiResult<EmptyValue>)> callback);

private:
    QString mapHttpError(int statusCode, bool isPairing) const;
    std::optional<QNetworkRequest> buildSignedRequest(const QString &method,
                                                      const QString &url,
                                                      const std::optional<QByteArray> &body,
                                                      const DeviceIdentityKeyPair &identityKeys,
                                                      const QString &keyId,
                                                      QString *errorOut) const;

    QNetworkAccessManager m_nam;
};

} // namespace EventPush
