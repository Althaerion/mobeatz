#include "powercontrol.h"

#include "appfunctions.h"
#include "livestate.h"
#include "standardtest.h"

#include <QSettings>

#include <numeric>

namespace {
const QString function = QStringLiteral("powerHold");
const QString targetKey = QStringLiteral("mobeatz/power_target");
const QString maximumLevelKey = QStringLiteral("mobeatz/power_maximum_level");
constexpr int firstTarget = 100; // W
constexpr int cautiousLevel = 8; // preset for the first try

constexpr double lowestCadence = 20; // rpm, below nobody trains

// Raises only when the cadence stays: the last 3 seconds are like those 5 to 8 seconds ago
constexpr qint64 steadyTime = 8000; // ms
constexpr double steadyTrend = 3;   // rpm between the two
constexpr double steadyRange = 10;  // rpm from the lowest to the highest

// The cadence rises suddenly: the last two seconds against 4 to 10 seconds ago, and not only one of them
constexpr double spurt = 5, spurtEach = 3; // rpm
constexpr qint64 spurtFrom = 10000, spurtTo = 4000; // ms

// A person never pedals quite evenly: back up after down, or down after up, only when it was wrong for longer
constexpr qint64 turnTime = 20000; // ms

constexpr qint64 tooMuchTime = 600000; // ms, until a level that was too much is tried again whatever it was

double meanOf(const QVector<double> &values) {
    return values.isEmpty() ? qQNaN() : std::accumulate(values.begin(), values.end(), 0.0) / values.size();
}
} // namespace

PowerControl::PowerControl(QObject *parent) : ResistanceMode(parent), m_offered(AppFunctions::isOn(function)) {}

void PowerControl::connectTo(ResistanceControl *control) {
    m_control = control;
    connect(control, &ResistanceControl::changed, this, [this] {
        if (m_state != Active || m_control->owner() == ResistanceControl::Power)
            emit changed();
        else if (m_control->owner() == ResistanceControl::Hand)
            end(Paused, QStringLiteral("Pausiert: Stufe %1 von Hand gewählt").arg(m_control->expected()));
        else if (m_control->interrupted() == ResistanceControl::Power)
            disconnected();
        else
            end(Off, QStringLiteral("Beendet: Etwas anderes stellt den Widerstand"));
    });
}

int PowerControl::target() const {
    return qBound(int(lowestTarget), QSettings().value(targetKey, firstTarget).toInt(), int(highestTarget));
}

void PowerControl::setTarget(int target) {
    QSettings().setValue(targetKey, qBound(int(lowestTarget), target, int(highestTarget)));
    emit changed();
}

int PowerControl::maximumLevel() const {
    return qBound(1, QSettings().value(maximumLevelKey, cautiousLevel).toInt(), ResistanceControl::maximumLevel());
}

void PowerControl::setMaximumLevel(int level) {
    QSettings().setValue(maximumLevelKey, qBound(1, level, ResistanceControl::maximumLevel()));
    emit changed();
}

QString PowerControl::refusal() const {
    if (m_testing)
        return QStringLiteral("Während des Standardtests bleibt „Watt halten“ aus.");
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
    // Watts calculated from the speed say nothing about the level
    if (m_valuesAt < 0 || m_now - m_valuesAt >= silentTime ||
        (m_device->evaluation.enabled() && m_device->evaluation.power().source == Evaluation::Calculated))
        return QStringLiteral("Der Trainer meldet keine Watt.");
    return QString();
}

bool PowerControl::start() {
    if (!m_offered || m_state == Active || !refusal().isEmpty())
        return false;
    // The level it already has: nothing changes, but from now on a level set by the person is noticed
    const int level = m_control->expected();
    m_control->allow(ResistanceControl::Power);
    if (!m_control->request(ResistanceControl::Power, level)) {
        m_control->allow(ResistanceControl::Nobody);
        return false;
    }
    m_state = Active;
    m_interrupted = false;
    m_changedAt = m_now;
    m_direction = 0;
    m_spurtFrom = qQNaN();
    m_tooMuchLevel = 0;
    m_status = QStringLiteral("Beobachtet die Watt");
    note(QStringLiteral("Eingeschaltet bei Stufe %1, Ziel %2 W").arg(level).arg(target()), level, level, {});
    return true;
}

void PowerControl::stop() {
    if (m_state != Off)
        end(Off, QStringLiteral("Von dir gestoppt"));
}

void PowerControl::trainingStarted() {
    if (m_state == Active)
        end(Off, QStringLiteral("Beendet: neues Training"));
    m_state = Off;
    m_lastText.clear();
    m_lastSecond = 0;
    emit changed();
}

void PowerControl::disconnected() {
    end(Paused, QStringLiteral("Pausiert: Verbindung zum Trainer verloren"));
    m_interrupted = true;
    emit changed();
}

void PowerControl::end(State state, const QString &why) {
    m_state = state;
    m_interrupted = false;
    m_status.clear();
    if (m_control && m_control->owner() == ResistanceControl::Power)
        m_control->allow(ResistanceControl::Nobody);
    const int level = m_control ? m_control->expected() : 0;
    note(why, level, level, {});
    if (state == Paused)
        setStatus(why);
}

void PowerControl::note(const QString &what, int before, int after, const Values &values) {
    m_lastText = what;
    m_lastSecond = m_second;
    const auto number = [](double value) { return QString::number(qIsFinite(value) ? qRound(value) : 0); };
    emit noted(QStringLiteral("%1 %2 %3 %4 %5 %6 ")
                   .arg(m_second)
                   .arg(before)
                   .arg(after)
                   .arg(number(values.power), number(values.cadence))
                   .arg(target()) +
               what);
    emit changed();
}

void PowerControl::setStatus(const QString &status) {
    if (status == m_status)
        return;
    m_status = status;
    emit changed();
}

void PowerControl::update(const LiveState &live, bluetoothdevice *device, qint64 now) {
    const qint64 passed = now - m_now;
    m_now = now;
    m_running = live.running();
    m_second = live.seconds();
    m_testing = live.plan().active() && StandardTest::levelOf(live.plan().id()) > 0;
    const bool offered = AppFunctions::isOn(function);
    if (offered != m_offered) {
        m_offered = offered;
        emit changed();
    }
    const bool other = device != m_device;
    if (other) {
        m_device = device;
        m_sequence = 0;
    }
    if (other || !live.connected()) {
        m_valuesAt = -1;
        m_samples.clear();
    }
    if (m_state == Active) {
        if (!offered)
            end(Off, QStringLiteral("Beendet: Funktion abgeschaltet"));
        else if (m_testing)
            end(Off, QStringLiteral("Beendet: Standardtest"));
        else if (other || !live.connected()) // ResistanceControl has noticed it before
            disconnected();
        else if (passed >= lostTime)
            end(Paused, QStringLiteral("Pausiert: Die App war angehalten"));
        else if (passed >= silentTime) { // nobody knows what happened meanwhile
            m_samples.clear();
            m_changedAt = now;
        }
    } else if (m_state == Paused && (!offered || m_testing)) {
        m_state = Off;
        emit changed();
    }

    readValues(now);
    if (m_state == Active)
        regulate(now);
    const QString refusal = this->refusal();
    if (refusal != m_refusal) {
        m_refusal = refusal;
        emit changed();
    }
}

void PowerControl::readValues(qint64 now) {
    if (!m_device)
        return;
    metric power = m_device->wattsMetric(), cadence = m_device->currentCadence();
    if (power.updateSequence() == m_sequence)
        return;
    m_sequence = power.updateSequence();
    // The drivers write 0 when the trainer sends no power. Nobody pedals with 0 W
    const bool pedaling = cadence.value() >= lowestCadence;
    if (cadence.updateSequence() == 0 || !qIsFinite(power.value()) || !qIsFinite(cadence.value()) ||
        (pedaling && !(power.value() > 0)))
        return;
    m_valuesAt = now;
    const Sample sample{now, power.value(), cadence.value(), m_control ? m_control->reported() : 0};
    if (!m_samples.isEmpty() && now - m_samples.constLast().time < 900) // one a second
        return;
    m_samples.append(sample);
    while (now - m_samples.constFirst().time > keptTime)
        m_samples.removeFirst();
}

PowerControl::Values PowerControl::mean(qint64 now, qint64 from, qint64 to, int level) const {
    QVector<double> power, cadence;
    for (const Sample &sample : m_samples) {
        const qint64 age = now - sample.time;
        if (age >= from || age < to || (level > 0 && sample.level != level))
            continue;
        power.append(sample.power);
        cadence.append(sample.cadence);
    }
    return {meanOf(power), meanOf(cadence), power.size()};
}

bool PowerControl::steady(qint64 now) const {
    double lowest = qInf(), highest = 0;
    for (const Sample &sample : m_samples) {
        if (now - sample.time >= steadyTime)
            continue;
        lowest = qMin(lowest, sample.cadence);
        highest = qMax(highest, sample.cadence);
    }
    const Values latest = mean(now, 3000, 0), before = mean(now, steadyTime, 5000);
    return latest.count > 0 && before.count > 0 && lowest >= lowestCadence && highest - lowest <= steadyRange &&
           qAbs(latest.cadence - before.cadence) <= steadyTrend;
}

void PowerControl::regulate(qint64 now) {
    // Reasons to pause
    if (m_control->state() == ResistanceControl::Intervened)
        return end(Paused, QStringLiteral("Pausiert: Stufe %1 von Hand gewählt").arg(m_control->reported()));
    if (!m_running)
        return end(Paused, QStringLiteral("Pausiert: Training angehalten"));
    if (now - m_valuesAt >= lostTime)
        return end(Paused, QStringLiteral("Pausiert: Der Trainer meldet keine Watt"));
    if (m_control->state() != ResistanceControl::Following && now - m_changedAt >= answerTime)
        return end(Paused, QStringLiteral("Pausiert: Der Trainer bestätigt die Stufe nicht"));
    const int level = m_control->level();
    if (level > maximumLevel())
        return end(Paused, QStringLiteral("Pausiert: Stufe %1 liegt über der Höchststufe %2").arg(level).arg(maximumLevel()));

    if (now - m_valuesAt >= silentTime)
        return setStatus(QStringLiteral("Keine Watt: Stufe bleibt"));
    // Also when the person has just pressed a button there: ResistanceControl needs a moment to be sure
    if (m_control->state() != ResistanceControl::Following || m_control->reported() != level)
        return setStatus(QStringLiteral("Wartet auf den Trainer"));

    if (relieve(now, level))
        return;
    const Values values = mean(now, meanTime, 0, level);
    if (values.count < 4)
        return setStatus(QStringLiteral("Beobachtet die Watt"));
    if (!(values.cadence >= lowestCadence))
        return setStatus(QStringLiteral("Kein Tritt: Stufe bleibt"));
    const auto mayChange = [&](int direction) {
        const qint64 needed = m_direction == -direction ? turnTime : interval;
        // A few strong or weak seconds near the edge of the window are no reason
        const Values longer = mean(now, qMax(needed, steadyTime), 0, level);
        const double distance = direction * (target() - longer.power);
        return now - m_changedAt >= needed && longer.count >= 7 && distance > tolerance();
    };
    if (values.power > target() + tolerance()) {
        const bool far = values.power > target() + 2 * tolerance() && now - m_changedAt >= interval;
        if (level > 1 && (far || mayChange(-1)))
            lower(level, 1, values, QStringLiteral("Stufe %1 auf %2: %3 W über dem Ziel %4 W"));
        return setStatus(level > 1 ? QStringLiteral("Zu viel Watt") : QStringLiteral("Zu viel Watt, niedrigste Stufe erreicht"));
    }
    if (values.power >= target() - tolerance())
        return setStatus(QStringLiteral("Watt im Ziel"));

    // Too low: in doubt it stays
    if (!steady(now))
        return setStatus(QStringLiteral("Kein gleichmäßiger Tritt: erhöht nicht"));
    if (level >= qMin(maximumLevel(), m_control->highest()))
        return setStatus(QStringLiteral("Höchststufe erreicht"));
    if (m_tooMuchLevel > 0 && level + 1 >= m_tooMuchLevel && now - m_tooMuchAt < tooMuchTime &&
        m_tooMuchPower * mean(now, turnTime, 0, level).cadence / m_tooMuchCadence > target())
        return setStatus(QStringLiteral("Die nächste Stufe wäre zu viel"));
    setStatus(QStringLiteral("Noch zu wenig Watt"));
    // Only with a value of now
    if (mayChange(1) && m_valuesAt == now && m_control->request(ResistanceControl::Power, level + 1)) {
        m_changedAt = now;
        m_direction = 1;
        note(QStringLiteral("Stufe %1 auf %2: %3 W unter dem Ziel %4 W")
                 .arg(level).arg(level + 1).arg(qRound(values.power)).arg(target()),
             level, level + 1, values);
    }
}

bool PowerControl::relieve(qint64 now, int level) {
    // Only values of the present level: the one before a change says nothing about its effect
    const Values latest = mean(now, 1000, 0, level), before = mean(now, 2000, 1000, level);
    if (latest.count == 0 || before.count == 0)
        return false;
    // Until the power fits: by then the higher cadence is no longer new
    if (!qIsFinite(m_spurtFrom))
        m_spurtFrom = mean(now, spurtFrom, spurtTo).cadence;
    const Values values{(latest.power + before.power) / 2, (latest.cadence + before.cadence) / 2, 2};
    if (!(values.cadence >= m_spurtFrom + spurt && qMin(latest.cadence, before.cadence) >= m_spurtFrom + spurtEach) ||
        values.power <= target() + tolerance()) {
        m_spurtFrom = qQNaN();
        return false;
    }
    if (level == 1)
        return false;
    // The power falls less than the level, so this is rather too few levels than too many
    const int fitting = qRound(level * target() / values.power);
    lower(level, qBound(1, level - fitting, qMin(largestRelief, level - 1)), values,
          QStringLiteral("Schneller Tritt, Stufe %1 auf %2: %3 W über dem Ziel %4 W"));
    setStatus(QStringLiteral("Entlastet schnell"));
    return true;
}

void PowerControl::lower(int level, int levels, const Values &values, const QString &what) {
    if (!m_control->request(ResistanceControl::Power, level - levels))
        return;
    m_changedAt = m_tooMuchAt = m_now;
    m_direction = -1;
    m_tooMuchLevel = level;
    m_tooMuchPower = values.power;
    m_tooMuchCadence = values.cadence;
    note(what.arg(level).arg(level - levels).arg(qRound(values.power)).arg(target()), level, level - levels, values);
}
