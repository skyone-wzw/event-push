// SPDX-FileCopyrightText: 2026 skyone-wzw
// SPDX-License-Identifier: AGPL-3.0-only

#include "data/db/RetentionCleaner.h"

#include "data/db/MessageRepository.h"
#include "data/prefs/AppPreferences.h"

#include <QDateTime>

namespace EventPush {

RetentionCleaner::RetentionCleaner(MessageRepository *repository,
                                   AppPreferences *preferences,
                                   QObject *parent)
    : QObject(parent)
    , m_repository(repository)
    , m_preferences(preferences)
{
    m_timer.setInterval(kPeriodicIntervalMs);
    connect(&m_timer, &QTimer::timeout, this, [this]() {
        cleanupIfNeeded();
    });
}

int RetentionCleaner::cleanupIfNeeded(std::optional<qint64> nowMs)
{
    if (!m_repository || !m_preferences) {
        return 0;
    }
    const qint64 effectiveNow = nowMs.value_or(QDateTime::currentMSecsSinceEpoch());
    const int retentionDays = m_preferences->config().retentionDays;
    const auto cutoff = cutoffEpochMs(effectiveNow, retentionDays);
    if (!cutoff.has_value()) {
        return 0;
    }
    return m_repository->deleteOlderThan(*cutoff);
}

void RetentionCleaner::startPeriodicCleanup()
{
    if (!m_timer.isActive()) {
        m_timer.start();
    }
}

std::optional<qint64> RetentionCleaner::cutoffEpochMs(qint64 nowMs, int retentionDays)
{
    if (retentionDays <= 0) {
        return std::nullopt;
    }
    return nowMs - static_cast<qint64>(retentionDays) * kMillisPerDay;
}

} // namespace EventPush
