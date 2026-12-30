// SPDX-FileCopyrightText: 2026 skyone-wzw
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <QString>
#include <QtTypes>

#include <optional>

namespace EventPush {

struct MessageRecord {
    QString id;
    int type = 0;
    QString title;
    QString body;
    std::optional<QString> source;
    QString payload;
    qint64 createdAt = 0;
    qint64 receivedAt = 0;
    bool isRead = false;
};

struct TypeSummary {
    int type = 0;
    int totalCount = 0;
    int unreadCount = 0;
    QString latestTitle;
    QString latestBody;
    std::optional<qint64> latestCreatedAt;
};

} // namespace EventPush
