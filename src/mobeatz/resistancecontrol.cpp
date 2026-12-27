#include "resistancecontrol.h"

#include "devices/elliptical.h"
#include "traininghandover.h"

#include <QQmlEngine>
#include <QSettings>

namespace {
const QString maximumLevelKey = QStringLiteral("mobeatz/maximum_level");
constexpr int noMaximumLevel = 100;
const QString guidesKey = QStringLiteral("mobeatz/guides");
} // namespace

ResistanceControl *ResistanceControl::instance() {
    static ResistanceControl *control = [] {
        auto *created = new ResistanceControl;
        QQmlEngine::setObjectOwnership(created, QQmlEngine::CppOwnership);
        return created;
    }();
    return control;
}

bool ResistanceControl::controllable(bluetoothdevice *device) {
    elliptical *trainer = dynamic_cast<elliptical *>(device);
    return trainer && trainer->connected() && trainer->canSetResistance();
}

QString ResistanceControl::refusal() const {
    if (controllable())
        return QString();
    if (m_device && m_device->deviceType() == TREADMILL)
        return QStringLiteral("Dieser Trainer läuft als Laufband und lässt sich so nicht steuern. Ist es ein "
                              "Crosstrainer? Dann wähle im Menü unter „Trainer“ die Geräteart „Crosstrainer“.");
    if (m_connected && dynamic_cast<elliptical *>(m_device.data()))
        return QStringLiteral("Dieser Trainer nimmt über Bluetooth keine Stufen an. Stell sie am Gerät.");
    return QStringLiteral("Dieser Trainer lässt sich nicht steuern.");
}

void ResistanceControl::allow(Owner owner) {
    if (owner == m_owner && m_interrupted == Nobody)
        return;
    m_interrupted = Nobody;
    m_lost = false;
    m_owner = owner;
    m_level = m_wanted = 0;
    m_guiding = (owner == HeartRate || owner == Power) && guides();
    m_state = Idle;
    m_held = false;
    emit changed();
}

void ResistanceControl::release(Owner owner) {
    if (owner == Nobody)
        return;
    if (m_owner == owner) {
        allow(Nobody);
    } else if (m_interrupted == owner) {
        m_interrupted = Nobody;
        m_lost = false;
        emit changed();
    }
}

int ResistanceControl::maximumLevel() {
    return qBound(1, QSettings().value(maximumLevelKey, noMaximumLevel).toInt(), noMaximumLevel);
}

void ResistanceControl::setMaximumLevel(int level) {
    const int trainer = controllable() ? qMax(1, int(m_device->maxResistance())) : noMaximumLevel;
    QSettings().setValue(maximumLevelKey, qBound(1, level, trainer));
    emit changed();
}

int ResistanceControl::highest() const {
    return controllable() || m_guiding ? qBound(1, int(m_device->maxResistance()), maximumLevel()) : 0;
}

bool ResistanceControl::regulable() const { return m_connected && dynamic_cast<elliptical *>(m_device.data()); }

bool ResistanceControl::guides() const {
    return regulable() && (!controllable() || QSettings().value(guidesKey, false).toBool());
}

void ResistanceControl::setGuides(bool on) {
    QSettings().setValue(guidesKey, on);
    emit changed();
}

int ResistanceControl::expected() const {
    const int level = reported();
    if (m_guiding)
        return level;
    return m_state == Waiting || level == 0 ? m_level : level;
}

bool ResistanceControl::setByHand(int level) {
    if (!controllable())
        return false;
    m_guiding = false;
    if (m_owner != Hand) {
        if (m_owner != Nobody)
            m_interrupted = m_owner;
        m_owner = Hand;
    }
    m_state = Idle; // the last word, also after an intervention
    return request(Hand, level);
}

bool ResistanceControl::request(Owner owner, int level) {
    if (m_guiding && owner == m_owner) {
        want(qBound(1, level, highest()));
        return true;
    }
    if (owner == Nobody || owner != m_owner || m_state == Intervened || !controllable())
        return false;
    level = qBound(1, level, highest());
    // The driver adds the gear
    m_device->changeResistance(level - qRound(static_cast<elliptical *>(m_device.data())->gears()));
    expect(level);
    return true;
}

void ResistanceControl::programPower(int32_t power) {
    if (!m_device)
        return;
    elliptical *trainer = dynamic_cast<elliptical *>(m_device.data());
    if (trainer && m_owner == Plan && m_state != Intervened) {
        // Some drivers turn the power into a level
        const int before = qRound(trainer->lastRequestedResistance().value());
        trainer->changePower(power);
        const int after = qMin(qRound(trainer->lastRequestedResistance().value()), highest()); // the driver sends no more
        if (qRound(trainer->lastRequestedResistance().value()) > maximumLevel()) { // which the driver does not know
            request(Plan, after);
            return;
        }
        if (after > 0 && (after != before || after != m_level))
            expect(after);
        return;
    }
    // Only notes the target
    const bool automatic = m_device->autoResistance();
    m_device->setAutoResistance(false);
    m_device->changePower(power);
    m_device->setAutoResistance(automatic);
}

void ResistanceControl::resume(Owner owner) {
    if (owner == Plan && returns())
        return allow(Plan);
    if (owner != m_owner || m_state != Intervened)
        return;
    m_level = 0;
    setState(Idle);
}

void ResistanceControl::expect(int level) {
    m_reportedBefore = reported();
    const int from = m_reportedBefore > 0 ? m_reportedBefore : level;
    // The trainer may still be busy with the command before: its reports come first
    const bool busy = m_sentAt >= 0 && m_now - m_sentAt < settlingTime;
    m_low = qMin(qMin(from, level), busy ? m_low : level);
    m_high = qMax(qMax(from, level), busy ? m_high : level);
    m_level = level;
    m_sentAt = m_nearerAt = m_now;
    m_nearest = qAbs(level - from);
    m_otherSince = -1;
    m_moved = false;
    m_held = busy && m_reportedBefore == level;
    m_state = m_reportedBefore == level && !busy ? Following : Waiting;
    emit sent(level);
    emit changed();
}

void ResistanceControl::want(int level) {
    if (m_level == 0) { // the first one: from here
        m_level = m_seen = reported();
        m_seenSince = m_now;
        m_state = Following;
    }
    if (level == m_wanted)
        return;
    m_wanted = level;
    emit wantedChanged(m_seen, m_wanted);
    emit changed();
}

void ResistanceControl::follow(qint64 now) {
    const int level = reported();
    if (level == 0 || m_level == 0)
        return;
    if (level != m_seen) {
        m_seen = level;
        m_seenSince = now;
        emit changed();
    }
    if (level != m_level && level != m_wanted && now - m_seenSince < standingTime)
        return setState(Waiting);
    if (level != m_level) {
        // Not yet as far as wanted: she may only have paused. Else the regulation finds out what fits now
        const bool onTheWay = m_wanted > m_level ? level > m_level && level < m_wanted : level < m_level && level > m_wanted;
        m_level = level;
        m_state = Following;
        if (!onTheWay)
            want(level);
        emit changed();
    }
    setState(Following);
}

int ResistanceControl::reported() const {
    if (!m_device || TrainingHandover::waitsForValues(*m_device))
        return 0;
    // Some drivers estimate a level from the power, or begin with a fixed one. That says nothing about the trainer
    if (m_device->evaluation.enabled() && m_device->evaluation.resistance().source != Evaluation::Sent)
        return 0;
    metric level = m_device->currentResistance();
    return level.updateSequence() > 0 ? qRound(level.value()) : 0;
}

void ResistanceControl::update(bluetoothdevice *device, qint64 now) {
    m_now = now;
    const bool connected = device && device->connected();
    if (device != m_device || connected != m_connected) {
        if (m_connected && m_owner != Nobody) {
            if (m_owner != Hand)
                m_interrupted = m_owner;
            m_owner = Nobody;
            m_guiding = false;
            m_lost = true;
        }
        m_device = device;
        m_connected = connected;
        m_sentAt = -1;
        m_level = 0;
        m_state = Idle;
        emit changed();
    }
    // The driver finds out a moment after the connection
    if (const bool possible = controllable(); possible != m_controllable) {
        m_controllable = possible;
        emit changed();
    }
    if (m_guiding)
        return follow(now);
    if (m_level == 0 || m_state == Intervened)
        return;

    const int level = reported();
    if (level > 0 && qAbs(level - m_level) < m_nearest) {
        m_nearest = qAbs(level - m_level);
        if (m_nearest > 0) // arrived: from now on another level is one of the person
            m_nearerAt = now;
    }
    const bool settled = now - m_sentAt >= settlingTime && (m_nearest == 0 || now - m_nearerAt >= travelTime);
    if (level == 0) {
        if (settled)
            setState(NoAnswer);
        return;
    }
    if (level != m_reportedBefore)
        m_moved = true;
    if (m_held && level != m_level) { // the command before has arrived, now the driver sends this one
        m_held = false;
        m_device->changeResistance(m_level - qRound(static_cast<elliptical *>(m_device.data())->gears()));
    }
    if (level == m_level) {
        m_otherSince = -1;
        if (m_moved || settled)
            setState(Following);
        return;
    }
    if (!settled && level >= m_low && level <= m_high) {
        m_otherSince = -1;
        return;
    }
    if (m_otherSince < 0)
        m_otherSince = now;
    if (now - m_otherSince < noticeTime)
        return;
    if (!m_moved && m_state != Following) {
        setState(NoAnswer);
        return;
    }
    setState(Intervened);
    emit intervened(level);
}

void ResistanceControl::setState(State state) {
    if (state == m_state)
        return;
    m_state = state;
    emit changed();
}
