#include "connectiongap.h"

#include "driverdatetime.h"
#include "qfit.h"

void ConnectionGap::update(bluetoothdevice *device) {
    // Another driver that has taken over the training is still in the same gap
    if (device != m_device && !(device && TrainingHandover::waitsForValues(*device)))
        m_before.reset();
    m_device = device;
    if (!device || !TrainingHandover::begun(*device)) {
        m_before.reset();
        return;
    }
    if (!device->isPaused())
        m_paused = false;
    if (!TrainingHandover::valuesMissing(*device)) {
        m_before.reset();
        if (!m_paused)
            return;
        // Some trainers send a last value after they told that they pause
        if (m_pausedAt.isValid() && m_pausedAt.msecsTo(DriverDateTime::currentDateTime()) < 3000)
            TrainingHandover(*device).giveTo(*device);
        else if (qfit::isMoving(device->deviceType(), device->currentSpeed().value(),
                                       device->currentCadence().value(), device->wattsMetric().value())) {
            m_paused = false;
            emit movingAgain();
        }
        return;
    }

    if (!m_before || m_before->secondsSince(*device) < 0) { // less: a new training
        m_before = std::make_unique<TrainingHandover>(*device);
        m_before->giveTo(*device); // to itself: the last values are over, and the counts of the trainer begin anew
    }
    TrainingHandover::countTime(*device);
    const double lost = m_before->secondsSince(*device);
    if (device->isPaused() || lost < longest)
        return;
    m_before->giveTo(*device);
    device->setPaused(true);
    m_paused = true;
    m_pausedAt = QDateTime();
    emit becamePause(QTime(0, 0).secsTo(device->elapsedTime()), qRound(lost));
}

void ConnectionGap::waitForMovement(bluetoothdevice *device) {
    m_device = device;
    m_before.reset();
    m_pausedAt = QDateTime();
    m_paused = true;
}

void ConnectionGap::setPausedAtTrainer(bool paused) {
    if (!m_device || !TrainingHandover::begun(*m_device))
        return;
    if (paused && !m_device->isPaused()) {
        TrainingHandover(*m_device).giveTo(*m_device); // the last values are over, the next ones may be long after them
        m_device->setPaused(true);
        m_paused = true;
        m_pausedAt = DriverDateTime::currentDateTime();
        emit becamePause(QTime(0, 0).secsTo(m_device->elapsedTime()), 0);
    } else if (!paused && m_paused) {
        m_paused = false;
        emit movingAgain();
    }
}
