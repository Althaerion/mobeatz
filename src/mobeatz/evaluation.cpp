#include "evaluation.h"

#include "devices/bluetoothdevice.h"
#include "trainerdriver.h"

#include <QBluetoothAddress>
#include <QSettings>
#include <QTime>

namespace {
// In the order of Mode
const QStringList ids{QStringLiteral("automatik"), QStringLiteral("upm-halbiert"), QStringLiteral("watt-halbiert"),
                      QStringLiteral("beides-halbiert"), QStringLiteral("rohwerte")};
} // namespace

QString Evaluation::id(Mode mode) { return ids.at(mode); }

Evaluation::Mode Evaluation::fromId(const QString &id) { return Mode(qMax(0, ids.indexOf(id))); }

QString Evaluation::settingsFolder(const QBluetoothAddress &trainer) {
    return QStringLiteral("mobeatz/evaluation_mode/") + trainer.toString();
}

QString Evaluation::settingsKey() const {
    // The chosen driver treats every trainer like a Matrix, the same driver by the name treats some in another way
    const bool chosen = m_device->property(TrainerDriver::chosenProperty).toBool();
    return settingsFolder(m_device->bluetoothDevice.address()) + QLatin1Char('/') +
           QString::fromLatin1(m_device->metaObject()->className()) + (chosen ? QStringLiteral("-ftms") : QString());
}

void Evaluation::enable() {
    m_enabled = true;
    const QBluetoothAddress trainer = m_device->bluetoothDevice.address();
    if (!trainer.isNull())
        setMode(fromId(QSettings().value(settingsKey()).toString()));
}

void Evaluation::setMode(Mode mode) {
    if (mode == m_mode)
        return;
    m_mode = mode;
    m_device->rawRecorder.setMode(id(mode));
    m_device->m_watt.setRaw(rawValues());
    m_device->Speed.setRaw(rawValues());

    const int second = QTime(0, 0).secsTo(m_device->elapsedTime());
    if (m_changes.constLast().second == second)
        m_changes.removeLast();
    if (m_changes.isEmpty() || m_changes.constLast().mode != mode)
        m_changes.append({second, mode});

    const QBluetoothAddress trainer = m_device->bluetoothDevice.address();
    if (trainer.isNull()) // simulator, replay
        return;
    QSettings settings;
    if (mode == Automatic)
        settings.remove(settingsKey());
    else
        settings.setValue(settingsKey(), id(mode));
}

void Evaluation::carryOn(const QVector<Change> &before, int second) {
    m_changes = before;
    if (m_changes.constLast().mode != m_mode)
        m_changes.append({second, m_mode});
}

double Evaluation::sentPower(double raw, double decoded) {
    m_power = {raw, Sent};
    return rawValues() ? raw : halvesPower() ? decoded / 2 : decoded;
}

double Evaluation::calculatedPower(double watt) {
    m_power.source = Calculated;
    return halvesPower() ? watt / 2 : watt;
}

double Evaluation::sentCadence(double raw, double decoded) {
    m_cadence = {raw, Sent};
    return rawValues() ? raw : halvesCadence() ? decoded / 2 : decoded;
}

double Evaluation::calculatedCadence(double rpm) {
    m_cadence.source = Calculated;
    return halvesCadence() ? rpm / 2 : rpm;
}

// Never the raw one: it is also commanded
double Evaluation::sentResistance(double raw, double decoded) {
    m_resistance = {raw, Sent};
    return decoded;
}
