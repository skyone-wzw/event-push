#pragma once

#include <QObject>
#include <QTimer>
#include <QtTypes>

#include <optional>

namespace EventPush {

class MessageRepository;
class AppPreferences;

class RetentionCleaner : public QObject
{
    Q_OBJECT
public:
    static constexpr qint64 kMillisPerDay = 86'400'000LL;
    static constexpr int kPeriodicIntervalMs = 6 * 60 * 60 * 1000;

    RetentionCleaner(MessageRepository *repository,
                     AppPreferences *preferences,
                     QObject *parent = nullptr);

    int cleanupIfNeeded(std::optional<qint64> nowMs = std::nullopt);
    void startPeriodicCleanup();

    static std::optional<qint64> cutoffEpochMs(qint64 nowMs, int retentionDays);

private:
    MessageRepository *m_repository = nullptr;
    AppPreferences *m_preferences = nullptr;
    QTimer m_timer;
};

} // namespace EventPush
