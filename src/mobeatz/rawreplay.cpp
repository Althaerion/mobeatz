#include "rawreplay.h"
#include "devices/flywheelbike/flywheelbike.h"
#include "devices/ftmsbike/ftmsbike.h"
#include "devices/horizontreadmill/horizontreadmill.h"
#include "devices/npecablebike/npecablebike.h"
#include "devices/ypooelliptical/ypooelliptical.h"
#include "driverdatetime.h"
#include "qzsettings.h"
#include "trainerdriver.h"

#include <QBluetoothAddress>
#include <QJsonDocument>
#include <QSettings>

RawReplay::RawReplay(const RawRecording &recording, Settings settings, QObject *parent)
    : QObject(parent), m_recording(recording), m_settings(settings) {
    // Test data has no date. The drivers take a time of 0 for "never".
    const QDateTime start =
        QDateTime::fromString(recording.header[QStringLiteral("start")].toString(), Qt::ISODateWithMs);
    m_startTime = start.isValid() ? start.toMSecsSinceEpoch() : QDateTime(QDate(2000, 1, 1), QTime()).toMSecsSinceEpoch();
    DriverDateTime::setReplayTime(m_startTime);
    applySettings(recording.header[QStringLiteral("settings")].toObject());

    const QBluetoothDeviceInfo trainer(QBluetoothAddress(), recording.header[QStringLiteral("trainer")].toString(), 0);
    const QString driver = recording.header[QStringLiteral("driver")].toString();
    if (driver == QLatin1String("ypooelliptical")) {
        auto device = new ypooelliptical();
        m_device.reset(device);
        device->setProperty(TrainerDriver::chosenProperty, recording.header[QStringLiteral("driverChosen")].toBool());
        device->rawRecorder.setReplaying();
        device->refresh->stop(); // the recording has the ticks
        device->initDone = true; // no commands to start the trainer
        device->deviceDiscovered(trainer);
    } else if (driver == QLatin1String("horizontreadmill")) {
        auto device = new horizontreadmill(false, false);
        m_device.reset(device);
        device->rawRecorder.setReplaying();
        device->refresh->stop();
        device->initDone = true;
        device->deviceDiscovered(trainer);
    } else if (driver == QLatin1String("flywheelbike")) {
        prepareBike(new flywheelbike(false, false), trainer);
    } else if (driver == QLatin1String("npecablebike")) {
        prepareBike(new npecablebike(false, false), trainer);
    } else if (driver == QLatin1String("ftmsbike")) {
        prepareBike(new ftmsbike(false, false, 4, 1), trainer);
    }

    if (m_device)
        m_device->evaluation.setMode(Evaluation::fromId(recording.header[QStringLiteral("mode")].toString()));

    m_timer.setSingleShot(true);
    m_timer.setTimerType(Qt::PreciseTimer);
    connect(&m_timer, &QTimer::timeout, this, &RawReplay::applyDue);
}

template <class Bike> void RawReplay::prepareBike(Bike *bike, const QBluetoothDeviceInfo &trainer) {
    m_device.reset(bike);
    bike->rawRecorder.setReplaying();
    bike->refresh->stop();
    bike->deviceDiscovered(trainer);
}

RawReplay::~RawReplay() {
    m_device.reset();
    DriverDateTime::setReplayTime(0);
}

bluetoothdevice *RawReplay::device() const { return m_device.data(); }

void RawReplay::applySettings(const QJsonObject &recorded) {
    if (m_settings != RecordedSettings)
        return;
    QSettings settings;
    for (auto it = recorded.begin(); it != recorded.end(); ++it)
        settings.setValue(it.key(), it.value().toVariant());
    // recorded as whether the FTMS elliptical is this trainer
    if (recorded.contains(QZSettings::ftms_elliptical))
        settings.setValue(QZSettings::ftms_elliptical, recorded[QZSettings::ftms_elliptical].toBool()
                                                           ? m_recording.header[QStringLiteral("trainer")].toString()
                                                           : QZSettings::default_ftms_elliptical);
}

void RawReplay::applyNext() {
    const RawEvent &event = m_recording.events.at(m_next++);
    DriverDateTime::setReplayTime(m_startTime + event.ms);
    auto elliptical = qobject_cast<ypooelliptical *>(m_device.data());
    auto treadmill = qobject_cast<horizontreadmill *>(m_device.data());
    auto flywheel = qobject_cast<flywheelbike *>(m_device.data());
    auto cable = qobject_cast<npecablebike *>(m_device.data());
    auto ftms = qobject_cast<ftmsbike *>(m_device.data());
    switch (event.type) {
    case RawEvent::Packet:
        if (elliptical)
            elliptical->processCharacteristic(event.characteristic, event.data);
        else if (flywheel)
            flywheel->processCharacteristic(event.characteristic, event.data);
        else if (cable)
            cable->processCharacteristic(event.characteristic, event.data);
        else if (ftms)
            ftms->processCharacteristic(event.characteristic, event.data);
        else
            treadmill->processCharacteristic(event.characteristic, event.data);
        break;
    case RawEvent::Tick:
        if (elliptical)
            elliptical->update();
        else if (flywheel)
            flywheel->updateMetrics();
        else if (cable)
            cable->updateMetrics();
        else if (ftms)
            ftms->updateMetrics();
        else
            treadmill->update();
        break;
    case RawEvent::Paused:
        m_device->setPaused(true);
        break;
    case RawEvent::Resumed:
        m_device->setPaused(false);
        break;
    case RawEvent::TrainingStarted:
        m_device->clearStats();
        break;
    case RawEvent::Settings:
        applySettings(QJsonDocument::fromJson(event.data).object());
        break;
    case RawEvent::Mode:
        m_device->evaluation.setMode(Evaluation::fromId(QString::fromUtf8(event.data)));
        break;
    case RawEvent::PulseControl: // its commands are recorded too
    case RawEvent::Command: // what the trainer did with it is in its packets
        break;
    }
}

void RawReplay::runToEnd() {
    m_timer.stop();
    if (m_device)
        while (m_next < m_recording.events.size())
            applyNext();
    emit finished();
}

void RawReplay::start(double speed) {
    m_speed = speed;
    m_playedFrom = m_next > 0 ? m_recording.events.at(m_next - 1).ms : 0;
    m_clock.start();
    m_timer.start(0);
}

void RawReplay::stop() { m_timer.stop(); }

void RawReplay::applyDue() {
    if (!m_device || m_next >= m_recording.events.size()) {
        emit finished();
        return;
    }
    const qint64 now = m_playedFrom + qint64(m_clock.elapsed() * m_speed);
    while (m_next < m_recording.events.size() && m_recording.events.at(m_next).ms <= now)
        applyNext();
    const qint64 wait = m_next < m_recording.events.size() ? m_recording.events.at(m_next).ms - now : 0;
    m_timer.start(qMax<qint64>(0, qint64(wait / m_speed)));
}
