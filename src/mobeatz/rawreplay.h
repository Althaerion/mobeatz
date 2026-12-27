#ifndef MOBEATZ_RAWREPLAY_H
#define MOBEATZ_RAWREPLAY_H

#include "rawrecording.h"

#include <QElapsedTimer>
#include <QObject>
#include <QScopedPointer>
#include <QTimer>
#include <functional>

class QBluetoothDeviceInfo;
class bluetoothdevice;

/**
 * Plays a raw recording into a driver of its own, the same class as in the training. The driver decodes the packets as
 * if they came from the trainer, in the evaluation modes of the training; commands of the recording are not repeated.
 *
 * The clock of the drivers (DriverDateTime) stands at the time of the replayed event, so the result does not depend on
 * the speed. It is one clock for all drivers: only one replay at a time, and none while a trainer is connected.
 */
class RawReplay : public QObject {
    Q_OBJECT
  public:
    enum Settings {
        CurrentSettings, // decode with what is set now
        RecordedSettings // write the recorded gains etc. to QSettings, where they stay: for tests with own settings
    };

    explicit RawReplay(const RawRecording &recording, Settings settings = CurrentSettings, QObject *parent = nullptr);
    ~RawReplay() override;

    /** The driver, null when the recording is invalid or of a driver that is not supported. */
    bluetoothdevice *device() const;

    /** Everything that is left, at once. */
    void runToEnd();
    /** In the event loop. 1 is real time, 10 is ten times as fast. */
    void start(double speed = 1);
    void stop();

  signals:
    void finished();

  private:
    RawRecording m_recording;
    Settings m_settings;
    QScopedPointer<bluetoothdevice> m_device;
    qint64 m_startTime; // ms since epoch
    int m_next = 0;     // index of the next event
    double m_speed = 1;
    qint64 m_playedFrom = 0; // time in the recording at the last start()
    QElapsedTimer m_clock;
    QTimer m_timer;

    // Of the driver
    std::function<void(const QBluetoothUuid &characteristic, const QByteArray &data)> m_packet;
    std::function<void()> m_tick;

    template <class Driver> void prepare(Driver *device, void (Driver::*tick)(), const QBluetoothDeviceInfo &trainer);
    void applySettings(const QJsonObject &settings);
    void applyNext();
    void applyDue();
};

#endif // MOBEATZ_RAWREPLAY_H
