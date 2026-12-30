// SPDX-FileCopyrightText: 2026 skyone-wzw
// SPDX-License-Identifier: AGPL-3.0-only

#include "push/NotificationHelper.h"

#include <KNotification>

namespace EventPush {

NotificationHelper::NotificationHelper(QObject *parent)
    : QObject(parent)
{
}

void NotificationHelper::showEventNotification(int eventType,
                                               const QString &eventId,
                                               const QString &title,
                                               const QString &body,
                                               const std::optional<QString> &source,
                                               bool isUrgent)
{
    auto *notif = new KNotification(QStringLiteral("message"), KNotification::CloseOnTimeout, this);
    notif->setComponentName(QStringLiteral("eventpush"));
    notif->setIconName(QStringLiteral("dev.skyone.eventpush"));
    notif->setTitle(title);

    QString fullText = body;
    if (source.has_value() && !source->trimmed().isEmpty()) {
        const QString src = source->trimmed();
        if (fullText.isEmpty()) {
            fullText = src;
        } else {
            fullText = QStringLiteral("[%1] %2").arg(src, fullText);
        }
    }
    notif->setText(fullText);
    notif->setUrgency(isUrgent ? KNotification::HighUrgency : KNotification::NormalUrgency);
    notif->setAutoDelete(true);

    ++m_activeCount;
    Q_EMIT activeCountChanged(m_activeCount);

    connect(notif, &KNotification::closed, this, [this]() {
        if (m_activeCount > 0) {
            --m_activeCount;
            Q_EMIT activeCountChanged(m_activeCount);
        }
    });

    auto *openAction = notif->addDefaultAction(QStringLiteral("查看详情"));
    connect(openAction,
            &KNotificationAction::activated,
            this,
            [this, notif, eventType, eventId]() {
                Q_EMIT notificationActivated(eventType, eventId, notif->xdgActivationToken());
            });

    notif->sendEvent();
}

} // namespace EventPush
