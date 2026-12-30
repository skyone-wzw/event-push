// SPDX-FileCopyrightText: 2026 skyone-wzw
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "events/EventTypeSpec.h"

#include <QList>
#include <QtTypes>

namespace EventPush {

enum class BackupStatus : int {
    Success = 0,
    Failed = 1,
    Partial = 2,
};

enum class BackupTaskStatus : int {
    Success = 0,
    Failed = 1,
    Skipped = 2,
};

struct BackupTask {
    QString name;
    BackupTaskStatus status = BackupTaskStatus::Success;
    std::optional<qint64> durationSecs;
    std::optional<QString> message;
};

struct BackupReportPayload {
    BackupStatus status = BackupStatus::Success;
    QString host;
    std::optional<qint64> startedAt;
    std::optional<qint64> durationSecs;
    std::optional<QString> message;
    QList<BackupTask> tasks;

    std::optional<qint64> effectiveDurationSecs() const;
    std::optional<qint64> effectiveFinishedAt() const;
};

class BackupReportEventSpec : public EventTypeSpec
{
public:
    static constexpr int kTypeId = 2;

    int typeId() const override;
    QString displayName() const override;
    QString iconName() const override;
    std::optional<ParsedEvent> parsePayload(const QJsonObject &payload,
                                            QString *errorOut = nullptr) const override;

    static std::optional<BackupReportPayload> decode(const QJsonObject &obj,
                                                     QString *errorOut = nullptr);
    static std::optional<BackupReportPayload> decodeJson(const QString &rawJson);

    static QString backupStatusKey(BackupStatus status);
    static QString backupTaskStatusKey(BackupTaskStatus status);
    static QString statusLabel(BackupStatus status);
    static QString buildSummaryTitle(const BackupReportPayload &payload);
    static QString buildSummaryBody(const BackupReportPayload &payload);
    static QString buildNotificationBigText(const BackupReportPayload &payload);
};

} // namespace EventPush
