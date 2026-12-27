#ifndef MOBEATZ_PULSETRAINING_H
#define MOBEATZ_PULSETRAINING_H

#include "Tools/testsettings.h"
#include "heartzones.h"
#include "livestate.h"
#include "pulsecontrol.h"
#include "statictrainer.h"

#include <gtest/gtest.h>

/** A trainer that takes levels and reports them, with a person whose pulse and cadence the test sets. */
class PulseTrainer : public StaticTrainer {
  public:
    explicit PulseTrainer(double level = 6) : StaticTrainer(100, 100, 60, level) {}
    int delay = 1;     // seconds until it reports a commanded level
    int travel = 0;    // seconds for every level on the way, which it reports. 0: it jumps
    bool obeys = true; // else it never does
    bool takesLevels = true; // else the driver has found nothing to send them to
    QList<int> asked;

    bool canSetResistance() override { return takesLevels; }
    void changeResistance(resistance_t level) override {
        elliptical::changeResistance(level);
        asked.append(level);
        if (!obeys || level == currentResistance().value()) // a driver sends only another level
            return;
        const int from = int(currentResistance().value()), way = level > from ? 1 : -1;
        for (int i = 1; travel > 0 && i < qAbs(level - from); i++)
            coming.append({clock + delay + (i - 1) * travel, from + i * way});
        coming.append({clock + delay + qMax(0, qAbs(level - from) - 1) * travel, level});
    }
    resistance_t maxResistance() override { return 30; }
    void press(double level) { Resistance.setValue(level); }
    void setCadence(double cadence) { Cadence.setValue(cadence); }
    // Each second: 100 W, or what follows from level and cadence as in EllipticalSimulation
    enum Power { Even, OfTheLevel, None } sends = Even;
    void second() {
        clock++;
        while (!coming.isEmpty() && coming.first().first <= clock)
            press(coming.takeFirst().second);
        const double cadence = currentCadence().value();
        if (sends != None)
            setWatts(cadence == 0 ? 0 : sends == Even ? 100 : cadence * (0.8 + 0.15 * currentResistance().value()));
        if (!isPaused())
            setSeconds(++seconds);
    }
    int seconds = 0;
    int clock = 0;

  private:
    QList<QPair<int, int>> coming;
};

/** The control by the pulse with its own clock. */
class PulseTraining : public testing::Test {
  protected:
    using Control = PulseControl;
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("MobeatzPulseControl")};
    PulseTrainer trainer;
    ResistanceControl resistance;
    LiveState live;
    PowerControl power;
    PulseControl control;
    qint64 now = 0;

    PulseTraining() {
        settings.qsettings.clear();
        settings.qsettings.setValue(QStringLiteral("mobeatz/functions/pulseControl"), true);
        settings.qsettings.setValue(HeartZones::maximumKey, 180);
        settings.qsettings.sync();
        settings.activate();
        power.connectTo(&resistance);
        control.connectTo(&resistance, &power);
        control.setTarget(130);
        control.setMaximumLevel(10);
    }
    void tick(bluetoothdevice *device = nullptr) {
        if (!device)
            device = &trainer;
        resistance.update(device, now);
        live.update(device);
        power.update(live, device, now);
        control.update(live, device, now);
    }
    /** Seconds with about this pulse. 0: nothing comes. */
    void run(int seconds, double heart) {
        for (int i = 0; i < seconds; i++) {
            trainer.second();
            if (heart > 0)
                trainer.setHeart(heart + trainer.clock % 2); // a heart is never quite even
            now += 1000;
            tick();
        }
    }
    void begin(double heart = 110) {
        run(2, heart);
        ASSERT_TRUE(control.start()) << qPrintable(control.refusal());
        sent();
    }
    /** The levels that went to the trainer since the last call, without the one it already had. */
    QList<int> sent() {
        QList<int> all;
        std::swap(all, trainer.asked);
        return all;
    }
    PulseEvent::Kind last() const { return control.events().isEmpty() ? PulseEvent::Unknown : control.events().constLast().kind; }
};

#endif // MOBEATZ_PULSETRAINING_H
