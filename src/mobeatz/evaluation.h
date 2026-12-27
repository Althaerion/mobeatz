#ifndef MOBEATZ_EVALUATION_H
#define MOBEATZ_EVALUATION_H

#include <QString>
#include <QVector>
#include <QtNumeric>

class QBluetoothAddress;
class bluetoothdevice;

/**
 * The evaluation mode of a trainer. Every bluetoothdevice has one: the driver hands it what it decoded and stores in
 * its metrics what comes back. So live state, training file and virtual devices all get the corrected values.
 * Values of external sensors are never corrected.
 *
 * bluetoothdevice.h includes this header, a change here rebuilds all drivers.
 */
class Evaluation {
  public:
    enum Mode {
        Automatic, // as QZ decides
        CadenceHalved,
        PowerHalved, // the sent power, even where the driver would replace it by a calculated one
        BothHalved,
        RawValues // as sent, and without the gains and offsets of QZ
    };
    enum Source { NoValue, Sent, Calculated, Sensor };

    struct Value {
        double raw = qQNaN(); // as the trainer sent it last, NaN when it never did
        Source source = NoValue; // of the value in the metric of the driver
    };
    /** A mode in the current training and the second of the training from which on it applies. */
    struct Change {
        int second;
        Mode mode;
    };

    explicit Evaluation(bluetoothdevice *device) : m_device(device) {}

    /** The driver supports the modes. Takes over the mode remembered for the address of its trainer. */
    void enable();
    bool enabled() const { return m_enabled; }

    Mode mode() const { return m_mode; }
    /** Applies from the next value on. Goes into the raw recording and is remembered for the trainer. */
    void setMode(Mode mode);
    /** The modes of the current training in their order, at least one. */
    QVector<Change> changes() const { return m_changes; }
    /** The statistics were cleared for a new training. */
    void trainingStarted() { m_changes = {{0, m_mode}}; }
    /** The training began with another driver: its modes, from this second on the one of this driver. */
    void carryOn(const QVector<Change> &before, int second);

    /** Name in recordings and settings, never change it. */
    static QString id(Mode mode);
    /** Automatic for an unknown name. */
    static Mode fromId(const QString &id);
    /** Where the modes of a trainer are remembered, one for each driver that decoded it: a mode that corrects the
        values of one driver would falsify those of another one. No entry: automatic. */
    static QString settingsFolder(const QBluetoothAddress &trainer);

    Value power() const { return m_power; }
    Value cadence() const { return m_cadence; }
    Value resistance() const { return m_resistance; }

    // For the drivers. raw: the number of the trainer, decoded: what the driver makes of it. They return the value
    // for the metric.
    double sentPower(double raw, double decoded);
    double sentPower(double raw) { return sentPower(raw, raw); }
    double calculatedPower(double watt);
    double sentCadence(double raw, double decoded);
    double sentCadence(double raw) { return sentCadence(raw, raw); }
    double calculatedCadence(double rpm);
    double sentResistance(double raw, double decoded);
    double sentResistance(double raw) { return sentResistance(raw, raw); }
    void resistanceEstimated() { m_resistance.source = Calculated; }
    void crossTrainerDataReceived() { m_crossTrainerData = true; }
    /** A treadmill driver got Cross Trainer Data (0x2ACE): the trainer is probably an elliptical. */
    bool hasCrossTrainerData() const { return m_crossTrainerData; }
    void powerFromSensor() { m_power.source = Sensor; }
    void cadenceFromSensor() { m_cadence.source = Sensor; }

    bool halvesPower() const { return m_mode == PowerHalved || m_mode == BothHalved; }
    bool halvesCadence() const { return m_mode == CadenceHalved || m_mode == BothHalved; }
    bool rawValues() const { return m_mode == RawValues; }
    bool correctsPower() const { return halvesPower() || rawValues(); }
    bool correctsCadence() const { return halvesCadence() || rawValues(); }
    /** The driver must not replace the power of the trainer by a calculated one. */
    bool keepsSentPower() const { return correctsPower() && !qIsNaN(m_power.raw); }
    /** The cadence in the metric divided by this is the one that the driver decoded. */
    double cadenceFactor() const { return halvesCadence() && m_cadence.source != Sensor ? 0.5 : 1; }

  private:
    QString settingsKey() const;

    bluetoothdevice *m_device;
    bool m_enabled = false;
    bool m_crossTrainerData = false;
    Mode m_mode = Automatic;
    QVector<Change> m_changes{{0, Automatic}};
    Value m_power;
    Value m_cadence;
    Value m_resistance;
};

#endif // MOBEATZ_EVALUATION_H
