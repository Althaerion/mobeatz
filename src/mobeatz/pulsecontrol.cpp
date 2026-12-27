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
constexpr int cautiousLevel = 8; // preset for the first try

// A heart has these values, and changes this much from one value to the next
constexpr double lowestPulse = 40, highestPulse = 230, largestJump = 20; // bpm
constexpr double fastestChange = 1;                                      // bpm per second without a value
constexpr qint64 recent = 3000;                                          // ms, raises only with a pulse of now
constexpr double lowestCadence = 20;                                     // rpm, below nobody trains

// The regulation. The pulse follows a level with a delay of about a minute: every change waits for the effect of the
// one before, by looking ahead along the slope of the pulse. Tried on simulated persons with a delay of 15 to 180 s
// and 2 to 9 bpm per level, see pulseregulationtests.cpp
constexpr double tolerance = 5;                // bpm around the target
constexpr double lookAhead = 90;               // s
constexpr double muchTooHigh = 12;             // bpm above the target, lowers with every interval
constexpr qint64 meanTime = 10000;             // ms, the pulse is a mean over this
constexpr qint64 watchTime = 30000;            // ms, the slope is seen over this
constexpr qint64 secondLowering = 60000;       // ms
constexpr qint64 raiseAfterLowering = 180000;  // ms
constexpr qint64 againTooHigh = 600000;        // ms, until a level that was too high is tried again
} // namespace

PulseControl::PulseControl(QObject *parent) : ResistanceMode(parent), m_offered(AppFunctions::isOn(function)) {}

void PulseControl::connectTo(ResistanceControl *control) {
    m_control = control;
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

QString PulseControl::refusal() const {
    if (m_testing)
        return QStringLiteral("Während des Standardtests bleibt die Pulsregelung aus.");
    if (!m_running)
        return QStringLiteral("Starte zuerst das Training.");
    if (!m_control)
        return QStringLiteral("Dieser Trainer lässt sich nicht steuern.");
    if (!m_control->controllable())
        return m_control->refusal();
    const int level = m_control->expected();
    if (level == 0 || m_control->reported() == 0)
        return QStringLiteral("Der Trainer meldet keine Stufe.");
    if (level > maximumLevel())
        return QStringLiteral("Der Trainer steht auf Stufe %1, das ist über der Höchststufe.").arg(level);
    if (m_heartAt < 0 || m_now - m_heartAt >= silentTime)
        return QStringLiteral("Kein Puls. Prüfe den Pulsgurt.");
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
    m_changedAt = m_sameSince = m_now;
    m_loweredAt = -1;
    m_lastLowered = false;
    m_tooHigh = 0;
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

void PulseControl::note(PulseEvent::Kind kind, int level) {
    const double heart = mean(m_now, meanTime, 0);
    PulseEvent event;
    event.second = m_second;
    event.kind = kind;
    event.level = level;
    event.heart = qRound(qIsFinite(heart) ? heart : m_heart);
    event.target = target();
    event.maximumLevel = maximumLevel();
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
            m_changedAt = m_sameSince = now;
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
    const bool atTarget = qAbs(m_heart - target()) <= tolerance;
    if (now - m_sameSince >= (atTarget ? brokenTimeAtTarget : brokenTime) && now - m_heartAt < silentTime)
        return end(Paused, PulseEvent::Frozen);
    const bool answered = m_control->state() == ResistanceControl::Following;
    if (!answered && now - m_changedAt >= answerTime)
        return end(Paused, PulseEvent::NoAnswer);
    const int level = m_control->level();
    const int maximum = maximumLevel();
    if (level > maximum)
        return end(Paused, PulseEvent::AboveMaximum);

    if (now - m_heartAt >= silentTime)
        return setStatus(m_odd ? QStringLiteral("Puls unplausibel: Stufe bleibt") : QStringLiteral("Kein Puls: Stufe bleibt"));
    if (!answered)
        return setStatus(QStringLiteral("Wartet auf den Trainer"));
    const double heart = mean(now, meanTime, 0);
    if (!qIsFinite(heart))
        return setStatus(QStringLiteral("Beobachtet den Puls"));

    const double earlier = mean(now, watchTime, watchTime - meanTime);
    const double slope = (heart - earlier) / ((watchTime - meanTime) / 1000.0);
    const double coming = qIsFinite(slope) ? heart + slope * lookAhead : heart;
    const int goal = target();
    const qint64 waited = now - m_changedAt;
    const bool mayChange = waited >= interval() * 1000;

    if (heart > goal + tolerance) {
        const bool overMaximum = heart >= m_maximumPulse;
        const bool lower = overMaximum || (coming > goal + tolerance &&
                                           (!m_lastLowered || waited >= secondLowering || heart > goal + muchTooHigh));
        if (level > 1 && mayChange && lower && m_control->request(ResistanceControl::HeartRate, level - 1)) {
            if (!m_lastLowered)
                m_tooHigh = level;
            m_lastLowered = true;
            m_changedAt = m_loweredAt = now;
            note(PulseEvent::Lowered, level - 1);
        }
        return setStatus(overMaximum ? QStringLiteral("Puls über dem Maximalpuls")
                         : level > 1 ? QStringLiteral("Puls zu hoch")
                                     : QStringLiteral("Puls zu hoch, niedrigste Stufe erreicht"));
    }
    if (heart >= goal - tolerance)
        return setStatus(QStringLiteral("Puls im Ziel"));

    // Too low: in doubt it stays
    if (now - m_sameSince >= frozenTime)
        return setStatus(QStringLiteral("Puls steht still: erhöht nicht"));
    if (m_pedalingSince < 0 || now - m_pedalingSince < watchTime)
        return setStatus(QStringLiteral("Kein gleichmäßiger Tritt: erhöht nicht"));
    if (level >= qMin(maximum, m_control->highest()))
        return setStatus(QStringLiteral("Höchststufe erreicht"));
    setStatus(QStringLiteral("Puls noch zu niedrig"));
    const qint64 sinceLowered = m_loweredAt < 0 ? againTooHigh : now - m_loweredAt;
    const bool settled = m_events.constLast().kind != PulseEvent::Raised || waited >= 2 * interval() * 1000;
    if (mayChange && settled && now - m_heartAt <= recent && qIsFinite(slope) && coming < goal - tolerance &&
        sinceLowered >= raiseAfterLowering && (m_tooHigh == 0 || level + 1 < m_tooHigh || sinceLowered >= againTooHigh) &&
        m_control->request(ResistanceControl::HeartRate, level + 1)) {
        m_lastLowered = false;
        m_changedAt = now;
        note(PulseEvent::Raised, level + 1);
    }
}
