#include "livemetric.h"

#include "devices/elliptical.h"
#include "livestate.h"
#include "pulsesource.h"
#include "traininghandover.h"

#include <QDateTime>
#include <QLocale>
#include <QTime>

namespace {

constexpr int duration = LiveMetricDefinition::duration;

// Helpers of the list below. metric::updateSequence() is 0 while the driver has never set the value.

/** A value that is only true while the trainer sends. */
double now(bluetoothdevice &device, metric value) {
    return !TrainingHandover::valuesMissing(device) && value.updateSequence() > 0 ? value.value() : qQNaN();
}

/** A sum or a mean, stays true when the connection breaks. */
double total(metric value) { return value.updateSequence() > 0 ? value.value() : qQNaN(); }

double positive(double value) { return value > 0 ? value : qQNaN(); }

/** Of the seconds with pedaling. The drivers count every packet: what they have got of a resumed training, one value a
    second, would weigh less than what follows. */
double mean(const LiveState &live, const char *course, metric value) {
    return positive(live.resumed() ? live.history().trainedAverage(QLatin1String(course)) : value.average());
}

double seconds(const QTime &time) { return QTime(0, 0).msecsTo(time) / 1000; }

double power(bluetoothdevice &device) {
    // The drivers write 0 when the trainer sends no power. Nobody pedals with 0 W.
    const double value = now(device, device.wattsMetric());
    if (value == 0 && !device.isPaused() && device.currentCadence().value() > 0)
        return qQNaN();
    return qIsFinite(value) ? device.wattsMetricforUI() : value;
}

/** The target of the plan as a number, NaN without a plan. */
double planTarget(const LiveState &live) {
    const PlanSection *section = live.plan().section();
    return section ? section->value : qQNaN();
}

double inPlan(const LiveState &live, double value) { return live.plan().active() ? value : qQNaN(); }

/** With the sign, 0 has none. */
QString signedText(double value, int decimals) {
    const QLocale german(QLocale::German);
    const QString size = german.toString(qAbs(value), 'f', decimals);
    if (size == german.toString(0., 'f', decimals))
        return size;
    return (value > 0 ? QStringLiteral("+") : QStringLiteral("−")) + size;
}

QString deviationText(const LiveState &live, double value) {
    static const char *const units[] = {" bpm", " W", "", " UPM"}; // PlanSection::Kind
    const PlanSection *section = live.plan().section();
    return signedText(value, 0) + (section ? QLatin1String(units[section->kind]) : QLatin1String());
}

// Metrics of livemetric.cpp: an expression of live and device
#define READ(expression)                                                                                               \
    [](const LiveState &live, bluetoothdevice &device) -> double {                                                     \
        Q_UNUSED(live)                                                                                                 \
        Q_UNUSED(device)                                                                                               \
        return expression;                                                                                             \
    }
// The same for values that only an elliptical has, as trainer
#define ELLIPTICAL(expression)                                                                                         \
    [](const LiveState &, bluetoothdevice &device) -> double {                                                         \
        elliptical *trainer = dynamic_cast<elliptical *>(&device);                                                     \
        return trainer ? (expression) : qQNaN();                                                                       \
    }

} // namespace

// The list of metrics. Based on the tiles of QZ for an elliptical, without buttons.
// The first metric of a group names it at the end of its entry, the following ones belong to it.
const QVector<LiveMetricDefinition> &liveMetricDefinitions() {
    static const QVector<LiveMetricDefinition> definitions{
        {"power", "Leistung", "Watt", "W", 0, READ(power(device)), "Leistung"},
        {"averagePower", "Mittlere Leistung", "Ø Watt", "W", 0, READ(mean(live, "power", device.wattsMetric()))},
        {"maximumPower", "Höchste Leistung", "Max. Watt", "W", 0, READ(positive(device.wattsMetric().max()))},
        {"lapPower", "Mittlere Leistung der Runde", "Ø Watt Runde", "W", 0,
         READ(positive(device.wattsMetric().lapAverage()))},
        {"powerPerKg", "Leistung pro Kilogramm", "W pro kg", "W/kg", 1,
         READ(qIsFinite(power(device)) ? device.wattKg().value() : qQNaN())},
        {"work", "Arbeit", "kJ", "kJ", 0, READ(total(device.jouls()) / 1000)},

        {"heart", "Puls", "Puls", "bpm", 0, READ(currentPulse(device)), "Puls"},
        {"averageHeart", "Mittlerer Puls", "Ø Puls", "bpm", 0, READ(mean(live, "heart", device.currentHeart()))},
        {"maximumHeart", "Höchster Puls", "Max. Puls", "bpm", 0, READ(positive(device.currentHeart().max()))},
        {"heartZone", "Pulszone", "Pulszone", "", 0, READ(positive(live.zone()))},
        {"zoneTime1", "Zeit in Pulszone 1", "Zeit Z1", "", duration, READ(live.zoneSeconds(1))},
        {"zoneTime2", "Zeit in Pulszone 2", "Zeit Z2", "", duration, READ(live.zoneSeconds(2))},
        {"zoneTime3", "Zeit in Pulszone 3", "Zeit Z3", "", duration, READ(live.zoneSeconds(3))},
        {"zoneTime4", "Zeit in Pulszone 4", "Zeit Z4", "", duration, READ(live.zoneSeconds(4))},
        {"zoneTime5", "Zeit in Pulszone 5", "Zeit Z5", "", duration, READ(live.zoneSeconds(5))},
        {"heartVariability", "Herzratenvariabilität", "HRV", "ms", 0, READ(positive(device.currentHRV().value()))},
        {"efficiency", "Effizienz", "W pro Schlag", "W/bpm", 2,
         READ(qIsFinite(power(device)) && qIsFinite(currentPulse(device))
                  ? live.history().average(QStringLiteral("power"), 30) /
                        live.history().average(QStringLiteral("heart"), 30)
                  : qQNaN())},

        {"cadence", "Trittfrequenz", "UPM", "UPM", 0, READ(now(device, device.currentCadence())), "Tritt und Widerstand"},
        {"averageCadence", "Mittlere Trittfrequenz", "Ø UPM", "UPM", 0,
         READ(mean(live, "cadence", device.currentCadence()))},
        {"targetCadence", "Vorgegebene Trittfrequenz", "Ziel-UPM", "UPM", 0,
         ELLIPTICAL(positive(trainer->lastRequestedCadence().value()))},
        {"resistance", "Widerstand", "Stufe", "", 0, READ(now(device, device.currentResistance()))},
        {"targetResistance", "Vorgegebener Widerstand", "Zielstufe", "", 0,
         ELLIPTICAL(positive(trainer->lastRequestedResistance().value()))},
        {"pelotonResistance", "Peloton-Widerstand", "Peloton", "%", 0,
         ELLIPTICAL(positive(now(device, trainer->pelotonResistance())))},
        {"gear", "Gang", "Gang", "", 0, ELLIPTICAL(device.connected() ? trainer->gears() : qQNaN())},
        {"inclination", "Steigung", "% Steigung", "%", 1, READ(now(device, device.currentInclination()))},
        {"elevation", "Höhengewinn", "Höhenmeter", "m", 0,
         READ(device.currentInclination().updateSequence() > 0 ? device.elevationGain().value() : qQNaN())},

        {"musicBeat", "Musiktakt", "Takt", "bpm", 0, READ(live.musicBeat().bpm())},

        {"speed", "Tempo", "km/h", "km/h", 1, READ(now(device, device.currentSpeed())), "Tempo und Strecke"},
        {"averageSpeed", "Mittleres Tempo", "Ø km/h", "km/h", 1, READ(positive(device.currentSpeed().average()))},
        {"pace", "Zeit pro Kilometer", "min pro km", "min/km", duration,
         READ(3600 / positive(now(device, device.currentSpeed())))},
        {"distance", "Strecke", "km", "km", 2, READ(total(device.currentDistance()))},

        {"elapsed", "Trainingszeit", "Zeit", "", duration, READ(live.seconds()), "Zeit"},
        {"moving", "Zeit in Bewegung", "In Bewegung", "", duration, READ(seconds(device.movingTime()))},
        {"lapElapsed", "Zeit der Runde", "Runde", "", duration, READ(seconds(device.lapElapsedTime()))},

        {"calories", "Energie", "kcal", "kcal", 0, READ(total(device.calories())), "Energie"},
        {"weightLoss", "Fettverbrennung", "g Fett", "g", 0, READ(positive(device.weightLoss() * 1000))},
        {"mets", "Metabolische Einheiten", "METs", "MET", 1,
         READ(qIsFinite(power(device)) ? now(device, device.currentMETS()) : qQNaN())},

        {"coreTemperature", "Körpertemperatur", "Körper °C", "°C", 1,
         READ(positive(device.CoreBodyTemperature.value())), "Körper"},
        {"skinTemperature", "Hauttemperatur", "Haut °C", "°C", 1, READ(positive(device.SkinTemperature.value()))},
        {"heatStrain", "Hitzebelastung", "Hitze", "", 1, READ(positive(device.HeatStrainIndex.value()))},

        {"planTarget", "Ziel des Abschnitts", "Ziel", "", 0, READ(planTarget(live)), "Vorgabe",
         [](const LiveState &live, double) { return live.plan().target(); }},
        {"planRemaining", "Restzeit des Abschnitts", "Rest", "", duration, READ(inPlan(live, live.plan().remaining()))},
        {"planDeviation", "Abweichung vom Ziel", "Abweichung", "", 0, READ(live.plan().deviation(live)), nullptr,
         deviationText},
        {"planNext", "Nächstes Ziel", "Danach", "", 0, READ(inPlan(live, live.plan().index() + 1)), nullptr,
         [](const LiveState &live, double) { return live.plan().nextTarget(); }},
        {"planSection", "Aktueller Abschnitt", "Abschnitt", "", 0, READ(inPlan(live, live.plan().index() + 1)), nullptr,
         [](const LiveState &live, double value) {
             return QStringLiteral("%1/%2").arg(int(value)).arg(live.plan().count());
         }},
        {"planTotalRemaining", "Restzeit der Vorgabe", "Rest gesamt", "", duration,
         READ(inPlan(live, live.plan().totalRemaining()))},

        {"templateGap", "Abstand zur Vorlage", "W zur Vorlage", "W", 0,
         READ(qIsFinite(power(device)) ? live.templateTraining().powerGap(live) : qQNaN()), "Vorlage",
         [](const LiveState &, double value) { return signedText(value, 0); }},
        {"templateEfficiency", "Effizienz zur Vorlage", "% Effizienz", "%", 1,
         READ(qIsFinite(power(device)) && qIsFinite(currentPulse(device)) ? live.templateTraining().efficiencyGap(live)
                                                                   : qQNaN()),
         nullptr, [](const LiveState &, double value) { return signedText(value, 1); }},
    };
    return definitions;
}

LiveMetric::LiveMetric(const LiveMetricDefinition &definition, QObject *parent)
    : QObject(parent), m_definition(definition) {}

QString LiveMetric::format(const LiveState &live, double value) const {
    if (!qIsFinite(value))
        return QStringLiteral("–");
    if (m_definition.write)
        return m_definition.write(live, value);
    if (m_definition.decimals == LiveMetricDefinition::duration) {
        const int all = int(value);
        const QString seconds = QString::number(all % 60).rightJustified(2, '0');
        if (all < 3600)
            return QStringLiteral("%1:%2").arg(all / 60).arg(seconds);
        return QStringLiteral("%1:%2:%3")
            .arg(all / 3600)
            .arg(QString::number(all / 60 % 60).rightJustified(2, '0'), seconds);
    }
    QLocale german(QLocale::German);
    german.setNumberOptions(QLocale::OmitGroupSeparator);
    return german.toString(value, 'f', m_definition.decimals);
}

void LiveMetric::update(const LiveState &live, bluetoothdevice *device) {
    const double value = device ? m_definition.read(live, *device) : qQNaN();
    const QString text = format(live, value);
    if (text == m_text && (value == m_value || (!qIsFinite(value) && !available())))
        return;
    m_value = value;
    m_text = text;
    emit changed();
}
