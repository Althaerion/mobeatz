#include "traininghandover.h"

#include <QTime>
#include <QVariant>

static const char handedOverProperty[] = "mobeatzHandedOver"; // received() then

// Only grow, the drivers add to them
const QVector<metric bluetoothdevice::*> &TrainingHandover::totals() {
    static const QVector<metric bluetoothdevice::*> list{
        &bluetoothdevice::elapsed,    &bluetoothdevice::moving,       &bluetoothdevice::Distance1s,
        &bluetoothdevice::activeKCal, &bluetoothdevice::hrKCal,       &bluetoothdevice::m_jouls,
        &bluetoothdevice::WeightLoss, &bluetoothdevice::elevationAcc, &bluetoothdevice::negativeElevationAcc};
    return list;
}

// Of these some drivers take over the count of the trainer, which knows nothing of the one before
const QVector<metric bluetoothdevice::*> &TrainingHandover::counts() {
    static const QVector<metric bluetoothdevice::*> list{&bluetoothdevice::Distance, &bluetoothdevice::KCal,
                                                         &bluetoothdevice::StepCount};
    return list;
}

// Of these the mean and the maximum go on, the value itself was one of the old driver
const QVector<metric bluetoothdevice::*> &TrainingHandover::readings() {
    static const QVector<metric bluetoothdevice::*> list{&bluetoothdevice::Speed, &bluetoothdevice::Cadence,
                                                         &bluetoothdevice::m_watt};
    return list;
}

TrainingHandover::TrainingHandover(const bluetoothdevice &from)
    : m_modes(from.evaluation.changes()), m_lastUpdate(from._lastTimeUpdate),
      m_withoutConnection(from.secondsWithoutConnection), m_begun(!from._firstUpdate),
      m_paused(from.paused) {
    for (metric bluetoothdevice::*total : totals())
        m_totals.append(from.*total);
    for (metric bluetoothdevice::*count : counts())
        m_counts.append(from.*count);
    for (metric bluetoothdevice::*reading : readings())
        m_readings.append(from.*reading);
    m_readings.append(from.Heart);
    for (int i = 0; i < bluetoothdevice::maxhrzone; i++)
        m_heartZones[i] = from.hrZonesSeconds[i];
}

void TrainingHandover::giveTo(bluetoothdevice &to) const {
    for (int i = 0; i < totals().size(); i++)
        to.*totals().at(i) = m_totals.at(i);
    for (int i = 0; i < counts().size(); i++)
        (to.*counts().at(i)).carryOn(m_counts.at(i));
    for (int i = 0; i < readings().size(); i++) {
        metric &reading = to.*readings().at(i);
        reading = m_readings.at(i);
        reading.setRaw(to.evaluation.rawValues() && &reading != &to.Cadence);
        reading.setValue(0);
    }
    to.Heart = m_readings.constLast(); // from the belt or the trainer, too old after a few seconds
    for (int i = 0; i < bluetoothdevice::maxhrzone; i++)
        to.hrZonesSeconds[i] = m_heartZones[i];
    to._lastTimeUpdate = m_lastUpdate; // the time between the two drivers counts
    to.secondsWithoutConnection = m_withoutConnection;
    to._firstUpdate = !m_begun;
    to.evaluation.carryOn(m_modes, QTime(0, 0).secsTo(to.elapsedTime()));
    to.setPaused(to.isPaused() || m_paused);
    to.setProperty(handedOverProperty, received(to));
}

void TrainingHandover::resume(bluetoothdevice &device, const QList<SessionLine> &lines,
                              const QVector<Evaluation::Change> &modes) {
    const bool paused = device.isPaused();
    device.setPaused(false); // else nothing counts
    device.clearStats();
    double joules = 0;
    int moving = 0;
    for (metric *reading : {&device.Speed, &device.Cadence, &device.m_watt})
        reading->setRaw(true); // the factors are in the file already
    for (const SessionLine &line : lines) {
        if (line.heart > 0)
            device.Heart.setValue(line.heart);
        if (line.missing)
            continue;
        device.Speed.setValue(line.speed);
        device.Cadence.setValue(line.cadence);
        device.m_watt.setValue(line.watt);
        joules += line.watt;
        moving += line.speed > 0;
    }
    const SessionLine &last = lines.constLast();
    device.elapsed += lines.size() - 1; // the seconds count from 0
    device.moving += moving;
    device.Distance += last.distance;
    device.Distance1s += last.distance;
    for (metric *energy : {&device.KCal, &device.hrKCal, &device.activeKCal})
        *energy += last.calories;
    device.m_jouls += joules;
    device.StepCount += last.stepCount;
    device.elevationAcc = last.elevationGain;
    device._firstUpdate = false;
    device.secondsWithoutConnection = 0;
    TrainingHandover handover(device);
    if (!modes.isEmpty())
        handover.m_modes = modes;
    handover.skipTimeUntilNow();
    handover.giveTo(device);
    device.setPaused(paused);
}

// Grows with every packet of the trainer. Not the power: drivers of trainers without one calculate it all the time
quint64 TrainingHandover::received(bluetoothdevice &device) {
    return device.Speed.updateSequence() + device.Cadence.updateSequence();
}

bool TrainingHandover::waitsForValues(bluetoothdevice &device) {
    const QVariant sequence = device.property(handedOverProperty);
    return sequence.isValid() && sequence.toULongLong() == received(device);
}
