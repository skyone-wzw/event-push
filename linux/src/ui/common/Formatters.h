// SPDX-FileCopyrightText: 2026 skyone-wzw
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <QDateTime>
#include <QString>
#include <QTimeZone>
#include <QtTypes>

#include <optional>

namespace EventPush::Formatters {

QString formatTimestamp(qint64 epochMs,
                        const QDateTime &now = QDateTime::currentDateTime(),
                        const QTimeZone &zone = QTimeZone::systemTimeZone());

QString formatDurationSecs(qint64 seconds);

QString formatLocalDateTimeSeconds(qint64 epochSeconds,
                                   const QTimeZone &zone = QTimeZone::systemTimeZone());

std::optional<QString> formatTimeRange(std::optional<qint64> startedAtSec,
                                       std::optional<qint64> finishedAtSec,
                                       const QTimeZone &zone = QTimeZone::systemTimeZone());

QString formatRetentionLabel(int days);

} // namespace EventPush::Formatters
