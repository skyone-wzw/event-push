// SPDX-FileCopyrightText: 2026 skyone-wzw
// SPDX-License-Identifier: AGPL-3.0-only

#include "events/EventEnvelope.h"

#include "events/PayloadFrame.h"

#include <QJsonDocument>
#include <QJsonValue>

#include <cmath>
#include <limits>

namespace EventPush::EventJson {

bool readStrictInt64(const QJsonValue &val, qint64 &out)
{
    if (!val.isDouble()) {
        return false;
    }
    const double d = val.toDouble();
    // IEEE-754 double represents integers exactly up to 2^53 (9007199254740992).
    constexpr double kMaxExact = 9007199254740992.0;
    if (!std::isfinite(d) || std::trunc(d) != d || d < -kMaxExact || d > kMaxExact) {
        return false;
    }
    out = static_cast<qint64>(d);
    return true;
}

bool readStrictInt(const QJsonValue &val, int &out)
{
    qint64 wide = 0;
    if (!readStrictInt64(val, wide)) {
        return false;
    }
    if (wide < std::numeric_limits<int>::min() || wide > std::numeric_limits<int>::max()) {
        return false;
    }
    out = static_cast<int>(wide);
    return true;
}

bool optionalStrictInt64(const QJsonObject &obj,
                         const QString &key,
                         std::optional<qint64> &out)
{
    out = std::nullopt;
    const auto it = obj.constFind(key);
    if (it == obj.constEnd() || it->isNull() || it->isUndefined()) {
        return true;
    }
    qint64 v = 0;
    if (!readStrictInt64(*it, v)) {
        return false;
    }
    out = v;
    return true;
}

bool optionalNonNegativeInt64(const QJsonObject &obj,
                              const QString &key,
                              std::optional<qint64> &out)
{
    if (!optionalStrictInt64(obj, key, out)) {
        return false;
    }
    if (out.has_value() && *out < 0) {
        return false;
    }
    return true;
}

bool optionalStrictInt(const QJsonObject &obj,
                       const QString &key,
                       std::optional<int> &out)
{
    out = std::nullopt;
    const auto it = obj.constFind(key);
    if (it == obj.constEnd() || it->isNull() || it->isUndefined()) {
        return true;
    }
    int v = 0;
    if (!readStrictInt(*it, v)) {
        return false;
    }
    out = v;
    return true;
}

bool optionalTrimmedString(const QJsonObject &obj,
                           const QString &key,
                           std::optional<QString> &out)
{
    out = std::nullopt;
    const auto it = obj.constFind(key);
    if (it == obj.constEnd() || it->isNull() || it->isUndefined()) {
        return true;
    }
    if (!it->isString()) {
        return false;
    }
    const QString trimmed = it->toString().trimmed();
    if (!trimmed.isEmpty()) {
        out = trimmed;
    }
    return true;
}

std::optional<RawEventEnvelope> decodeEnvelope(const QByteArray &framedBytes, QString *errorOut)
{
    const auto jsonOpt = unwrapPayloadFrame(framedBytes, errorOut);
    if (!jsonOpt.has_value()) {
        return std::nullopt;
    }

    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(*jsonOpt, &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        if (errorOut) {
            *errorOut = QStringLiteral("Invalid envelope JSON: %1").arg(parseError.errorString());
        }
        return std::nullopt;
    }

    const QJsonObject obj = doc.object();
    const QJsonValue idVal = obj.value(QStringLiteral("id"));
    const QJsonValue typeVal = obj.value(QStringLiteral("type"));
    const QJsonValue tsVal = obj.value(QStringLiteral("timestamp"));
    const QJsonValue payloadVal = obj.value(QStringLiteral("payload"));

    if (!idVal.isString() || !payloadVal.isObject()) {
        if (errorOut) {
            *errorOut = QStringLiteral("Missing required envelope fields");
        }
        return std::nullopt;
    }

    const QString id = idVal.toString().trimmed();
    int type = 0;
    qint64 timestamp = 0;
    if (id.isEmpty() || !readStrictInt(typeVal, type) || type <= 0
        || !readStrictInt64(tsVal, timestamp)) {
        if (errorOut) {
            *errorOut = QStringLiteral("Invalid envelope header fields");
        }
        return std::nullopt;
    }

    std::optional<QString> source;
    if (!optionalTrimmedString(obj, QStringLiteral("source"), source)) {
        if (errorOut) {
            *errorOut = QStringLiteral("Invalid envelope source field");
        }
        return std::nullopt;
    }

    RawEventEnvelope env;
    env.id = id;
    env.type = type;
    env.timestamp = timestamp;
    env.source = std::move(source);
    env.payload = payloadVal.toObject();
    return env;
}

} // namespace EventPush::EventJson
