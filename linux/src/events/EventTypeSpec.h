// SPDX-FileCopyrightText: 2026 skyone-wzw
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <QJsonObject>
#include <QString>

#include <optional>

namespace EventPush {

class NotificationSink
{
public:
    virtual ~NotificationSink() = default;

    virtual void showEventNotification(int eventType,
                                       const QString &eventId,
                                       const QString &title,
                                       const QString &body,
                                       const std::optional<QString> &source,
                                       bool isUrgent) = 0;
};

struct ParsedEvent {
    QString title;
    QString body;
    QString notificationBody;
    bool isUrgent = false;
};

class EventTypeSpec
{
public:
    virtual ~EventTypeSpec() = default;

    virtual int typeId() const = 0;
    virtual QString displayName() const = 0;
    virtual QString iconName() const = 0;

    virtual std::optional<ParsedEvent> parsePayload(const QJsonObject &payload,
                                                    QString *errorOut = nullptr) const = 0;
};

} // namespace EventPush
