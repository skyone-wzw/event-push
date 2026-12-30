// SPDX-FileCopyrightText: 2026 skyone-wzw
// SPDX-License-Identifier: AGPL-3.0-only

#include "ui/common/Formatters.h"

#include <QDateTime>
#include <QTimeZone>
#include <QtTest>

using namespace EventPush::Formatters;

class TestFormatters : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void formatsDurations()
    {
        QCOMPARE(formatDurationSecs(-5), QStringLiteral("0s"));
        QCOMPARE(formatDurationSecs(0), QStringLiteral("0s"));
        QCOMPARE(formatDurationSecs(20), QStringLiteral("20s"));
        QCOMPARE(formatDurationSecs(60), QStringLiteral("1m 0s"));
        QCOMPARE(formatDurationSecs(135), QStringLiteral("2m 15s"));
        QCOMPARE(formatDurationSecs(3723), QStringLiteral("1h 2m 3s"));
    }

    void formatsTimestampsAcrossRanges()
    {
        const QTimeZone utc("UTC");
        const QDateTime now(QDate(2025, 6, 15), QTime(14, 30, 0), utc);

        const qint64 sameDay = QDateTime(QDate(2025, 6, 15), QTime(9, 5, 0), utc).toMSecsSinceEpoch();
        const qint64 sameYear = QDateTime(QDate(2025, 3, 2), QTime(18, 45, 0), utc).toMSecsSinceEpoch();
        const qint64 otherYear = QDateTime(QDate(2024, 12, 31), QTime(23, 59, 0), utc).toMSecsSinceEpoch();

        QCOMPARE(formatTimestamp(sameDay, now, utc), QStringLiteral("09:05"));
        QCOMPARE(formatTimestamp(sameYear, now, utc), QStringLiteral("03-02 18:45"));
        QCOMPARE(formatTimestamp(otherYear, now, utc), QStringLiteral("2024-12-31 23:59"));
    }

    void formatsTimeRangeInTargetTimezone()
    {
        const QTimeZone shanghai("Asia/Shanghai");
        const QTimeZone utc("UTC");

        const qint64 start = QDateTime::fromString(QStringLiteral("2025-01-15T18:00:01Z"), Qt::ISODate).toSecsSinceEpoch();
        const qint64 endSameDay = QDateTime::fromString(QStringLiteral("2025-01-15T18:00:21Z"), Qt::ISODate).toSecsSinceEpoch();
        const qint64 endCrossDayUtc = QDateTime::fromString(QStringLiteral("2025-01-16T01:05:10Z"), Qt::ISODate).toSecsSinceEpoch();

        QCOMPARE(formatLocalDateTimeSeconds(start, shanghai), QStringLiteral("2025-01-16 02:00:01"));
        QCOMPARE(formatLocalDateTimeSeconds(start, utc), QStringLiteral("2025-01-15 18:00:01"));

        QCOMPARE(formatTimeRange(start, endSameDay, shanghai).value_or(QString()),
                 QStringLiteral("2025-01-16 02:00:01 – 02:00:21"));
        QCOMPARE(formatTimeRange(start, endCrossDayUtc, utc).value_or(QString()),
                 QStringLiteral("2025-01-15 18:00:01 – 2025-01-16 01:05:10"));
        QCOMPARE(formatTimeRange(start, std::nullopt, shanghai).value_or(QString()),
                 QStringLiteral("2025-01-16 02:00:01"));
        QVERIFY(!formatTimeRange(std::nullopt, std::nullopt, shanghai).has_value());
    }

    void formatsRetentionLabels()
    {
        QCOMPARE(formatRetentionLabel(0), QStringLiteral("永久保留"));
        QCOMPARE(formatRetentionLabel(-1), QStringLiteral("永久保留"));
        QCOMPARE(formatRetentionLabel(7), QStringLiteral("7 天"));
    }
};

QTEST_MAIN(TestFormatters)
#include "test_formatters.moc"
