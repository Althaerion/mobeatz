#include "powercontrol.h"

#include "appfunctions.h"
#include "heartzones.h"
#include "livestate.h"
#include "standardtest.h"

#include <QSettings>

#include <numeric>

namespace {
const QString function = QStringLiteral("powerHold");
const QString pulseFunction = QStringLiteral("pulseControl"); // uses this one
const QString targetKey = QStringLiteral("mobeatz/power_target");
const QString maximumLevelKey = QStringLiteral("mobeatz/power_maximum_level");
const QString windowKey = QStringLiteral("mobeatz/power_window");
constexpr int firstTarget = 100; // W
constexpr int firstWindow = 5;   // %
constexpr int cautiousLevel = 8; // preset for the first try

// For the pulse the power may be this much too low: fewer changes of the level, and in doubt none up
constexpr double pulseLack = 12, pulseLackPercent = 10; // W, %

constexpr double lowestCadence = 20; // rpm, below nobody trains

// Raises only when the cadence stays: the last 3 seconds are like those 5 to 8 seconds ago
constexpr qint64 steadyTime = 8000; // ms
constexpr double steadyTrend = 3;   // rpm between the two
constexpr double steadyRange = 10;  // rpm from the lowest to the highest

// The cadence rises suddenly: the last two seconds against 4 to 10 seconds ago, and not only one of them. A person sways
// by 5 rpm without meaning it. Somebody who is too weak for the new cadence does not get much further, but has far too
// many watts
constexpr double spurt = 7, weakSpurt = 4; // rpm
constexpr double farTooMuch = 3;           // tolerances
constexpr qint64 spurtFrom = 10000, spurtTo = 4000; // ms

// While guiding: another pace is one that differs clearly, and that she has kept within a narrow range for some seconds
constexpr double otherPace = 8, settledRange = 10; // rpm
constexpr int settledCount = 6;                   // samples, one a second: a spurt of 5 s is not enough
constexpr qint64 longestChange = 15000;           // ms, by then her mean counts, however uneven she is
constexpr qint64 newPaceTime = 20000;             // ms, for so long a new pace needs no other wait

// A person never pedals quite evenly: back up after down, or down after up, only when it was wrong for longer
constexpr qint64 turnTime = 20000; // ms
// Back when it is only a little: with 20 seconds it often changed between two levels in the simulation
constexpr qint64 calmTurnTime = 40000; // ms

constexpr qint64 storeTime = 60000; // ms, what the model has learned is stored that often
constexpr double sway = 4; // rpm, a person strays so much for some seconds without meaning it
constexpr double largestDrift = 0.2; // the trainer gives so much more or less than the model says: it is wrong today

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

int PowerControl::window() const {
    return qBound(int(smallestWindow), QSettings().value(windowKey, firstWindow).toInt(), int(largestWindow));
}

void PowerControl::setWindow(int percent) {
    QSettings().setValue(windowKey, qBound(int(smallestWindow), percent, int(largestWindow)));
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
    const bool guides = m_control->guides();
    if (!guides && !m_control->controllable())
        return m_control->refusal();
    const int level = m_control->expected();
    if (level == 0 || m_control->reported() == 0)
        return QStringLiteral("Der Trainer meldet keine Stufe.");
    if (!guides && level > maximumLevel())
        return QStringLiteral("Der Trainer steht auf Stufe %1, das ist über der Höchststufe.").arg(level);
    if (!measures())
        return QStringLiteral("Der Trainer meldet keine Watt.");
    return QString();
}

bool PowerControl::measures() const {
    // Watts calculated from the speed say nothing about the level
    return m_device && m_valuesAt >= 0 && m_now - m_valuesAt < silentTime &&
           !(m_device->evaluation.enabled() && m_device->evaluation.power().source == Evaluation::Calculated);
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
    beginToHold();
    m_status = QStringLiteral("Beobachtet die Watt");
    note(QStringLiteral("Eingeschaltet bei Stufe %1, Ziel %2 W").arg(level).arg(target()), level, level, {});
    return true;
}

void PowerControl::beginToHold() {
    m_changedAt = m_now;
    m_direction = 0;
    m_spurtFrom = qQNaN();
    m_tooMuchLevel = 0;
    m_stood = m_control->level();
    m_wanted = m_wantedStep = 0;
    m_stopped = false;
    m_pace = cadence();
    m_leftAt = m_evenSince = m_now;
    m_spurtAt = -1;
    m_changing = m_urgent = m_relieves = false;
    m_newPace = 0;
}

void PowerControl::stop() {
    if (m_state != Off)
        end(Off, QStringLiteral("Von dir gestoppt"));
}

void PowerControl::trainingStarted() {
    if (m_state == Active)
        end(Off, QStringLiteral("Beendet: neues Training"));
    m_state = Off;
    m_model.store();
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
    m_learns = offered || AppFunctions::isOn(pulseFunction);
    const bool other = device != m_device;
    if (other) {
        m_device = device;
        m_sequence = 0;
    }
    if (other || !live.connected()) {
        m_valuesAt = -1;
        m_samples.clear();
    } else if (passed >= silentTime) { // nobody knows what happened meanwhile
        m_samples.clear();
        m_changedAt = now;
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
    } else if (m_state == Paused && (!offered || m_testing)) {
        m_state = Off;
        emit changed();
    }

    readValues(now);
    if (m_control && m_control->guiding())
        watchPace(now);
    if (now - m_storedAt >= storeTime) {
        m_storedAt = now;
        m_model.store();
    }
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
    if (m_learns && !(m_device->evaluation.enabled() && m_device->evaluation.power().source == Evaluation::Calculated)) {
        m_model.load(PowerModel::keyFor(*m_device));
        m_model.measured(now, sample.level, sample.cadence, sample.power);
    }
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

void PowerControl::watchPace(qint64 now) {
    if (now - m_newPaceAt >= newPaceTime)
        m_newPace = 0;
    const int count = qMin(settledCount, m_samples.size());
    if (count == 0 || !(m_samples.constLast().cadence >= lowestCadence)) { // nobody pedals
        m_changing = false;
        m_leftAt = now;
        return;
    }
    double lowest = qInf(), highest = 0, sum = 0;
    for (int i = m_samples.size() - count; i < m_samples.size(); i++) {
        const double cadence = m_samples.at(i).cadence;
        lowest = qMin(lowest, cadence);
        highest = qMax(highest, cadence);
        sum += cadence;
    }
    const double mean = sum / count;
    if (!qIsFinite(m_pace))
        m_pace = mean;
    const qint64 since = m_samples.at(m_samples.size() - count).time;
    if (lowest > m_pace - otherPace && highest < m_pace + otherPace) {
        if (m_changing) {
            m_evenSince = since;
            m_spurtAt = now;
        }
        m_changing = false;
        m_leftAt = now;
        if (now - m_evenSince >= interval) // a slow drift is no other pace
            m_pace = this->mean(now, qMin(turnTime, now - m_evenSince), 0).cadence;
        return;
    }
    const bool other = qAbs(mean - m_pace) >= otherPace;
    m_changing = !(other && count == settledCount && highest - lowest <= settledRange) && now - m_leftAt < longestChange;
    if (m_changing || !other)
        return;
    m_newPace = mean > m_pace ? 1 : -1;
    m_newPaceAt = m_leftAt = now;
    m_evenSince = since;
    m_relieves = m_newPace > 0;
    m_pace = mean;
}

PowerControl::Pace PowerControl::pace() const {
    if (!m_control || !m_control->guiding())
        return Even;
    return waitsForPace() ? Changing : m_wanted > 0 && m_wantedForPace ? New : Even;
}

void PowerControl::regulate(qint64 now) {
    // Reasons to pause
    if (m_control->state() == ResistanceControl::Intervened)
        return end(Paused, QStringLiteral("Pausiert: Stufe %1 von Hand gewählt").arg(m_control->reported()));
    if (!m_running)
        return end(Paused, QStringLiteral("Pausiert: Training angehalten"));
    if (now - m_valuesAt >= lostTime)
        return end(Paused, QStringLiteral("Pausiert: Der Trainer meldet keine Watt"));
    const bool guiding = m_control->guiding();
    if (!guiding && m_control->state() == ResistanceControl::NoAnswer && now - m_changedAt >= answerTime)
        return end(Paused, QStringLiteral("Pausiert: Der Trainer bestätigt die Stufe nicht"));
    const int level = m_control->level();
    if (!guiding && level > maximumLevel())
        return end(Paused, QStringLiteral("Pausiert: Stufe %1 liegt über der Höchststufe %2").arg(level).arg(maximumLevel()));

    m_task = {ResistanceControl::Power, double(target()), tolerance(), tolerance(), qInf(), maximumLevel(), largestChange, true, true, false, 0};
    m_answer = {};
    m_urgent = m_device->currentHeart().value() >= HeartZones::current().maximum();
    followed(level);
    const QString status = adjust(now, level);
    setStatus(limit(level) ? QStringLiteral("Stufe %1 liegt über der Höchststufe %2").arg(level).arg(maximumLevel()) : status);
}

void PowerControl::followed(int level) {
    if (!m_control->guiding())
        return;
    if (level == m_stood) {
        if (m_control->wanted() == level)
            m_wanted = 0;
        return;
    }
    const int before = m_stood, direction = level > before ? 1 : -1;
    const Values values = mean(m_now, turnTime, 0, before);
    const bool told = m_wanted > 0 && (m_wanted > before) == (direction > 0);
    m_answer = {before, level, values.power, expected(before, level, values), told ? m_wantedStep : direction, !told};
    remember(before, level, values);
    m_stood = level;
    m_stopped = told;
    if (m_control->wanted() == level) // arrived, or it thinks again
        m_wanted = 0;
}

bool PowerControl::limit(int level) {
    if (!m_control->guiding() || level <= m_task.maximumLevel)
        return false;
    if (m_control->wanted() >= level)
        want(m_task.maximumLevel);
    return true;
}

bool PowerControl::want(int next) {
    next = qMin(next, m_task.maximumLevel);
    const int level = m_control->reported(), wanted = m_control->wanted();
    if (next == wanted)
        return false;
    // The person is still busy with it: a level more or less is told when she is there. A lower one counts for the pulse,
    // and when she has stopped before the one she was told
    const bool lower = next < wanted && ((m_task.owner == ResistanceControl::HeartRate &&
                                          (m_task.step < 0 || m_control->state() == ResistanceControl::Following)) ||
                                         (m_stopped && next < level));
    if (!lower && wanted != level && next != level && (next > level) == (wanted > level) && qAbs(next - wanted) <= 1 &&
        wanted <= m_task.maximumLevel)
        return false;
    m_wanted = next == level ? 0 : next;
    m_wantedStep = m_task.step;
    m_wantedCadence = mean(m_now, meanTime, 0).cadence;
    m_wantedForPace = m_newPace != 0;
    m_stopped = false;
    return m_control->request(m_task.owner, next);
}

void PowerControl::withdraw(int direction) {
    const int level = m_control->level(), wanted = m_control->wanted();
    if (m_control->guiding() && wanted != level && (direction == 0 || (wanted > level) == (direction > 0)))
        want(level);
}

QString PowerControl::adjust(qint64 now, int level) {
    if (now - m_valuesAt >= silentTime) {
        withdraw(1);
        return QStringLiteral("Keine Watt: Stufe bleibt");
    }
    if (m_control->guiding() && waitsForPace())
        return QStringLiteral("Wartet, bis dein Tritt gleichmäßig ist");
    if (m_control->guiding() && m_control->state() != ResistanceControl::Following)
        return relieve(now, m_control->reported()) ? QStringLiteral("Entlastet schnell")
                                                   : QStringLiteral("Wartet, bis die Stufe steht");
    // Also when the person has just pressed a button there: ResistanceControl needs a moment to be sure
    if (m_control->state() != ResistanceControl::Following || m_control->reported() != level)
        return QStringLiteral("Wartet auf den Trainer");

    if (relieve(now, level))
        return QStringLiteral("Entlastet schnell");
    const Values values = mean(now, meanTime, 0, level);
    if (values.count < 4)
        return QStringLiteral("Beobachtet die Watt");
    if (!(values.cadence >= lowestCadence)) {
        withdraw();
        return QStringLiteral("Kein Tritt: Stufe bleibt");
    }
    // While guiding a spurt says nothing about the level
    const qint64 same = now - (m_control->guiding() ? qMax(m_changedAt, m_evenSince) : m_changedAt);
    const auto mayChange = [&](int direction) {
        if (m_newPace != 0) // these watts are the first ones at this pace
            return true;
        if (afterSpurt())
            return false;
        // A few strong or weak seconds near the edge of the window are no reason
        const double tolerance = direction > 0 ? m_task.tolerableLack : m_task.tolerance;
        const auto off = [&](qint64 time, double tolerances) {
            const Values longer = mean(now, qMax(time, steadyTime), 0, level);
            return same >= time && longer.count >= 7 &&
                   direction * (m_task.target - longer.power) > tolerances * tolerance;
        };
        return m_direction == -direction ? off(turnTime, 2) || off(calmTurnTime, 1) : off(interval, 1);
    };
    // For the model: the cadence that the person means. The mean over turnTime, unless it has changed since
    const double newer = mean(now, turnTime / 2, 0).cadence, older = mean(now, turnTime, turnTime / 2).cadence;
    const double cadence = qAbs(newer - older) <= sway && qAbs(values.cadence - newer) <= sway ? (newer + older) / 2 : values.cadence;
    if (values.power > m_task.target + m_task.tolerance) {
        withdraw(1);
        const bool far = values.power > m_task.target + 2 * m_task.tolerance && same >= interval;
        // While the cadence still changes nobody knows the level for it
        const int direct = m_task.direct && settled(now) ? level - 1 : 0;
        const int fitting = this->fitting(level, values, cadence, -1, largestChange, direct);
        if (fitting == level) {
            withdraw();
            m_newPace = 0;
            return QStringLiteral("Zu viel Watt, die nächste Stufe läge weiter weg");
        }
        if (level > 1 && (far || mayChange(-1)))
            change(level, fitting > 0 ? fitting : m_task.guesses ? guessed(level, values, -1, level - 1) : level - 1, values,
                   QStringLiteral("Stufe %1 auf %2: %3 W über dem Ziel %4 W"));
        return level > 1 ? QStringLiteral("Zu viel Watt") : QStringLiteral("Zu viel Watt, niedrigste Stufe erreicht");
    }
    if (values.power >= m_task.target - m_task.tolerableLack) {
        withdraw();
        m_newPace = 0;
        return QStringLiteral("Watt im Ziel");
    }

    // Too low: in doubt it stays
    withdraw(-1);
    if (!settled(now))
        return QStringLiteral("Kein gleichmäßiger Tritt: erhöht nicht");
    const int highest = qMin(m_task.maximumLevel, m_control->highest());
    if (level >= highest)
        return QStringLiteral("Höchststufe erreicht");
    const int fitting = this->fitting(level, values, cadence, 1, qMin(m_task.largestRaise, highest - level),
                                      m_task.direct ? highest - level : 0);
    if (fitting == level) {
        withdraw();
        m_newPace = 0;
        return QStringLiteral("Zu wenig Watt, die nächste Stufe läge weiter weg");
    }
    // Without the model it only remembers what was too much
    if (fitting == 0 && m_tooMuchLevel > 0 && level + 1 >= m_tooMuchLevel && now - m_tooMuchAt < tooMuchTime &&
        m_tooMuchPower * mean(now, turnTime, 0, level).cadence / m_tooMuchCadence > m_task.target) {
        withdraw();
        return QStringLiteral("Die nächste Stufe wäre zu viel");
    }
    const int next = fitting > 0 ? fitting : m_task.guesses ? guessed(level, values, 1, highest - level) : level + 1;
    if (expected(level, next, values) >= m_task.tooMuch) {
        withdraw();
        return QStringLiteral("Die nächste Stufe wäre zu viel");
    }
    if (!m_task.mayRaise)
        withdraw();
    // Only with a value of now
    if (m_task.mayRaise && mayChange(1) && m_valuesAt == now)
        change(level, next, values, QStringLiteral("Stufe %1 auf %2: %3 W unter dem Ziel %4 W"));
    return QStringLiteral("Noch zu wenig Watt");
}

PowerControl::Answer PowerControl::hold(const Order &order) {
    const int level = m_control->level();
    m_answer = {level, level, qQNaN(), qQNaN()};
    const Values values = mean(m_now, meanTime, 0, level);
    m_task = {ResistanceControl::HeartRate, order.power, qMax(8.0, order.power * firstWindow / 100),
              qMax(pulseLack, order.power * pulseLackPercent / 100), order.tooMuch, order.maximumLevel, largestChange, order.mayRaise, true, true, 0};
    m_urgent = order.urgent;
    followed(level);
    // PulseControl did not know yet that she has set it, or nobody knows what fits yet
    if (m_answer.after != m_answer.before || (m_control->guiding() && waitsForPace())) {
        limit(level);
        return m_answer;
    }
    const bool ready = m_control->state() == ResistanceControl::Following && m_control->reported() == level;
    m_task.step = order.step;
    const int highest = qMin(order.maximumLevel, m_control->highest());
    if (m_control->guiding() && ready) { // what the person was told lasts until she has done it
        // What was meant for a slow song is too much for the next one. When she pedals evenly it thinks again
        if (m_control->wanted() > level && mean(m_now, 2000, 0).cadence > m_wantedCadence + spurt)
            withdraw(1);
        const int way = m_control->wanted() - level;
        const bool told = way != 0;
        m_task.step = 0;
        if (qIsFinite(order.power) && (order.step >= 0 || m_relieves)) {
            if (order.step < 0) // faster, and the pulse is too high as well: what needs less
                m_task.target = qMin(order.power, qIsFinite(order.stepPower) ? order.stepPower : order.power);
            if (relieve(m_now, level))
                return m_answer;
            m_task.target = order.power;
        }
        if (way * m_wantedStep > 0 && m_wantedStep == order.still) { // or another one, when her cadence has changed
            const int direction = m_wantedStep;
            if (qIsFinite(order.stepPower) && values.count >= 4 && settled(m_now) && (direction < 0 ? level > 1 : level < highest)) {
                m_task.step = direction;
                want(stepTo(level, values, direction, order.stepPower, highest));
                m_newPace = 0;
            }
            return m_answer;
        }
        // Else it is for the power, as long as that needs it. A pulse that is too high does not wait for that
        if (!told || m_wantedStep != 0 || order.step < 0)
            m_task.step = order.step;
    }
    if (m_task.step < 0 && ready && level > 1) { // the pulse is too high, that needs no watts
        change(level, stepTo(level, values, -1, order.stepPower, highest), values, {});
    } else if (m_task.step > 0 && ready && order.mayRaise && measures() && settled(m_now) && values.count >= 4 &&
               level < highest && expected(level, level + 1, values) < order.tooMuch) {
        change(level, stepTo(level, values, 1, order.stepPower, highest), values, {});
    } else if (qIsFinite(order.power)) {
        m_task.step = 0;
        adjust(m_now, level);
    } else {
        withdraw();
    }
    limit(level);
    return m_answer;
}

int PowerControl::stepTo(int level, const Values &values, int direction, double power, int highest) {
    if (!qIsFinite(power) || values.count < 4)
        return level + direction;
    const Task task = m_task;
    m_task.target = power;
    m_task.tolerance = m_task.tolerableLack = 1; // the nearest level
    const int most = direction > 0 ? highest - level : level - 1;
    const int fitting = this->fitting(level, values, values.cadence, direction, qMin(int(largestChange), most),
                                      direction > 0 || settled(m_now) ? most : 0);
    int next = fitting > 0 ? fitting : guessed(level, values, direction, most);
    m_task = task;
    while (next > level + 1 && expected(level, next, values) >= m_task.tooMuch)
        next--;
    return next == level ? level + direction : next;
}

int PowerControl::guessed(int level, const Values &values, int direction, int most) const {
    int next = level + direction;
    while (qAbs(next - level) < qMin(int(largestGuess), most) &&
           direction * (m_task.target - expected(level, next + direction, values)) >= 0)
        next += direction;
    return next;
}

double PowerControl::expected(int level, int next, const Values &values) const {
    const PowerModel::Prediction here = m_model.at(level, values.cadence), there = m_model.at(next, values.cadence);
    if (here.sure() && there.sure())
        return values.power * there.power / here.power;
    return values.power * (next + 5) / (level + 5); // about so on the trainer of the recordings
}

bool PowerControl::relieve(qint64 now, int level) {
    const bool newPace = m_relieves; // only while guiding, then it need not have come suddenly
    if (m_control->guiding() && !newPace && !m_urgent)
        return false;
    // Only values of the present level: the one before a change says nothing about its effect
    const Values latest = mean(now, 1000, 0, level), before = mean(now, 2000, 1000, level);
    if (latest.count == 0 || before.count == 0)
        return false;
    // Until the power fits: by then the higher cadence is no longer new
    if (!qIsFinite(m_spurtFrom))
        m_spurtFrom = mean(now, spurtFrom, spurtTo).cadence;
    const Values values = newPace ? mean(now, 3000, 0, level)
                                  : Values{(latest.power + before.power) / 2, (latest.cadence + before.cadence) / 2, 2};
    const double over = (values.power - m_task.target) / m_task.tolerance, rise = values.cadence - m_spurtFrom;
    const double needed = over >= farTooMuch ? weakSpurt : spurt;
    if (over <= 1 || !(newPace || (rise >= needed && qMin(latest.cadence, before.cadence) - m_spurtFrom >= needed / 2))) {
        m_spurtFrom = qQNaN();
        m_relieves = false;
        return false;
    }
    if (level == 1)
        return false;
    // For the cadence of now: it may still rise. When the model does not know that, or no level so low, a guess. The power
    // falls less than the level, so that is rather too few levels than too many
    const double cadence = newPace ? values.cadence : latest.cadence;
    const int fitting = this->fitting(level, values, cadence, -1, largestRelief, newPace ? level - 1 : 0);
    int levels = fitting > 0 ? level - fitting : 0;
    if (levels < largestRelief && (fitting == 0 || !m_model.at(fitting - 1, cadence).sure()))
        levels = qMax(levels, qMin(int(m_task.guesses ? largestRelief : largestGuess), level - qRound(level * m_task.target / values.power)));
    if (newPace && levels < 1) { // the next level lies farther away
        m_relieves = false;
        return false;
    }
    change(level, level - qBound(1, levels, level - 1), values,
           QStringLiteral("Schneller Tritt, Stufe %1 auf %2: %3 W über dem Ziel %4 W"));
    return true;
}

int PowerControl::fitting(int level, const Values &values, double cadence, int direction, int most, int direct) const {
    const PowerModel::Prediction here = m_model.at(level, values.cadence);
    if (!here.sure())
        return 0;
    // What the trainer gives now counts more than what the model says about it
    const double share = values.power / here.power;
    if (qAbs(share - 1) > largestDrift)
        return 0;
    const auto distanceOf = [&](int steps) { // from the target in W, infinite when the model is not sure
        const PowerModel::Prediction one = m_model.at(level + steps * direction, cadence);
        return one.sure() ? qAbs(one.power * share - m_task.target) : qInf();
    };
    const bool knowsNext = qIsFinite(distanceOf(1));
    double distance = qAbs(m_model.at(level, cadence).power * share - m_task.target);
    const double tolerance = direction > 0 ? m_task.tolerableLack : m_task.tolerance;
    if (distance <= tolerance)
        return knowsNext ? level : 0;
    distance -= tolerance / 4; // not for a watt or two
    int near = 0, best = 0; // steps: without a gap in what the model knows and at most so many, and of all
    bool gap = false;
    for (int i = 1; i <= qMax(most, direct); i++) {
        const double one = distanceOf(i);
        gap = gap || !qIsFinite(one);
        if (one >= distance)
            continue;
        distance = one;
        best = i;
        if (!gap && i <= most)
            near = i;
    }
    // The nearest of all: it fits, or it is the last one allowed, or the model knows that the next one is farther off
    if (best > 0 && best <= direct && (distance <= tolerance || best == direct || qIsFinite(distanceOf(best + 1))))
        return level + best * direction;
    return knowsNext ? level + near * direction : 0;
}

bool PowerControl::change(int level, int next, const Values &values, const QString &what) {
    if (m_control->guiding()) {
        const bool isNew = want(next);
        m_newPace = 0;
        if (!isNew)
            return false;
    } else {
        if (!m_control->request(m_task.owner, next))
            return false;
        remember(level, next, values);
        m_answer = {level, next, values.power, expected(level, next, values)};
    }
    if (m_task.owner == ResistanceControl::Power)
        note(what.arg(level).arg(next).arg(qRound(values.power)).arg(target()), level, next, values);
    return true;
}

void PowerControl::remember(int level, int next, const Values &values) {
    m_changedAt = m_now;
    m_direction = next > level ? 1 : -1;
    if (next < level) {
        m_tooMuchAt = m_now;
        m_tooMuchLevel = qIsFinite(values.power) ? level : 0;
        m_tooMuchPower = values.power;
        m_tooMuchCadence = values.cadence;
    }
}

PowerModel::Prediction PowerControl::powerOf(int level) const {
    constexpr int enough = 4;           // samples
    constexpr double largestError = 0.2;
    if (m_samples.isEmpty())
        return {};
    const int here = m_samples.constLast().level;
    const Values values = mean(m_now, meanTime, 0, here);
    PowerModel::Prediction there = m_model.at(level, cadence());
    if (level == here && values.count >= enough)
        return {values.power, 0};
    if (!(there.error <= largestError))
        return {};
    const PowerModel::Prediction model = m_model.at(here, values.cadence);
    if (values.count >= enough && model.sure()) // what the trainer gives now counts more
        there.power *= values.power / model.power;
    return there;
}
