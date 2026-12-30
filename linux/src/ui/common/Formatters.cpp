// SPDX-FileCopyrightText: 2026 skyone-wzw
// SPDX-License-Identifier: AGPL-3.0-only

#include "ui/common/Formatters.h"

#include <algorithm>

namespace EventPush::Formatters {

QString formatTimestamp(qint64 epochMs, const QDateTime &now, const QTimeZone &zone)
{
    const QDateTime dt = QDateTime::fromMSecsSinceEpoch(epochMs, zone);
    const QDateTime localNow = now.toTimeZone(zone);
    if (dt.date() == localNow.date()) {
        return dt.toString(QStringLiteral("HH:mm"));
    }
    if (dt.date().year() == localNow.date().year()) {
        return dt.toString(QStringLiteral("MM-dd HH:mm"));
    }
    return dt.toString(QStringLiteral("yyyy-MM-dd HH:mm"));
}

QString formatDurationSecs(qint64 seconds)
{
    const qint64 safe = std::max<qint64>(0, seconds);
    const qint64 hours = safe / 3600;
    const qint64 minutes = (safe % 3600) / 60;
    const qint64 secs = safe % 60;
    if (hours > 0) {
        return QStringLiteral("%1h %2m %3s").arg(hours).arg(minutes).arg(secs);
    }
    if (minutes > 0) {
        return QStringLiteral("%1m %2s").arg(minutes).arg(secs);
    }
    return QStringLiteral("%1s").arg(secs);
}

QString formatLocalDateTimeSeconds(qint64 epochSeconds, const QTimeZone &zone)
{
    return QDateTime::fromSecsSinceEpoch(epochSeconds, zone)
        .toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"));
}

std::optional<QString> formatTimeRange(std::optional<qint64> startedAtSec,
                                       std::optional<qint64> finishedAtSec,
                                       const QTimeZone &zone)
{
    if (!startedAtSec.has_value() && !finishedAtSec.has_value()) {
        return std::nullopt;
    }
    if (startedAtSec.has_value() && !finishedAtSec.has_value()) {
        return formatLocalDateTimeSeconds(*startedAtSec, zone);
    }
    if (!startedAtSec.has_value() && finishedAtSec.has_value()) {
        return formatLocalDateTimeSeconds(*finishedAtSec, zone);
    }

    const QDateTime start = QDateTime::fromSecsSinceEpoch(*startedAtSec, zone);
    const QDateTime end = QDateTime::fromSecsSinceEpoch(*finishedAtSec, zone);
    if (start.date() == end.date()) {
        return QStringLiteral("%1 – %2")
            .arg(start.toString(QStringLiteral("yyyy-MM-dd HH:mm:ss")),
                 end.toString(QStringLiteral("HH:mm:ss")));
    }
    return QStringLiteral("%1 – %2")
        .arg(start.toString(QStringLiteral("yyyy-MM-dd HH:mm:ss")),
             end.toString(QStringLiteral("yyyy-MM-dd HH:mm:ss")));
}

QString formatRetentionLabel(int days)
{
    if (days <= 0) {
        return QStringLiteral("永久保留");
    }
    return QStringLiteral("%1 天").arg(days);
}

} // namespace EventPush::Formatters
