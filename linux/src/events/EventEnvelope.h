// SPDX-FileCopyrightText: 2026 skyone-wzw
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <QByteArray>
#include <QJsonObject>
#include <QString>
#include <QtTypes>

#include <optional>

namespace EventPush {

struct RawEventEnvelope {
    QString id;
    int type = 0;
    qint64 timestamp = 0;
    std::optional<QString> source;
    QJsonObject payload;
};

namespace EventJson {

std::optional<RawEventEnvelope> decodeEnvelope(const QByteArray &framedBytes,
                                               QString *errorOut = nullptr);

bool readStrictInt64(const QJsonValue &val, qint64 &out);
bool readStrictInt(const QJsonValue &val, int &out);

// Optional field helpers return false when the field is present with an invalid type/value.
bool optionalStrictInt64(const QJsonObject &obj,
                         const QString &key,
                         std::optional<qint64> &out);
bool optionalNonNegativeInt64(const QJsonObject &obj,
                              const QString &key,
                              std::optional<qint64> &out);
bool optionalStrictInt(const QJsonObject &obj,
                       const QString &key,
                       std::optional<int> &out);
bool optionalTrimmedString(const QJsonObject &obj,
                           const QString &key,
                           std::optional<QString> &out);

} // namespace EventJson

} // namespace EventPush
