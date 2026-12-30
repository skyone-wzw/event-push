// SPDX-FileCopyrightText: 2026 skyone-wzw
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "events/EventTypeSpec.h"

#include <QObject>
#include <QString>

#include <optional>

namespace EventPush {

class NotificationHelper : public QObject, public NotificationSink
{
    Q_OBJECT
public:
    explicit NotificationHelper(QObject *parent = nullptr);

    void showEventNotification(int eventType,
                               const QString &eventId,
                               const QString &title,
                               const QString &body,
                               const std::optional<QString> &source,
                               bool isUrgent) override;

    int activeCount() const { return m_activeCount; }

Q_SIGNALS:
    void notificationActivated(int eventType,
                               const QString &eventId,
                               const QString &xdgActivationToken);
    void activeCountChanged(int count);

private:
    int m_activeCount = 0;
};

} // namespace EventPush
