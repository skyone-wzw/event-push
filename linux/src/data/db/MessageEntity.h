#pragma once

#include <QString>
#include <QtTypes>

#include <optional>

namespace EventPush {

struct MessageRecord {
    QString id;
    QString type;
    QString title;
    QString body;
    std::optional<QString> source;
    QString rawPayloadJson;
    qint64 createdAt = 0;
    qint64 receivedAt = 0;
    bool isRead = false;
};

struct TypeSummary {
    QString type;
    int totalCount = 0;
    int unreadCount = 0;
    QString latestTitle;
    QString latestBody;
    std::optional<qint64> latestCreatedAt;
};

} // namespace EventPush
