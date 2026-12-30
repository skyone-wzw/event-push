// SPDX-FileCopyrightText: 2026 skyone-wzw
// SPDX-License-Identifier: AGPL-3.0-only

#include "data/network/GatewayApiClient.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QUrl>

namespace EventPush {
namespace {

constexpr int kTimeoutMs = 15'000;

DeviceInfoResponse parseDeviceInfo(const QJsonObject &obj)
{
    DeviceInfoResponse info;
    info.deviceId = obj.value(QStringLiteral("device_id")).toString();
    info.name = obj.value(QStringLiteral("name")).toString();
    info.endpoint = obj.value(QStringLiteral("endpoint")).toString();
    if (obj.contains(QStringLiteral("distributor")) && obj.value(QStringLiteral("distributor")).isString()) {
        info.distributor = obj.value(QStringLiteral("distributor")).toString();
    }
    info.enabled = obj.value(QStringLiteral("enabled")).toBool(true);
    return info;
}

} // namespace

GatewayApiClient::GatewayApiClient(QObject *parent)
    : QObject(parent)
{
    m_nam.setTransferTimeout(kTimeoutMs);
}

std::optional<QString> GatewayApiClient::normalizeBaseUrl(const QString &raw, QString *errorOut)
{
    QString trimmed = raw.trimmed();
    while (trimmed.endsWith(QLatin1Char('/'))) {
        trimmed.chop(1);
    }

    const QUrl url(trimmed, QUrl::StrictMode);
    if (!url.isValid() || url.host().isEmpty()) {
        if (errorOut) {
            *errorOut = QStringLiteral("服务器地址格式无效");
        }
        return std::nullopt;
    }

    const QString scheme = url.scheme().toLower();
    if (scheme != QStringLiteral("http") && scheme != QStringLiteral("https")) {
        if (errorOut) {
            *errorOut = QStringLiteral("仅支持 http 或 https 地址");
        }
        return std::nullopt;
    }

    return trimmed;
}

QString GatewayApiClient::mapHttpError(int statusCode, bool isPairing) const
{
    if (statusCode == 401) {
        return isPairing
            ? QStringLiteral("配对码无效或已过期")
            : QStringLiteral("身份验证失败，请重新绑定");
    }
    if (statusCode == 403) {
        return QStringLiteral("无权操作该设备");
    }
    if (statusCode == 404) {
        return QStringLiteral("设备不存在或已解绑");
    }
    if (statusCode == 429) {
        return QStringLiteral("尝试次数过多，请稍后再试");
    }
    if (statusCode >= 400 && statusCode <= 499) {
        return QStringLiteral("请求被拒绝 (%1)").arg(statusCode);
    }
    return QStringLiteral("服务器错误 (%1)").arg(statusCode);
}

std::optional<QNetworkRequest> GatewayApiClient::buildSignedRequest(
    const QString &method,
    const QString &url,
    const std::optional<QByteArray> &body,
    const DeviceIdentityKeyPair &identityKeys,
    const QString &keyId,
    QString *errorOut) const
{
    const QUrl qurl(url);
    const HttpSignatureHeaders signedHdrs =
        DeviceIdentityCrypto::signHttpRequest(method, qurl, body, identityKeys, keyId);
    if (!signedHdrs.ok) {
        if (errorOut) {
            *errorOut = QStringLiteral("请求签名失败");
        }
        return std::nullopt;
    }

    QNetworkRequest req{qurl};
    req.setTransferTimeout(kTimeoutMs);
    req.setRawHeader("Signature-Input", signedHdrs.signatureInput);
    req.setRawHeader("Signature", signedHdrs.signature);
    if (body.has_value()) {
        req.setRawHeader("Content-Digest", signedHdrs.contentDigest);
        req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json; charset=utf-8"));
    }
    return req;
}

void GatewayApiClient::checkHealth(const QString &baseUrl,
                                   std::function<void(ApiResult<EmptyValue>)> callback)
{
    QString error;
    const auto normalized = normalizeBaseUrl(baseUrl, &error);
    if (!normalized.has_value()) {
        callback(ApiResult<EmptyValue>::failure(error));
        return;
    }

    QNetworkRequest req{QUrl(*normalized + QStringLiteral("/health"))};
    req.setTransferTimeout(kTimeoutMs);
    QNetworkReply *reply = m_nam.get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply, callback = std::move(callback)]() {
        reply->deleteLater();
        const int statusCode = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (statusCode > 0 && (statusCode < 200 || statusCode >= 300)) {
            callback(ApiResult<EmptyValue>::failure(mapHttpError(statusCode, false), statusCode));
            return;
        }
        if (reply->error() != QNetworkReply::NoError) {
            callback(ApiResult<EmptyValue>::failure(QStringLiteral("无法连接服务器")));
            return;
        }
        callback(ApiResult<EmptyValue>::success(EmptyValue{}, statusCode));
    });
}

void GatewayApiClient::registerDevice(
    const QString &baseUrl,
    const DeviceIdentityKeyPair &identityKeys,
    const RegisterDeviceRequest &body,
    std::function<void(ApiResult<RegisterDeviceResponse>)> callback)
{
    QString error;
    const auto normalized = normalizeBaseUrl(baseUrl, &error);
    if (!normalized.has_value()) {
        callback(ApiResult<RegisterDeviceResponse>::failure(error));
        return;
    }

    QJsonObject json;
    json.insert(QStringLiteral("pairing_code"), body.pairingCode);
    json.insert(QStringLiteral("name"), body.name);
    json.insert(QStringLiteral("endpoint"), body.endpoint);
    json.insert(QStringLiteral("p256dh"), body.p256dh);
    json.insert(QStringLiteral("auth"), body.auth);
    json.insert(QStringLiteral("identity_public_key"), body.identityPublicKey);
    if (body.distributor.has_value() && !body.distributor->isEmpty()) {
        json.insert(QStringLiteral("distributor"), *body.distributor);
    }
    const QByteArray payload = QJsonDocument(json).toJson(QJsonDocument::Compact);

    const QString url = *normalized + QStringLiteral("/api/v1/client/devices");
    const auto req = buildSignedRequest(
        QStringLiteral("POST"),
        url,
        payload,
        identityKeys,
        QString::fromLatin1(DeviceIdentityCrypto::kPairingKeyId),
        &error);
    if (!req.has_value()) {
        callback(ApiResult<RegisterDeviceResponse>::failure(error));
        return;
    }

    QNetworkReply *reply = m_nam.post(*req, payload);
    connect(reply, &QNetworkReply::finished, this, [this, reply, callback = std::move(callback)]() {
        reply->deleteLater();
        const int statusCode = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (statusCode > 0 && (statusCode < 200 || statusCode >= 300)) {
            callback(ApiResult<RegisterDeviceResponse>::failure(mapHttpError(statusCode, true), statusCode));
            return;
        }
        if (reply->error() != QNetworkReply::NoError) {
            callback(ApiResult<RegisterDeviceResponse>::failure(QStringLiteral("无法连接服务器")));
            return;
        }

        const auto doc = QJsonDocument::fromJson(reply->readAll());
        if (!doc.isObject()) {
            callback(ApiResult<RegisterDeviceResponse>::failure(QStringLiteral("响应格式无效")));
            return;
        }
        const QJsonObject obj = doc.object();
        RegisterDeviceResponse resp;
        resp.deviceId = obj.value(QStringLiteral("device_id")).toString();
        resp.enabled = obj.value(QStringLiteral("enabled")).toBool(true);
        callback(ApiResult<RegisterDeviceResponse>::success(std::move(resp), statusCode));
    });
}

void GatewayApiClient::getDevice(const QString &baseUrl,
                                 const DeviceIdentityKeyPair &identityKeys,
                                 const QString &deviceId,
                                 std::function<void(ApiResult<DeviceInfoResponse>)> callback)
{
    QString error;
    const auto normalized = normalizeBaseUrl(baseUrl, &error);
    if (!normalized.has_value()) {
        callback(ApiResult<DeviceInfoResponse>::failure(error));
        return;
    }

    const QString url = *normalized + QStringLiteral("/api/v1/client/devices/") + deviceId;
    const auto req = buildSignedRequest(
        QStringLiteral("GET"), url, std::nullopt, identityKeys, deviceId, &error);
    if (!req.has_value()) {
        callback(ApiResult<DeviceInfoResponse>::failure(error));
        return;
    }

    QNetworkReply *reply = m_nam.get(*req);
    connect(reply, &QNetworkReply::finished, this, [this, reply, callback = std::move(callback)]() {
        reply->deleteLater();
        const int statusCode = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (statusCode > 0 && (statusCode < 200 || statusCode >= 300)) {
            callback(ApiResult<DeviceInfoResponse>::failure(mapHttpError(statusCode, false), statusCode));
            return;
        }
        if (reply->error() != QNetworkReply::NoError) {
            callback(ApiResult<DeviceInfoResponse>::failure(QStringLiteral("无法连接服务器")));
            return;
        }

        const auto doc = QJsonDocument::fromJson(reply->readAll());
        if (!doc.isObject()) {
            callback(ApiResult<DeviceInfoResponse>::failure(QStringLiteral("响应格式无效")));
            return;
        }
        callback(ApiResult<DeviceInfoResponse>::success(parseDeviceInfo(doc.object()), statusCode));
    });
}

void GatewayApiClient::updateDevice(const QString &baseUrl,
                                    const DeviceIdentityKeyPair &identityKeys,
                                    const QString &deviceId,
                                    const UpdateDeviceRequest &patch,
                                    std::function<void(ApiResult<DeviceInfoResponse>)> callback)
{
    QString error;
    const auto normalized = normalizeBaseUrl(baseUrl, &error);
    if (!normalized.has_value()) {
        callback(ApiResult<DeviceInfoResponse>::failure(error));
        return;
    }

    QJsonObject json;
    if (patch.name.has_value()) {
        json.insert(QStringLiteral("name"), *patch.name);
    }
    if (patch.endpoint.has_value()) {
        json.insert(QStringLiteral("endpoint"), *patch.endpoint);
    }
    if (patch.p256dh.has_value()) {
        json.insert(QStringLiteral("p256dh"), *patch.p256dh);
    }
    if (patch.auth.has_value()) {
        json.insert(QStringLiteral("auth"), *patch.auth);
    }
    if (patch.distributor.has_value()) {
        json.insert(QStringLiteral("distributor"), *patch.distributor);
    }
    if (patch.enabled.has_value()) {
        json.insert(QStringLiteral("enabled"), *patch.enabled);
    }
    const QByteArray payload = QJsonDocument(json).toJson(QJsonDocument::Compact);

    const QString url = *normalized + QStringLiteral("/api/v1/client/devices/") + deviceId;
    const auto req = buildSignedRequest(
        QStringLiteral("PATCH"), url, payload, identityKeys, deviceId, &error);
    if (!req.has_value()) {
        callback(ApiResult<DeviceInfoResponse>::failure(error));
        return;
    }

    QNetworkReply *reply = m_nam.sendCustomRequest(*req, QByteArrayLiteral("PATCH"), payload);
    connect(reply, &QNetworkReply::finished, this, [this, reply, callback = std::move(callback)]() {
        reply->deleteLater();
        const int statusCode = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (statusCode > 0 && (statusCode < 200 || statusCode >= 300)) {
            callback(ApiResult<DeviceInfoResponse>::failure(mapHttpError(statusCode, false), statusCode));
            return;
        }
        if (reply->error() != QNetworkReply::NoError) {
            callback(ApiResult<DeviceInfoResponse>::failure(QStringLiteral("无法连接服务器")));
            return;
        }

        const auto doc = QJsonDocument::fromJson(reply->readAll());
        if (!doc.isObject()) {
            callback(ApiResult<DeviceInfoResponse>::failure(QStringLiteral("响应格式无效")));
            return;
        }
        callback(ApiResult<DeviceInfoResponse>::success(parseDeviceInfo(doc.object()), statusCode));
    });
}

void GatewayApiClient::deleteDevice(const QString &baseUrl,
                                    const DeviceIdentityKeyPair &identityKeys,
                                    const QString &deviceId,
                                    std::function<void(ApiResult<EmptyValue>)> callback)
{
    QString error;
    const auto normalized = normalizeBaseUrl(baseUrl, &error);
    if (!normalized.has_value()) {
        callback(ApiResult<EmptyValue>::failure(error));
        return;
    }

    const QString url = *normalized + QStringLiteral("/api/v1/client/devices/") + deviceId;
    const auto req = buildSignedRequest(
        QStringLiteral("DELETE"), url, std::nullopt, identityKeys, deviceId, &error);
    if (!req.has_value()) {
        callback(ApiResult<EmptyValue>::failure(error));
        return;
    }

    QNetworkReply *reply = m_nam.deleteResource(*req);
    connect(reply, &QNetworkReply::finished, this, [this, reply, callback = std::move(callback)]() {
        reply->deleteLater();
        const int statusCode = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (statusCode == 404) {
            callback(ApiResult<EmptyValue>::success(EmptyValue{}, statusCode));
            return;
        }
        if (statusCode > 0 && (statusCode < 200 || statusCode >= 300)) {
            callback(ApiResult<EmptyValue>::failure(mapHttpError(statusCode, false), statusCode));
            return;
        }
        if (reply->error() != QNetworkReply::NoError) {
            callback(ApiResult<EmptyValue>::failure(QStringLiteral("无法连接服务器")));
            return;
        }
        callback(ApiResult<EmptyValue>::success(EmptyValue{}, statusCode));
    });
}

} // namespace EventPush
