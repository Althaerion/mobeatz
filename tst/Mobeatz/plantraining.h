#ifndef MOBEATZ_PLANTRAINING_H
#define MOBEATZ_PLANTRAINING_H

#include "Tools/testsettings.h"
#include "devices/bluetooth.h"
#include "devices/fakeelliptical/fakeelliptical.h"
#include "livestate.h"

#include <QSignalSpy>
#include <gtest/gtest.h>

inline PlanSection section(int seconds, PlanSection::Kind kind, int value) { return PlanSection{seconds, kind, value}; }

/** The simulated trainer, the live state and a program of QZ, second by second as in the app. */
class PlanTraining : public testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("MobeatzPlanState")};
    QScopedPointer<bluetooth> manager;
    fakeelliptical *trainer = nullptr;
    ResistanceControl control;
    LiveState live;
    QScopedPointer<trainprogram> program;
    QSignalSpy sent{&control, &ResistanceControl::sent};
    PlanState &plan = *live.plan();
    qint64 now = 0;

    PlanTraining() {
        settings.qsettings.clear();
        settings.qsettings.setValue(QZSettings::fakedevice_elliptical, true);
        settings.qsettings.setValue(QZSettings::virtual_device_enabled, false);
        settings.qsettings.sync();
        settings.activate();
        manager.reset(new bluetooth(false, QString(), true, true, 200, true, false, 4, 1.0, false));
        manager->homeformLoaded = true;
        manager->deviceDiscovered(QBluetoothDeviceInfo());
        trainer = dynamic_cast<fakeelliptical *>(manager->device());
        plan.connectTo(&control, [this](const QList<trainrow> &rows, const QString &) {
            program.reset(new trainprogram(rows, manager.data()));
            return program.data();
        });
    }
    void SetUp() override { ASSERT_TRUE(trainer); }

    bool load(const QVector<PlanGroup> &groups, const char *id = "test") {
        TrainingPlan loaded;
        loaded.id = QLatin1String(id);
        loaded.name = QStringLiteral("Test");
        loaded.groups = groups;
        return plan.load(loaded);
    }
    void begin() { // as homeform::Start_inner()
        program->restart();
        trainer->clearStats();
        trainer->setPaused(false);
    }
    void run(int seconds) {
        for (int i = 0; i < seconds; i++) {
            trainer->advance(1);
            // The program corrects its count by the real time. Switched off and on it counts one second per call
            program->enabled = false;
            program->scheduler();
            program->enabled = true;
            program->scheduler();
            control.update(trainer, now += 1000);
            live.update(trainer);
        }
    }
    QString text(const char *metric) { return live.metric(QLatin1String(metric))->text(); }
    QList<int> levels() const {
        QList<int> all;
        for (const QList<QVariant> &call : sent)
            all.append(call.first().toInt());
        return all;
    }
};

#endif // MOBEATZ_PLANTRAINING_H
