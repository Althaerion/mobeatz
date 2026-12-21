#ifndef MOBEATZ_DRIVERDATETIME_H
#define MOBEATZ_DRIVERDATETIME_H

#include <QDateTime>
#include <atomic>

/**
 * The clock of the drivers. bluetoothdevice and metric name it QDateTime inside their classes, so every
 * QDateTime::currentDateTime() of a driver asks here and the code of the drivers stays as it is.
 *
 * It is the system clock, except while a recording is replayed: then it stands at the time of the replayed event.
 * Distance, calories and time come from time differences and must not depend on the speed of the replay.
 */
class DriverDateTime : public QDateTime {
  public:
    using QDateTime::QDateTime;
    DriverDateTime() = default;
    DriverDateTime(const QDateTime &other) : QDateTime(other) {}

    static DriverDateTime currentDateTime() {
        const qint64 replay = replayTime;
        return replay ? QDateTime::fromMSecsSinceEpoch(replay) : QDateTime::currentDateTime();
    }
    static DriverDateTime currentDateTimeUtc() {
        const qint64 replay = replayTime;
        return replay ? QDateTime::fromMSecsSinceEpoch(replay, Qt::UTC) : QDateTime::currentDateTimeUtc();
    }
    static qint64 currentMSecsSinceEpoch() {
        const qint64 replay = replayTime;
        return replay ? replay : QDateTime::currentMSecsSinceEpoch();
    }

    /** Stops the clock at this time (ms since epoch), 0 returns to the system clock. */
    static void setReplayTime(qint64 ms) { replayTime = ms; }

  private:
    static inline std::atomic<qint64> replayTime{0};
};

#endif // MOBEATZ_DRIVERDATETIME_H
