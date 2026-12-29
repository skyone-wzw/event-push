#pragma once

#include "events/EventTypeHandler.h"

#include <QObject>
#include <QString>

#include <optional>

namespace EventPush {

class NotificationHelper : public QObject, public NotificationSink
{
    Q_OBJECT
public:
    explicit NotificationHelper(QObject *parent = nullptr);

    void showEventNotification(const QString &eventType,
                               const QString &eventId,
                               const QString &title,
                               const QString &body,
                               const std::optional<QString> &source,
                               bool isUrgent) override;

    int activeCount() const { return m_activeCount; }

Q_SIGNALS:
    void notificationActivated(const QString &eventType,
                               const QString &eventId,
                               const QString &xdgActivationToken);
    void activeCountChanged(int count);

private:
    int m_activeCount = 0;
};

} // namespace EventPush
