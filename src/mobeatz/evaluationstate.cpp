#include "evaluationstate.h"

#include "devices/bluetoothdevice.h"
#include "livestate.h"
#include "qzsettings.h"

#include <QBluetoothAddress>
#include <QLocale>
#include <QSettings>

namespace {

// Name of every mode, in the order of the page
const QVector<QPair<Evaluation::Mode, QString>> modeNames{
    {Evaluation::Automatic, QStringLiteral("Automatik")},
    {Evaluation::CadenceHalved, QStringLiteral("UPM halbiert")},
    {Evaluation::PowerHalved, QStringLiteral("Watt halbiert")},
    {Evaluation::BothHalved, QStringLiteral("Beides halbiert")},
    {Evaluation::RawValues, QStringLiteral("Rohwerte")},
};

QString number(double value) {
    if (qIsNaN(value))
        return QStringLiteral("–");
    QLocale german(QLocale::German);
    german.setNumberOptions(QLocale::OmitGroupSeparator);
    return german.toString(value, 'g', 6);
}

QString driverText(const bluetoothdevice &device, BLUETOOTH_TYPE type) {
    const QString name = QString::fromLatin1(device.metaObject()->className());
    if (device.property(LiveState::simulatedProperty).toBool())
        return QStringLiteral("Simulator (%1)").arg(name);
    switch (type) {
    case TREADMILL:
        return QStringLiteral("Laufband (%1)").arg(name);
    case ELLIPTICAL:
        return QStringLiteral("Crosstrainer (%1)").arg(name);
    case BIKE:
        return QStringLiteral("Fahrrad (%1)").arg(name);
    case ROWING:
        return QStringLiteral("Rudergerät (%1)").arg(name);
    default:
        return name;
    }
}

QVariantMap valueEntry(const QString &metric, const Evaluation::Value &value, const QString &calculated, bool halved) {
    QString source;
    switch (value.source) {
    case Evaluation::NoValue:
        source = QStringLiteral("nichts empfangen");
        break;
    case Evaluation::Sent:
        source = QStringLiteral("vom Trainer");
        break;
    case Evaluation::Calculated:
        source = calculated;
        break;
    case Evaluation::Sensor:
        source = QStringLiteral("vom Sensor");
        halved = false;
        break;
    }
    if (halved && value.source != Evaluation::NoValue)
        source += QStringLiteral(", halbiert");
    return {{QStringLiteral("metric"), metric},
            {QStringLiteral("raw"), number(value.raw)},
            {QStringLiteral("source"), source}};
}

QStringList activeGains() {
    const QSettings settings;
    QStringList gains;
    const auto factor = [&](const char *name, const QString &key, double defaultValue) {
        const double value = settings.value(key, defaultValue).toDouble();
        if (!qFuzzyCompare(value, 1))
            gains << QStringLiteral("%1 × %2").arg(QString::fromUtf8(name), number(value));
    };
    const auto offset = [&](const char *name, const QString &key, double defaultValue) {
        const double value = settings.value(key, defaultValue).toDouble();
        if (value != 0)
            gains << QStringLiteral("%1 %2 %3").arg(QString::fromUtf8(name), value > 0 ? "+" : "−", number(qAbs(value)));
    };
    factor("Watt", QZSettings::watt_gain, QZSettings::default_watt_gain);
    offset("Watt", QZSettings::watt_offset, QZSettings::default_watt_offset);
    factor("UPM", QZSettings::cadence_gain, QZSettings::default_cadence_gain);
    offset("UPM", QZSettings::cadence_offset, QZSettings::default_cadence_offset);
    factor("Tempo", QZSettings::speed_gain, QZSettings::default_speed_gain);
    offset("Tempo", QZSettings::speed_offset, QZSettings::default_speed_offset);
    const double cap = settings.value(QZSettings::watt_max, QZSettings::default_watt_max).toDouble();
    if (cap > 0 && cap < QZSettings::default_watt_max)
        gains << QStringLiteral("höchstens %1 Watt").arg(number(cap));
    return gains;
}

} // namespace

QString EvaluationState::name(Evaluation::Mode mode) {
    for (const auto &entry : modeNames)
        if (entry.first == mode)
            return entry.second;
    return QString();
}

bool EvaluationState::State::operator==(const State &other) const {
    return enabled == other.enabled && mode == other.mode && remembered == other.remembered &&
           driver == other.driver && values == other.values && gains == other.gains;
}

QVariantList EvaluationState::modes() const {
    QVariantList list;
    for (const auto &mode : modeNames)
        list << QVariantMap{{QStringLiteral("id"), Evaluation::id(mode.first)}, {QStringLiteral("name"), mode.second}};
    return list;
}

void EvaluationState::setMode(const QString &id) {
    if (!m_device || !m_device->evaluation.enabled())
        return;
    m_device->evaluation.setMode(Evaluation::fromId(id));
    update(m_device);
}

void EvaluationState::update(bluetoothdevice *device) {
    m_device = device;
    State state;
    if (device) {
        const Evaluation &evaluation = device->evaluation;
        state.enabled = evaluation.enabled();
        state.mode = Evaluation::id(evaluation.mode());
        state.remembered = !device->bluetoothDevice.address().isNull();
        const BLUETOOTH_TYPE type = device->deviceType();
        state.driver = driverText(*device, type);
        state.values = {
            valueEntry(QStringLiteral("power"), evaluation.power(),
                       QStringLiteral("berechnet aus Gewicht und Tempo"), evaluation.halvesPower()),
            valueEntry(QStringLiteral("cadence"), evaluation.cadence(),
                       type == TREADMILL ? QStringLiteral("berechnet aus dem Tempo")
                                         : QStringLiteral("berechnet aus dem Schrittzähler"),
                       evaluation.halvesCadence()),
            valueEntry(QStringLiteral("resistance"), evaluation.resistance(),
                       QStringLiteral("geschätzt aus Watt und UPM"), false)};
        if (!evaluation.rawValues())
            state.gains = activeGains();
    }
    if (state == m_state)
        return;
    m_state = state;
    emit changed();
}
