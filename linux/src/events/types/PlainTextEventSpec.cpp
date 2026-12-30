// SPDX-FileCopyrightText: 2026 skyone-wzw
// SPDX-License-Identifier: AGPL-3.0-only

#include "events/types/PlainTextEventSpec.h"

#include <QJsonValue>

namespace EventPush {

int PlainTextEventSpec::typeId() const
{
    return kTypeId;
}

QString PlainTextEventSpec::displayName() const
{
    return QStringLiteral("纯文本消息");
}

QString PlainTextEventSpec::iconName() const
{
    return QStringLiteral("dialog-messages");
}

std::optional<PlainTextPayload> PlainTextEventSpec::decode(const QJsonObject &obj,
                                                           QString *errorOut)
{
    const QJsonValue bodyVal = obj.value(QStringLiteral("body"));
    if (!bodyVal.isString() || bodyVal.toString().trimmed().isEmpty()) {
        if (errorOut) {
            *errorOut = QStringLiteral("plain_text body must not be empty");
        }
        return std::nullopt;
    }

    const QJsonValue titleVal = obj.value(QStringLiteral("title"));
    if (!titleVal.isUndefined() && !titleVal.isNull() && !titleVal.isString()) {
        if (errorOut) {
            *errorOut = QStringLiteral("plain_text title must be a string");
        }
        return std::nullopt;
    }

    PlainTextPayload payload;
    payload.title = titleVal.isString() ? titleVal.toString() : QString();
    payload.body = bodyVal.toString();
    return payload;
}

std::optional<ParsedEvent> PlainTextEventSpec::parsePayload(const QJsonObject &payload,
                                                            QString *errorOut) const
{
    const auto decoded = decode(payload, errorOut);
    if (!decoded.has_value()) {
        return std::nullopt;
    }
    return ParsedEvent{
        decoded->title,
        decoded->body,
        decoded->body,
        false,
    };
}

} // namespace EventPush
