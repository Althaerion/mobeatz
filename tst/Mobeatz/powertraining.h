#ifndef MOBEATZ_POWERTRAINING_H
#define MOBEATZ_POWERTRAINING_H

#include "powercontrol.h"
#include "pulsetraining.h"

/** A trainer whose power follows from level and cadence at once. */
class PowerTrainer : public PulseTrainer {
  public:
    explicit PowerTrainer(double level) : PulseTrainer(level) { sends = None; }
    double basis = 0.8, perLevel = 0.15; // W per rpm. 62 rpm at level 6 are 105 W, as in EllipticalSimulation
    double cadence = 60;

    double power(double level) const { return cadence * (basis + perLevel * level); }
    /** One packet of the trainer. */
    void send() {
        setCadence(cadence);
        m_watt.setValue(power(currentResistance().value()));
    }
    /** The trainer sends its packets, but no power. */
    void sendWithoutPower() {
        setCadence(cadence);
        m_watt.setValue(0);
    }
};

/** The control by the power with its own clock. */
class PowerTraining : public testing::Test {
  protected:
    using Control = PowerControl;
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("MobeatzPowerControl")};
    PowerTrainer trainer{8}; // 120 W at 60 rpm, a level more or less are 9 W
    ResistanceControl resistance;
    LiveState live;
    PowerControl control;
    qint64 now = 0;
    int ticks = 5; // in a second, as the timer of the app
    enum Packets { Complete, WithoutPower, None } packets = Complete;

    PowerTraining() {
        settings.qsettings.clear();
        settings.qsettings.setValue(QStringLiteral("mobeatz/functions/powerHold"), true);
        settings.qsettings.sync();
        settings.activate();
        control.connectTo(&resistance);
        control.setTarget(120);
        control.setMaximumLevel(20);
    }
    /** So long on some levels and cadences that the model knows the trainer. Without the control. */
    void learn() {
        const double level = trainer.currentResistance().value(), cadence = trainer.cadence;
        for (const int other : {2, 4, 6, 8, 10, 12, 14, 16}) {
            for (const double pedaled : {50.0, 60.0, 70.0, 85.0}) {
                trainer.press(other);
                trainer.cadence = pedaled;
                run(15);
            }
        }
        trainer.press(level);
        trainer.cadence = cadence;
        run(20);
    }
    void tick(bluetoothdevice *device) {
        resistance.update(device, now);
        live.update(device);
        control.update(live, device, now);
    }
    void run(int seconds) {
        for (int i = 0; i < seconds; i++) {
            trainer.second();
            if (packets == Complete)
                trainer.send();
            else if (packets == WithoutPower)
                trainer.sendWithoutPower();
            for (int part = 0; part < ticks; part++) {
                now += 1000 / ticks;
                tick(&trainer);
            }
        }
    }
    void begin() {
        run(2);
        ASSERT_TRUE(control.start()) << qPrintable(control.refusal());
        sent();
    }
    /** The levels that went to the trainer since the last call, without the one it already had. */
    QList<int> sent() {
        QList<int> all;
        std::swap(all, trainer.asked);
        return all;
    }
    bool tells(const char *part) const { return control.lastText().contains(QString::fromUtf8(part)); }
    bool shows(const char *part) const { return control.status().contains(QString::fromUtf8(part)); }
};

#endif // MOBEATZ_POWERTRAINING_H
