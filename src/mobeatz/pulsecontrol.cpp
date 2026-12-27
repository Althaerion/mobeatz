#include "pulsecontrol.h"

#include "appfunctions.h"
#include "livestate.h"
#include "standardtest.h"

#include <QSettings>

namespace {
const QString function = QStringLiteral("pulseControl");
const QString targetKey = QStringLiteral("mobeatz/pulse_target");
const QString maximumLevelKey = QStringLiteral("mobeatz/pulse_maximum_level");
const QString intervalKey = QStringLiteral("mobeatz/pulse_interval");
const QString windowKey = QStringLiteral("mobeatz/pulse_window");
const QString delayKey = QStringLiteral("mobeatz/pulse_delay");
constexpr int firstWindow = 5; // bpm
constexpr int usualDelay = 38; // s, measured in a training of an elliptical
constexpr int cautiousLevel = 8; // preset for the first try

// A heart has these values, and changes this much from one value to the next
constexpr double lowestPulse = 40, highestPulse = 230, largestJump = 20; // bpm
constexpr double fastestChange = 1;                                      // bpm per second without a value
constexpr qint64 recent = 3000;                                          // ms, raises only with a pulse of now
constexpr double lowestCadence = 20;                                     // rpm, below nobody trains

// The regulation. The pulse follows the power late: every step waits for the effect of the one before, by looking ahead
// along the slope of the pulse. See pulseregulationtests.cpp for the persons it was tried on
constexpr int longAhead = 90;                  // s
constexpr double nearlyTooMuch = 0.97;         // so many of the W that were too much are too much, too
constexpr double muchTooHigh = 12;             // bpm above the target, lowers with every interval
constexpr qint64 meanTime = 10000;             // ms, the pulse is a mean over this
constexpr qint64 watchTime = 30000;            // ms, the slope is seen over this
constexpr qint64 secondLowering = 60000;       // ms
constexpr qint64 raiseAfterLowering = 180000;  // ms
constexpr qint64 againTooHigh = 600000;        // ms, until a power that was too high is tried again
constexpr qint64 effectTime = 1500;            // ms for each second of the delay: then most of the effect of a step is there
constexpr qint64 measureTime = 15000;          // ms after a step, some trainers and legs need that long
constexpr double sameCadence = 4;              // rpm
constexpr double otherCadence = 8;             // rpm, the pulse may need another power
} // namespace

PulseControl::PulseControl(QObject *parent) : ResistanceMode(parent), m_offered(AppFunctions::isOn(function)) {}

void PulseControl::connectTo(ResistanceControl *control, PowerControl *power) {
    m_control = control;
    m_powerControl = power;
    connect(control, &ResistanceControl::changed, this, [this] {
        if (m_state != Active || m_control->owner() == ResistanceControl::HeartRate)
            emit changed();
        else if (m_control->owner() == ResistanceControl::Hand)
            end(Paused, PulseEvent::Intervened);
        else if (m_control->interrupted() == ResistanceControl::HeartRate)
            end(Paused, PulseEvent::Disconnected);
        else
            end(Off, PulseEvent::Replaced);
    });
}

int PulseControl::highestTarget() const { return qMax(lowestTarget, HeartZones::current().limits().at(4) - 1); }

int PulseControl::target() const {
    const QVector<int> limits = HeartZones::current().limits();
    const int preset = (limits.at(1) + limits.at(2)) / 2; // the middle of zone 2
    return qBound(int(lowestTarget), QSettings().value(targetKey, preset).toInt(), highestTarget());
}

void PulseControl::setTarget(int target) {
    QSettings().setValue(targetKey, qBound(int(lowestTarget), target, highestTarget()));
    emit changed();
}

int PulseControl::maximumLevel() const {
    return qBound(1, QSettings().value(maximumLevelKey, cautiousLevel).toInt(), ResistanceControl::maximumLevel());
}

void PulseControl::setMaximumLevel(int level) {
    QSettings().setValue(maximumLevelKey, qBound(1, level, ResistanceControl::maximumLevel()));
    emit changed();
}

int PulseControl::interval() const {
    return qBound(int(shortestInterval), QSettings().value(intervalKey, longestInterval).toInt(), int(longestInterval));
}

void PulseControl::setInterval(int seconds) {
    QSettings().setValue(intervalKey, qBound(int(shortestInterval), seconds, int(longestInterval)));
    emit changed();
}

int PulseControl::window() const {
    return qBound(int(smallestWindow), QSettings().value(windowKey, firstWindow).toInt(), int(largestWindow));
}

void PulseControl::setWindow(int beats) {
    QSettings().setValue(windowKey, qBound(int(smallestWindow), beats, int(largestWindow)));
    emit changed();
}

int PulseControl::delay() const {
    return qBound(int(shortestDelay), QSettings().value(delayKey, usualDelay).toInt(), int(longestDelay));
}

void PulseControl::setDelay(int seconds) {
    QSettings().setValue(delayKey, qBound(int(shortestDelay), seconds, int(longestDelay)));
    emit changed();
}

QString PulseControl::refusal() const {
    if (m_testing)
        return QStringLiteral("Während des Standardtests bleibt „Puls halten“ aus.");
    if (!m_running)
        return QStringLiteral("Starte zuerst das Training.");
    if (!m_control)
        return QStringLiteral("Dieser Trainer lässt sich nicht steuern.");
    const bool guides = m_control->guides();
    if (!guides && !m_control->controllable())
        return m_control->refusal();
    const int level = m_control->expected();
    if (level == 0 || m_control->reported() == 0)
        return QStringLiteral("Der Trainer meldet keine Stufe.");
    if (!guides && level > maximumLevel())
        return QStringLiteral("Der Trainer steht auf Stufe %1, das ist über der Höchststufe.").arg(level);
    if (m_heartAt < 0 || m_now - m_heartAt >= silentTime)
        return QStringLiteral("Kein Puls. Prüfe den Pulsgurt.");
    if (!m_powerControl->measures())
        return QStringLiteral("Der Trainer meldet keine Watt.");
    return QString();
}

bool PulseControl::start() {
    if (!m_offered || m_state == Active || !refusal().isEmpty())
        return false;
    // The level it already has: nothing changes, but from now on a level set by the person is noticed
    const int level = m_control->expected();
    m_control->allow(ResistanceControl::HeartRate);
    if (!m_control->request(ResistanceControl::HeartRate, level)) {
        m_control->allow(ResistanceControl::Nobody);
        return false;
    }
    m_state = Active;
    m_powerControl->beginToHold();
    m_changedAt = m_steppedAt = m_sameSince = m_now;
    m_stepped = false;
    m_loweredAt = -1;
    m_lastRaised = m_lastLowered = false;
    m_power = m_cadence = m_expected = qQNaN(); // measured in the first seconds
    m_least = 0;
    m_measures = true;
    m_tooMuch = qInf();
    m_triedCadence = qQNaN();
    m_fasterSince = -1;
    m_odd = false;
    m_samples.clear();
    m_status = QStringLiteral("Beobachtet den Puls");
    note(PulseEvent::Started, level);
    return true;
}

void PulseControl::stop() {
    if (m_state != Off)
        end(Off, PulseEvent::Stopped);
}

void PulseControl::trainingStarted() {
    if (m_state == Active)
        end(Off, PulseEvent::Stopped);
    m_state = Off;
    m_events.clear();
    emit changed();
}

void PulseControl::end(State state, PulseEvent::Kind why) {
    m_state = state;
    m_status.clear();
    if (m_control && m_control->owner() == ResistanceControl::HeartRate)
        m_control->allow(ResistanceControl::Nobody);
    note(why, m_control ? m_control->expected() : 0);
    if (state == Paused)
        setStatus(lastText());
}

void PulseControl::note(PulseEvent::Kind kind, int level, const PowerControl::Answer &change) {
    const double heart = mean(m_now, meanTime, 0);
    PulseEvent event;
    event.second = m_second;
    event.kind = kind;
    event.level = level;
    event.heart = qRound(qIsFinite(heart) ? heart : m_heart);
    event.target = target();
    event.maximumLevel = maximumLevel();
    if (change.after != change.before) {
        event.before = change.before;
        event.power = qIsFinite(change.power) ? qRound(change.power) : 0;
        event.neededPower = power();
    }
    m_events.append(event);
    emit noted(event);
    emit changed();
}

void PulseControl::setStatus(const QString &status) {
    if (status == m_status)
        return;
    m_status = status;
    emit changed();
}

void PulseControl::update(const LiveState &live, bluetoothdevice *device, qint64 now) {
    const qint64 passed = now - m_now;
    m_now = now;
    m_running = live.running();
    m_second = live.seconds();
    m_testing = live.plan().active() && StandardTest::levelOf(live.plan().id()) > 0;
    m_maximumPulse = HeartZones::current().maximum();
    const bool offered = AppFunctions::isOn(function);
    if (offered != m_offered) {
        m_offered = offered;
        emit changed();
    }
    const bool other = device != m_device;
    if (other) {
        m_device = device;
        m_sequence = 0;
        m_heartAt = -1;
    }
    if (m_state == Active) {
        if (!offered)
            end(Off, PulseEvent::SwitchedOff);
        else if (m_testing)
            end(Off, PulseEvent::Replaced);
        else if (other || !live.connected()) // ResistanceControl has noticed it before
            end(Paused, PulseEvent::Disconnected);
    } else if (m_state == Paused && (!offered || m_testing)) {
        m_state = Off;
        emit changed();
    }

    if (m_state == Active) {
        if (passed >= lostTime) {
            end(Paused, PulseEvent::Asleep);
        } else if (passed >= silentTime) { // nobody knows what happened meanwhile
            m_samples.clear();
            m_changedAt = m_steppedAt = m_sameSince = now;
            m_pedalingSince = -1;
        }
    }
    readPulse(now);
    metric cadence = device ? device->currentCadence() : metric();
    const bool pedaling = cadence.updateSequence() > 0 && cadence.value() >= lowestCadence;
    m_pedalingSince = !pedaling ? -1 : m_pedalingSince < 0 ? now : m_pedalingSince;

    if (m_state == Active)
        regulate(now);
    const QString refusal = this->refusal();
    if (refusal != m_refusal) {
        m_refusal = refusal;
        emit changed();
    }
}

void PulseControl::readPulse(qint64 now) {
    if (!m_device)
        return;
    metric pulse = m_device->currentHeart();
    if (pulse.updateSequence() == m_sequence)
        return;
    m_sequence = pulse.updateSequence();
    const double value = pulse.value();
    if (!(value > 0)) // the driver has none
        return;
    const double largest = largestJump + fastestChange * (now - m_heartAt) / 1000.0;
    m_odd = value < lowestPulse || value > highestPulse ||
            (m_state == Active && m_heartAt >= 0 && qAbs(value - m_heart) > largest);
    if (m_odd)
        return;
    if (value != m_heart)
        m_sameSince = now;
    m_heart = value;
    m_heartAt = now;
    if (m_state != Active)
        return;
    if (!m_samples.isEmpty() && now - m_samples.constLast().time < 900) // one a second
        m_samples.last().value = value;
    else
        m_samples.append({now, value});
    while (now - m_samples.constFirst().time > watchTime)
        m_samples.removeFirst();
}

double PulseControl::mean(qint64 now, qint64 from, qint64 to) const {
    double sum = 0;
    int count = 0;
    for (const Sample &sample : m_samples) {
        const qint64 age = now - sample.time;
        if (age > from || age < to)
            continue;
        sum += sample.value;
        count++;
    }
    return count >= 5 ? sum / count : qQNaN();
}

void PulseControl::regulate(qint64 now) {
    // Reasons to pause
    if (m_control->state() == ResistanceControl::Intervened)
        return end(Paused, PulseEvent::Intervened);
    if (!m_running)
        return end(Paused, PulseEvent::TrainingPaused);
    if (now - m_heartAt >= lostTime)
        return end(Paused, m_odd ? PulseEvent::Implausible : PulseEvent::NoPulse);
    const bool atTarget = qAbs(m_heart - target()) <= qMin(window(), firstWindow);
    if (now - m_sameSince >= (atTarget ? brokenTimeAtTarget : brokenTime) && now - m_heartAt < silentTime)
        return end(Paused, PulseEvent::Frozen);
    const bool answered = m_control->state() == ResistanceControl::Following;
    const bool guiding = m_control->guiding(); // the person may take her time, and any level
    if (!guiding && !answered && now - m_changedAt >= answerTime)
        return end(Paused, PulseEvent::NoAnswer);
    const int level = m_control->level();
    const int maximum = maximumLevel();
    if (!guiding && level > maximum)
        return end(Paused, PulseEvent::AboveMaximum);

    PowerControl::Order order;
    order.maximumLevel = maximum;
    if (!answered) {
        order.power = m_power;
        if (guiding) // only lowers now, when she suddenly pedals faster
            m_powerControl->hold(order);
        return setStatus(guiding ? QStringLiteral("Wartet, bis die Stufe steht") : QStringLiteral("Wartet auf den Trainer"));
    }

    watchCadence(now);
    measurePower(now, level);
    const QString status = judge(now, level, order);
    order.power = m_power;
    // The pulse of now comes from the power of some time ago
    const qint64 from = (delay() + 10) * 1000, to = (delay() - 10) * 1000;
    const double cause = m_powerControl->powerBetween(from, to), causeCadence = m_powerControl->cadenceBetween(from, to);
    const double cadence = m_powerControl->cadence();
    const PowerControl::Answer change = m_powerControl->hold(order);
    if (change.after != change.before) {
        m_changedAt = now;
        m_lastRaised = change.after > change.before;
        const int step = guiding ? change.step : order.step;
        if (step == 0 || (step > 0) != m_lastRaised) { // only for the power
            note(m_lastRaised ? PulseEvent::Loaded : PulseEvent::Relieved, change.after, change);
        } else {
            m_steppedAt = now;
            m_stepped = true;
            m_cadence = cadence;
            m_measures = true;
            if (m_lastRaised) {
                m_least = qIsFinite(m_power) ? m_power : 0;
                m_expected = qMax(m_least, change.expected);
                m_power = m_expected;
            } else {
                if (!m_lastLowered && !change.own) { // she may only be tired, that says nothing about the pulse
                    m_tooMuch = qIsFinite(cause) ? cause : 0; // unknown: no raise
                    m_tooMuchCadence = qIsFinite(cause) ? causeCadence : 0;
                }
                if (!change.own)
                    m_loweredAt = now;
                m_least = 0;
                m_expected = change.expected;
                m_power = change.power; // until it is measured: a wrong guess must not lower further
            }
            m_lastLowered = !m_lastRaised;
            note(change.own ? PulseEvent::SetByPerson : m_lastRaised ? PulseEvent::Raised : PulseEvent::Lowered, change.after, change);
        }
    }
    setStatus(status);
}

void PulseControl::watchCadence(qint64 now) {
    const double cadence = m_powerControl->steadyCadence();
    if (!qIsFinite(cadence))
        return;
    if (!qIsFinite(m_triedCadence) || cadence < m_triedCadence - otherCadence)
        m_triedCadence = cadence; // slower is no risk
    if (cadence <= m_triedCadence + otherCadence) {
        m_fasterSince = -1;
    } else if (m_fasterSince < 0) {
        m_fasterSince = now;
    } else if (now - m_fasterSince >= delay() * effectTime) {
        m_triedCadence = cadence;
        m_fasterSince = -1;
    }
}

void PulseControl::measurePower(qint64 now, int level) {
    if (!m_measures || (now - m_steppedAt < measureTime && qIsFinite(m_power)))
        return;
    const double cadence = m_powerControl->cadence(), power = m_powerControl->steadyPower(level);
    if (!qIsFinite(power)) // or nobody pedals
        return;
    if (qIsFinite(m_expected) && (!(qAbs(cadence - m_cadence) <= sameCadence) || m_changedAt != m_steppedAt)) {
        m_measures = false; // something else has changed since, the expected power is better
        m_power = m_expected;
        return;
    }
    m_power = qMax(m_least, power);
    m_measures = false;
}

QString PulseControl::judge(qint64 now, int level, PowerControl::Order &order) const {
    if (now - m_heartAt >= silentTime)
        return m_odd ? QStringLiteral("Puls unplausibel: erhöht nicht") : QStringLiteral("Kein Puls: erhöht nicht");
    const double heart = mean(now, meanTime, 0);
    if (!qIsFinite(heart))
        return QStringLiteral("Beobachtet den Puls");
    const double earlier = mean(now, watchTime, watchTime - meanTime);
    const double slope = (heart - earlier) / ((watchTime - meanTime) / 1000.0);
    const double coming = qIsFinite(slope) ? heart + slope * delay() : heart;
    // Before a raise: a slow pulse may still have a long way to go
    const double farther = heart + slope * qMax(longAhead, 2 * delay());
    const int goal = target(), tolerance = window();
    const qint64 waited = now - m_changedAt;
    const bool mayChange = waited >= interval() * 1000;

    const bool overMaximum = heart >= m_maximumPulse;
    if (overMaximum || heart > goal + tolerance) {
        const bool lower = overMaximum || (coming > goal + tolerance && (!m_lastLowered || now - m_steppedAt >= secondLowering ||
                                                                         heart > goal + muchTooHigh));
        if (level > 1 && mayChange && lower)
            order.step = -1;
        order.still = -1;
        return overMaximum ? QStringLiteral("Puls über dem Maximalpuls")
               : level > 1 ? QStringLiteral("Puls zu hoch")
                           : QStringLiteral("Puls zu hoch, niedrigste Stufe erreicht");
    }

    // In doubt it does not raise, neither for the pulse nor to hold the power
    const bool tooLow = heart < goal - tolerance;
    const QString status = tooLow ? QStringLiteral("Puls noch zu niedrig") : QStringLiteral("Puls im Ziel");
    if (now - m_sameSince >= frozenTime)
        return tooLow ? QStringLiteral("Puls steht still: erhöht nicht") : status;
    if (m_pedalingSince < 0 || now - m_pedalingSince < watchTime)
        return tooLow ? QStringLiteral("Kein gleichmäßiger Tritt: erhöht nicht") : status;
    if (!m_powerControl->measures())
        return QStringLiteral("Keine Watt: erhöht nicht");
    if (level >= qMin(order.maximumLevel, m_control->highest()))
        return tooLow ? QStringLiteral("Höchststufe erreicht") : status;
    const qint64 sinceLowered = m_loweredAt < 0 ? againTooHigh : now - m_loweredAt;
    // Clearly slower than then that power says nothing any more
    const bool slower = m_powerControl->steadyCadence() < m_tooMuchCadence - otherCadence;
    order.tooMuch = sinceLowered < againTooHigh && !slower ? m_tooMuch * nearlyTooMuch : qInf();
    order.mayRaise = mayChange && (!m_lastRaised || waited >= 2 * interval() * 1000) && now - m_heartAt <= recent &&
                     qIsFinite(slope) && qMax(heart, farther) <= goal && sinceLowered >= raiseAfterLowering;
    if (tooLow && qIsFinite(slope) && farther <= goal)
        order.still = 1;
    if (order.mayRaise && tooLow && farther < goal - tolerance && (!m_stepped || now - m_steppedAt >= delay() * effectTime))
        order.step = 1; // the pulse itself says so
    else if (m_fasterSince >= 0)
        order.mayRaise = false; // the power it held may be too much now
    return status;
}
