#include "simulatedbike.h"

#include "livestate.h"
#include "qzsettings.h"

#include <QSettings>
#include <cmath>

const QString SimulatedBike::key = QStringLiteral("mobeatz/simulated_bike");

bool SimulatedBike::chosen() { return QSettings().value(key).toBool(); }

SimulatedBike::SimulatedBike() {
    m_watt.setType(metric::METRIC_WATT, deviceType());
    Speed.setType(metric::METRIC_SPEED);
    setProperty(LiveState::simulatedProperty, true);
    connect(&m_timer, &QTimer::timeout, this, &SimulatedBike::update);
    m_timer.start(200);
}

void SimulatedBike::update() {
    const double speedUp = qBound(0.0, QSettings().value(QStringLiteral("mobeatz/simulation_speed"), 1).toDouble(), 100.0);
    const QDateTime now = QDateTime::currentDateTime();
    advance(m_lastUpdate.msecsTo(now) / 1000.0 * speedUp);
    m_lastUpdate = now;
    if (!m_announced)
        emit connectedAndDiscovered();
    m_announced = true;
}

void SimulatedBike::advance(double seconds) {
    m_time += seconds;
    while (m_time >= 1) {
        m_time -= 1;
        simulateSecond();
    }
}

// Sets what a driver takes from the packets and what update_metrics() counts by the real clock
void SimulatedBike::simulateSecond() {
    m_simulation.advance(paused);

    const double weight = QSettings().value(QZSettings::weight, QZSettings::default_weight).toDouble();
    Resistance = m_simulation.level();
    Cadence = qRound(m_simulation.cadence());
    m_watt = qRound(m_simulation.power());
    Speed = 2.58 * std::sqrt(m_simulation.power()); // as an IC6 sends it
    Heart = qRound(m_simulation.heart());
    METS = calculateMETS();
    WattKg = m_watt.value() / weight;
    if (m_willAsk) {
        m_willAsk = false;
        m_asked = true;
        readIcg(fromBike, message(1, QByteArray()));
    }
    sendLiveValues();
    if (paused)
        return;

    elapsed += 1;
    moving += 1;
    Distance += Speed.value() / 3600.0;
    m_jouls += m_watt.value();
    KCal += metric::cyclingCaloriesPerMinute(m_watt.value(), weight) / 60;
    WeightLoss = metric::calculateWeightLoss(KCal.value());
}

// Only power and percent of the FTP, nobody reads the rest
void SimulatedBike::sendLiveValues() {
    const int watt = qRound(m_watt.value()), percent = qRound(watt * 100.0 / m_ftp);
    QByteArray data;
    for (const int byte : {watt >> 8, watt & 0xFF, percent >> 8, percent & 0xFF})
        data.append(char(byte));
    readIcg(fromBike, message(12, data));
}

void SimulatedBike::connectAgain() {
    m_willAsk = true;
    m_asked = false;
}

bool SimulatedBike::write(const QByteArray &message) {
    if (m_asked && !m_ignoresUserData)
        m_ftp = qMax(1, uchar(message.at(7)) << 8 | uchar(message.at(8)));
    m_asked = false;
    return true;
}

void SimulatedBike::clearStats() {
    bike::clearStats();
    m_simulation.restart();
}
