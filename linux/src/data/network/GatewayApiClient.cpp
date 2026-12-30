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

QString GatewayApiClient::mapHttpError(int statusCode) const
{
    if (statusCode == 401) {
        return QStringLiteral("访问令牌无效");
    }
    if (statusCode == 404) {
        return QStringLiteral("设备不存在或已解绑");
    }
    if (statusCode >= 400 && statusCode <= 499) {
        return QStringLiteral("请求被拒绝 (%1)").arg(statusCode);
    }
    return QStringLiteral("服务器错误 (%1)").arg(statusCode);
}

QNetworkRequest GatewayApiClient::buildRequest(const QString &url, const QString &token) const
{
    QNetworkRequest req{QUrl(url)};
    req.setTransferTimeout(kTimeoutMs);
    req.setRawHeader("Authorization", QByteArrayLiteral("Bearer ") + token.trimmed().toUtf8());
    req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json; charset=utf-8"));
    return req;
}

void GatewayApiClient::verifyAuth(const QString &baseUrl,
                                  const QString &token,
                                  std::function<void(ApiResult<AuthVerifyResponse>)> callback)
{
    QString error;
    const auto normalized = normalizeBaseUrl(baseUrl, &error);
    if (!normalized.has_value()) {
        callback(ApiResult<AuthVerifyResponse>::failure(error));
        return;
    }

    const QString url = *normalized + QStringLiteral("/api/v1/client/auth/verify");
    QNetworkReply *reply = m_nam.get(buildRequest(url, token));
    connect(reply, &QNetworkReply::finished, this, [this, reply, callback = std::move(callback)]() {
        reply->deleteLater();
        const int statusCode = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (statusCode > 0 && (statusCode < 200 || statusCode >= 300)) {
            callback(ApiResult<AuthVerifyResponse>::failure(mapHttpError(statusCode), statusCode));
            return;
        }
        if (reply->error() != QNetworkReply::NoError) {
            callback(ApiResult<AuthVerifyResponse>::failure(QStringLiteral("无法连接服务器")));
            return;
        }

        const auto doc = QJsonDocument::fromJson(reply->readAll());
        if (!doc.isObject()) {
            callback(ApiResult<AuthVerifyResponse>::failure(QStringLiteral("响应格式无效")));
            return;
        }
        const QJsonObject obj = doc.object();
        AuthVerifyResponse resp;
        resp.ok = obj.value(QStringLiteral("ok")).toBool();
        resp.protocolVersion = obj.value(QStringLiteral("protocol_version")).toInt();
        resp.serverVersion = obj.value(QStringLiteral("server_version")).toString();
        callback(ApiResult<AuthVerifyResponse>::success(std::move(resp), statusCode));
    });
}

void GatewayApiClient::registerDevice(
    const QString &baseUrl,
    const QString &token,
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
    json.insert(QStringLiteral("name"), body.name);
    json.insert(QStringLiteral("endpoint"), body.endpoint);
    json.insert(QStringLiteral("p256dh"), body.p256dh);
    json.insert(QStringLiteral("auth"), body.auth);
    if (body.distributor.has_value() && !body.distributor->isEmpty()) {
        json.insert(QStringLiteral("distributor"), *body.distributor);
    }

    const QString url = *normalized + QStringLiteral("/api/v1/client/devices");
    QNetworkReply *reply = m_nam.post(buildRequest(url, token),
                                      QJsonDocument(json).toJson(QJsonDocument::Compact));
    connect(reply, &QNetworkReply::finished, this, [this, reply, callback = std::move(callback)]() {
        reply->deleteLater();
        const int statusCode = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (statusCode > 0 && (statusCode < 200 || statusCode >= 300)) {
            callback(ApiResult<RegisterDeviceResponse>::failure(mapHttpError(statusCode), statusCode));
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
                                 const QString &token,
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
    QNetworkReply *reply = m_nam.get(buildRequest(url, token));
    connect(reply, &QNetworkReply::finished, this, [this, reply, callback = std::move(callback)]() {
        reply->deleteLater();
        const int statusCode = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (statusCode > 0 && (statusCode < 200 || statusCode >= 300)) {
            callback(ApiResult<DeviceInfoResponse>::failure(mapHttpError(statusCode), statusCode));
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
                                    const QString &token,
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

    const QString url = *normalized + QStringLiteral("/api/v1/client/devices/") + deviceId;
    QNetworkReply *reply = m_nam.sendCustomRequest(
        buildRequest(url, token),
        QByteArrayLiteral("PATCH"),
        QJsonDocument(json).toJson(QJsonDocument::Compact));
    connect(reply, &QNetworkReply::finished, this, [this, reply, callback = std::move(callback)]() {
        reply->deleteLater();
        const int statusCode = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (statusCode > 0 && (statusCode < 200 || statusCode >= 300)) {
            callback(ApiResult<DeviceInfoResponse>::failure(mapHttpError(statusCode), statusCode));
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
                                    const QString &token,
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
    QNetworkReply *reply = m_nam.deleteResource(buildRequest(url, token));
    connect(reply, &QNetworkReply::finished, this, [this, reply, callback = std::move(callback)]() {
        reply->deleteLater();
        const int statusCode = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (statusCode == 404) {
            callback(ApiResult<EmptyValue>::success(EmptyValue{}, statusCode));
            return;
        }
        if (statusCode > 0 && (statusCode < 200 || statusCode >= 300)) {
            callback(ApiResult<EmptyValue>::failure(mapHttpError(statusCode), statusCode));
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
