#include "bikeaccess.h"
#include "bikesimulation.h"
#include "bodydata.h"
#include "driveraccess.h"
#include "icgpackets.h"
#include "matrixpackets.h"
#include "trainerdriver.h"
#include "wholeapp.h"

#include <QDir>
#include <QElapsedTimer>
#include <QTemporaryDir>
#include <QTest>
#include <cmath>
#include <cstdlib>
#include <iostream>

namespace {

using WholeApp::AppRun;
const QString settingsName = QStringLiteral("MobeatzWholeTraining");

/** The Matrix or an ICG bike without Bluetooth: once a second the packets that such a trainer sends. */
class Trainer : public QObject {
  public:
    explicit Trainer(bool bike) : isBike(bike) {
        connect(&m_second, &QTimer::timeout, this, &Trainer::send);
        connect(&m_tick, &QTimer::timeout, this, [this] {
            if (m_bike && m_bike->connected())
                MobeatzBikeAccess::tick(*m_bike);
        });
    }
    const bool isBike;
    int level = 11, cadence = 60, heart = 121;
    bool moves = true;

    int watt() const { return !moves ? 0 : isBike ? qRound(BikeSimulation::powerAt(level, cadence)) : level * cadence / 5; }
    QBluetoothDeviceInfo info() const {
        return QBluetoothDeviceInfo(QBluetoothAddress(QStringLiteral("AA:00:00:00:00:01")),
                                    isBike ? QStringLiteral("BIKE 1") : MatrixPackets::name, 0);
    }
    /** The app has found it and connects. */
    void connectTo(bluetooth &manager) {
        manager.mobeatzGate.trainer = info().address();
        manager.deviceDiscovered(info());
        m_bike = dynamic_cast<npecablebike *>(manager.device());
        m_crossTrainer = dynamic_cast<ypooelliptical *>(manager.device());
        ASSERT_TRUE(isBike ? !!m_bike : !!m_crossTrainer);
        if (isBike)
            MobeatzBikeAccess::replaceBluetooth(*m_bike);
        else
            TreadmillHeartRateTestAccess::replaceBluetooth(*m_crossTrainer);
        m_second.start(1000);
        m_tick.start(200);
    }
    void breakConnection() {
        if (isBike)
            MobeatzBikeAccess::breakConnection(*m_bike);
        else
            TreadmillHeartRateTestAccess::breakConnection(*m_crossTrainer);
    }
    void restoreConnection() {
        if (isBike)
            MobeatzBikeAccess::restoreConnection(*m_bike);
        else
            TreadmillHeartRateTestAccess::restoreConnection(*m_crossTrainer);
    }

  private:
    void send() {
        const int cadence = moves ? this->cadence : 0;
        m_seconds++;
        if (m_crossTrainer && m_crossTrainer->connected()) {
            const MatrixPackets::Second second{level * 10, cadence * 2, watt(), heart, moves ? 800 : 0};
            TreadmillHeartRateTestAccess::feed(*m_crossTrainer, MatrixPackets::crossTrainerData(second, m_seconds));
        } else if (m_bike && m_bike->connected()) {
            using namespace IcgPackets;
            const Second second{level, cadence, watt(), heart, watt() / 2, 20};
            for (const QByteArray &packet : packets(liveMessage(second)))
                MobeatzBikeAccess::feed(*m_bike, ownService, packet);
            // As many turns as fit into the time since the last ones
            m_time += moves ? 1024 * 60 / cadence : 0;
            m_turns += moves;
            MobeatzBikeAccess::feed(*m_bike, cadenceMeasurement, cadencePacket(m_turns, m_time));
            MobeatzBikeAccess::feed(*m_bike, powerMeasurement, powerPacket(second.watt));
            MobeatzBikeAccess::feed(*m_bike, heartMeasurement, heartPacket(heart));
        }
    }
    QPointer<npecablebike> m_bike;
    QPointer<ypooelliptical> m_crossTrainer;
    QTimer m_second, m_tick;
    int m_seconds = 0, m_turns = 0, m_time = 0;
};

/** What "Mehr" and the bar beside the view offer. */
void expectBeta(AppRun &run, bool on, bool bike) {
    run.press("moreButton");
    ASSERT_TRUE(QTest::qWaitFor([&] { return run.shows("moreMenu"); }, 3000));
    EXPECT_EQ(on, run.shows("musicBeatButton"));
    EXPECT_EQ(bike, run.shows("ftpEntryButton"));
    QMetaObject::invokeMethod(run.item("moreMenu"), "closeRequested");
    QStringList modes;
    for (const QVariant &mode : run.app.resistanceBar()->modes())
        modes << mode.toMap()[QStringLiteral("name")].toString();
    EXPECT_EQ(on ? "Hand,Watt,Puls" : "Hand", modes.join(',').toStdString());
    EXPECT_EQ(!bike, run.shows("resistanceBar"));
}

struct Way {
    const char *name;
    bool bike, beta;
};
void PrintTo(const Way &way, std::ostream *out) { *out << way.name; }

class MobeatzWholeTrainingTest : public testing::TestWithParam<Way> {
  protected:
    /** Until the app is gone from one moment to the next. */
    void trainUntilTheCrash(const QString &folder);
    /** The app is opened again. */
    void goOnAndEnd(const QString &folder);
};

void MobeatzWholeTrainingTest::trainUntilTheCrash(const QString &folder) {
    const bool bike = GetParam().bike, beta = GetParam().beta;
    Trainer trainer(bike);
    if (bike) {
        trainer.level = 30;
        trainer.cadence = 85;
    }
    AppRun run(settingsName, folder, [&](QSettings &settings) {
        settings.clear();
        settings.setValue(QZSettings::bluetooth_lastdevice_name, QStringLiteral("Test"));
        settings.setValue(QZSettings::virtual_device_enabled, false);
        settings.setValue(QStringLiteral("mobeatz/wizard_done"), true);
        settings.setValue(QStringLiteral("mobeatz/weight_reminder_days"), 0); // no question over the page
        for (const char *function : {"powerHold", "pulseControl", "musicBeat", "levelSuggestion", "ftpTransfer"})
            settings.setValue(QStringLiteral("mobeatz/functions/") + QLatin1String(function), beta);
        settings.setValue(QStringLiteral("mobeatz/power_target"), 100);
        settings.setValue(QStringLiteral("mobeatz/power_maximum_level"), 20);
    });
    if (bike)
        ASSERT_EQ("", BodyData().saveFtp(QStringLiteral("200")).toStdString());
    else
        TrainerDriver::choose(trainer.info().address(), trainer.info().name(), TrainerDriver::crossTrainer);
    ASSERT_NO_FATAL_FAILURE(run.start());
    ASSERT_NO_FATAL_FAILURE(run.secureEveryThreeSeconds());
    ASSERT_NO_FATAL_FAILURE(trainer.connectTo(run.manager));
    ASSERT_TRUE(QTest::qWaitFor([&] { return run.app.live()->connected(); }, 5000));
    if (run.manager.device()->isPaused())
        run.press("startButton");
    ASSERT_TRUE(run.lasts(6));
    EXPECT_FALSE(run.app.live()->simulated());
    EXPECT_EQ(trainer.level, run.value("resistance"));
    EXPECT_NEAR(trainer.cadence, run.value("cadence"), 1);
    EXPECT_NEAR(trainer.watt(), run.value("power"), 1);
    EXPECT_NEAR(trainer.heart, run.value("heart"), 1);
    EXPECT_EQ(bike, run.shows("cyclingView"));
    ASSERT_NO_FATAL_FAILURE(expectBeta(run, beta, bike));
    run.picture(QStringLiteral("training-") + QLatin1String(GetParam().name));

    ResistanceControl *control = run.app.resistance();
    if (bike) {
        run.app.live()->cycling()->choose(3);
        QTest::qWait(1500);
        EXPECT_EQ(beta, run.app.live()->levelSuggestion()->state() == LevelSuggestion::Learning);
        EXPECT_FALSE(control->controllable());
    } else {
        // The trainer obeys: by hand, and with the function also to hold the watts
        trainer.level = 14;
        ASSERT_TRUE(QTest::qWaitFor([&] { return run.app.resistanceBar()->level() == 14; }, 4000));
        run.press("resistanceLevelLess");
        EXPECT_EQ(13, control->level());
        trainer.level = control->level();
        QTest::qWait(2000);
        EXPECT_EQ("Du stellst die Stufe", run.text("resistanceStatus").toStdString());
        if (beta) {
            run.press("resistanceMode_power");
            run.press("resistanceButton"); // opens the page
            run.press("powerControlSwitch");
            ASSERT_EQ(PowerControl::Active, run.app.live()->powerControl()->state());
            ASSERT_TRUE(QTest::qWaitFor([&] { return control->level() < 13; }, 25000));
            trainer.level = control->level();
        }
    }

    const int begin = run.app.live()->seconds();
    QElapsedTimer gap; // a busy computer makes it longer
    gap.start();
    trainer.breakConnection();
    QTest::qWait(4000);
    EXPECT_FALSE(run.app.live()->paused());
    EXPECT_TRUE(std::isnan(run.value("power")));
    EXPECT_NEAR(begin + gap.elapsed() / 1000.0, run.app.live()->seconds(), 1.5);
    trainer.restoreConnection();
    ASSERT_TRUE(QTest::qWaitFor([&] { return run.app.live()->running(); }, 4000));
    EXPECT_EQ(ResistanceControl::Nobody, control->owner());
    EXPECT_NE(PowerControl::Active, run.app.live()->powerControl()->state());
    trainer.heart = 131; // of the part after the gap
    ASSERT_TRUE(run.lasts(begin + 14));
}

void MobeatzWholeTrainingTest::goOnAndEnd(const QString &folder) {
    const bool bike = GetParam().bike, beta = GetParam().beta;
    Trainer trainer(bike);
    trainer.heart = 141;
    trainer.moves = false;
    if (bike) {
        trainer.level = 36;
        trainer.cadence = 85;
    }
    AppRun run(settingsName, folder);
    ASSERT_NO_FATAL_FAILURE(run.start());
    ASSERT_NO_FATAL_FAILURE(run.secureEveryThreeSeconds());
    ASSERT_TRUE(QTest::qWaitFor([&] { return run.app.resume()->asking() && run.item("questionText"); }, 5000));
    ASSERT_EQ(1, run.trainings.all().size()) << "safe before the answer";
    const TrainingInfo before = run.trainings.all().at(0);
    const Training first = run.trainings.load(before.id);
    EXPECT_GT(before.seconds, 15);
    QTest::qWait(500);
    run.picture(QStringLiteral("fortsetzen-") + QLatin1String(GetParam().name));
    run.press("answer1");
    ASSERT_NO_FATAL_FAILURE(trainer.connectTo(run.manager));
    ASSERT_TRUE(QTest::qWaitFor([&] { return run.trainings.resuming(); }, 5000));
    QTest::qWait(1500);
    EXPECT_FALSE(run.app.live()->running()) << "until somebody moves";
    EXPECT_EQ(before.seconds - 1, run.app.live()->seconds());
    trainer.moves = true;
    ASSERT_TRUE(QTest::qWaitFor([&] { return run.app.live()->running(); }, 5000));
    EXPECT_EQ(ResistanceControl::Nobody, run.app.resistance()->owner());
    EXPECT_EQ(PowerControl::Off, run.app.live()->powerControl()->state());
    ASSERT_TRUE(run.lasts(before.seconds + 7));
    EXPECT_NEAR(trainer.watt(), run.value("power"), 1);
    ASSERT_NO_FATAL_FAILURE(expectBeta(run, beta, bike));

    run.press("pauseButton");
    ASSERT_TRUE(QTest::qWaitFor([&] { return run.app.live()->paused(); }, 5000));
    run.press("stopButton");
    ASSERT_TRUE(QTest::qWaitFor([&] { return run.item("summaryPage") != nullptr; }, 5000));
    QTest::qWait(500);
    run.picture(QStringLiteral("zusammenfassung-") + QLatin1String(GetParam().name));
    ASSERT_EQ(1, run.trainings.all().size());
    EXPECT_TRUE(run.trainings.recoverable().isEmpty());
    const Training whole = run.trainings.load(before.id);
    EXPECT_FALSE(whole.info.simulated);
    EXPECT_GE(whole.info.seconds, before.seconds + 6);
    EXPECT_EQ(bike ? 200 : 0, whole.info.ftp);
    ASSERT_EQ(whole.info.seconds, whole.power.size());
    EXPECT_GT(whole.distance, first.distance);
    int missing = 0, zero = 0;
    for (const double watt : whole.power) {
        missing += std::isnan(watt);
        zero += watt == 0;
    }
    EXPECT_NEAR(4, missing, 2);
    EXPECT_EQ(0, zero);
    const int last = whole.info.seconds - 2;
    EXPECT_EQ(bike ? 30 : 11, whole.resistance.at(3));
    EXPECT_NEAR(121, whole.heart.at(3), 1);
    EXPECT_EQ(trainer.level, whole.resistance.at(last));
    EXPECT_NEAR(trainer.watt(), whole.power.at(last), 1);
    EXPECT_NEAR(trainer.cadence, whole.cadence.at(last), 1);
    EXPECT_NEAR(141, whole.heart.at(last), 1);
    for (int i = 0; i < before.seconds; i++)
        EXPECT_TRUE(first.power.at(i) == whole.power.at(i) || std::isnan(first.power.at(i))) << i;
    ASSERT_EQ(1, whole.info.pauses.size()) << "the time of the crash";
    EXPECT_EQ(before.seconds - 1, whole.info.pauses.at(0).second);
}

// Start, Verbindungslücke, crash, Fortsetzen, end: one training with everything in it. The app runs twice, as on the phone
TEST_P(MobeatzWholeTrainingTest, WithAGapAndACrashIsOneTraining) {
    if (!qEnvironmentVariableIsSet("MOBEATZ_APP_TEST")) {
        QTemporaryDir folder;
        const QString test = QStringLiteral("*MobeatzWholeTrainingTest.WithAGapAndACrashIsOneTraining/") + QLatin1String(GetParam().name);
        for (const char *part : {"1", "2"})
            ASSERT_NO_FATAL_FAILURE(WholeApp::runAlone(test, {{QStringLiteral("MOBEATZ_WHOLE_PART"), QLatin1String(part)},
                                                              {QStringLiteral("MOBEATZ_WHOLE_FOLDER"), folder.path()}}, 120000));
        return;
    }
    const QString folder = qEnvironmentVariable("MOBEATZ_WHOLE_FOLDER");
    QDir::setCurrent(folder); // where homeform writes on Linux
    if (qEnvironmentVariable("MOBEATZ_WHOLE_PART") == QStringLiteral("1"))
        trainUntilTheCrash(folder);
    else
        goOnAndEnd(folder);
    std::cout.flush();
    std::_Exit(HasFailure() ? 1 : 0); // nothing is closed or stored any more
}

INSTANTIATE_TEST_SUITE_P(, MobeatzWholeTrainingTest,
                         testing::Values(Way{"CrossTrainerWithAllBeta", false, true}, Way{"CrossTrainerWithoutBeta", false, false},
                                         Way{"BikeWithAllBeta", true, true}, Way{"BikeWithoutBeta", true, false}),
                         [](const testing::TestParamInfo<Way> &way) { return std::string(way.param.name); });

} // namespace
