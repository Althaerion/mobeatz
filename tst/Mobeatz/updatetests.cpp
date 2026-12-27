#include "bodydata.h"
#include "driveraccess.h"
#include "heartzones.h"
#include "matrixpackets.h"
#include "planstore.h"
#include "resumestate.h"
#include "trainerdriver.h"
#include "trainingfiles.h"
#include "wholeapp.h"

#include <QSqlError>
#include <cstdlib>
#include <iostream>

// What the app of build 61 leaves on the phone, opened by this one. Settings and database were written by the code of
// that build (f7e9a8f81) and are never adapted to a later one. All values are made up.

namespace {

const QString settingsName = QStringLiteral("MobeatzUpdate");

// Without the switches of the functions that are off
const char settingsOf61[] = R"([General]
age=45
bluetooth_lastdevice_name=CTM550P0000X00000
heart_max_override_enable=true
heart_max_override_value=180
heart_rate_belt_name=Gurt 1
heart_rate_resting=55
height=180
sex=Male
virtual_device_enabled=false
weight=80

[mobeatz]
age=45
announcement_volume=70
auto_connect=true
belt_address=AA:00:00:00:00:09
belt_name=Gurt 1
curve_rainbow=false
fields\map\landscape={\"field1\":\"distance\"}
fields\poster\portrait={\"field0\":\"heart\"}
floating_window=true
functions\announcements=true
functions\bike=false
functions\elliptical=true
functions\healthConnect=true
functions\heartBelt=true
functions\history=true
functions\pulseControl=true
functions\speech=false
functions\targets=true
functions\treadmill=false
functions\virtualDevice=false
height_seen=180
hidden_views="orbit,core"
kept\virtual_device_enabled=@@never-set
last_view=map
maximum_heart_rate=180
pulse_interval=30
pulse_maximum_level=9
pulse_target=128
resting_heart_rate=55
sex_entered=true
target_time=30
time_window=900
trainers\AA0000000001\driver=crosstrainer
trainers\AA0000000001\last_used=@DateTime(\0\0\0\x10\0\0\0\0\0\0%\x8e\xa3\x3\xdc\xc5\0\0)
trainers\AA0000000001\name=CTM550P0000X00000
trainers\AA0000000002\last_used=@DateTime(\0\0\0\x10\0\0\0\0\0\0%\x8e\xa2\x3\xdc\xc5\0\0)
trainers\AA0000000002\name=MX-AS 1
view_order="map,landscape,orbit,poster,core,mountains,ladder"
weight_reminder_days=0
weight_seen=80
wizard_done=true
zone_limits=118, 130, 131, 155, 168
)";

const char *const databaseOf61[] = {
    "CREATE TABLE deleted (id TEXT PRIMARY KEY)",
    "INSERT INTO deleted VALUES('20261104T180000Z')",
    "CREATE TABLE figures (id TEXT PRIMARY KEY, version INTEGER NOT NULL, seconds INTEGER NOT NULL,data TEXT NOT NULL)",
    "CREATE TABLE running (begin INTEGER PRIMARY KEY, simulated INTEGER NOT NULL,zone_limits TEXT NOT NULL, recordings "
    "TEXT NOT NULL, modes TEXT NOT NULL, pulse_control TEXT NOT NULL DEFAULT '', pauses TEXT NOT NULL DEFAULT '', plan "
    "TEXT NOT NULL DEFAULT '', template TEXT NOT NULL DEFAULT '')",
    "CREATE TABLE trainings (id TEXT PRIMARY KEY,file TEXT NOT NULL,exports TEXT NOT NULL,start INTEGER NOT NULL,seconds "
    "INTEGER NOT NULL,average_power REAL,average_heart REAL,name TEXT NOT NULL DEFAULT '',kind TEXT NOT NULL DEFAULT "
    "'',tags TEXT NOT NULL DEFAULT '',note TEXT NOT NULL DEFAULT '',effort INTEGER NOT NULL DEFAULT 0,zone_limits TEXT "
    "NOT NULL,power_factor REAL NOT NULL DEFAULT 1,cadence_factor REAL NOT NULL DEFAULT 1,excluded INTEGER NOT NULL "
    "DEFAULT 0,simulated INTEGER NOT NULL DEFAULT 0,transfer_state TEXT NOT NULL DEFAULT '',transfer_error TEXT NOT NULL "
    "DEFAULT '',plan TEXT NOT NULL DEFAULT '',template TEXT NOT NULL DEFAULT '',recordings TEXT NOT NULL DEFAULT "
    "'',modes TEXT NOT NULL DEFAULT '', device TEXT NOT NULL DEFAULT 'crosstrainer', imported INTEGER NOT NULL DEFAULT "
    "0, pulse_control TEXT NOT NULL DEFAULT '', pauses TEXT NOT NULL DEFAULT '', heart_recovery INTEGER NOT NULL DEFAULT "
    "-1)",
    "INSERT INTO trainings VALUES('20261102T180000Z','Trainings/20261102T180000Z.fit','/gone/export.fit',1793642400,600,"
    "104.5,120.0,'Hügel','intervall','Musik,Abend','gut, \"locker\"',7,'118,130,131,155,168',1.0,1.0,0,0,'failed',"
    "'abgelehnt','p1','','2026-11-02_18-00-00.mobraw','0 automatik,200 watt-halbiert','crosstrainer',0,'60 1 0 8 9 0',"
    "'312 45,312 20',28)",
    "INSERT INTO trainings VALUES('20261103T180000Z','Trainings/20261103T180000Z.fit','/gone/export.fit',1793728800,1200,"
    "140.0,130.0,'','','','',0,'118,130,131,155,168',0.5,1.0,1,0,'sent','','','20261102T180000Z','','','crosstrainer',0,"
    "'','',-1)",
    "INSERT INTO trainings VALUES('20261105T180000Z','Trainings/20261105T180000Z.fit','/gone/export.fit',1793901600,600,"
    "100.0,120.0,'','','','',0,'118,130,131,155,168',1.0,1.0,0,1,'','','','','','','crosstrainer',0,'','',-1)",
    "CREATE INDEX trainings_start ON trainings (start)",
    "PRAGMA user_version = 6",
};

const QDateTime day(QDate(2026, 11, 2), QTime(18, 0), Qt::UTC);

/** Trainings and an own plan in the folder of the app. The levels of a Matrix were stored in tenths then. */
void leaveAsBuild61(const QString &folder) {
    ASSERT_TRUE(QDir().mkpath(folder + QStringLiteral("/Trainings")));
    const auto file = [&](int days) {
        return folder + QStringLiteral("/Trainings/") + day.addDays(days).toString(QStringLiteral("yyyyMMddTHHmmssZ")) + QStringLiteral(".fit");
    };
    writeTraining(file(0), trainingLines(day, 600, [](int i) { return TrainingSecond{100. + i / 60, 120, 60, i < 300 ? 80. : 110.}; }));
    writeTraining(file(1), trainingLines(day.addDays(1), 1200, [](int) { return TrainingSecond{140, 130, 62, 11}; }));
    writeTraining(file(3), trainingLines(day.addDays(3), 600));
    {
        QSqlDatabase database = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), QStringLiteral("build61"));
        database.setDatabaseName(folder + QStringLiteral("/mobeatz.sqlite"));
        ASSERT_TRUE(database.open());
        QSqlQuery query(database);
        for (const char *sql : databaseOf61)
            ASSERT_TRUE(query.exec(QString::fromUtf8(sql))) << sql << query.lastError().text().toStdString();
    }
    QSqlDatabase::removeDatabase(QStringLiteral("build61"));
}

void expectTheTrainingsOf61(const TrainingStore &store) {
    ASSERT_EQ(3, store.all().size());
    const QString first = QStringLiteral("20261102T180000Z"), second = QStringLiteral("20261103T180000Z");
    const TrainingInfo info = store.info(first);
    EXPECT_EQ("Hügel", info.name.toStdString());
    EXPECT_EQ("intervall", info.kind.toStdString());
    EXPECT_EQ("Musik,Abend", info.tags.join(',').toStdString());
    EXPECT_EQ("gut, \"locker\"", info.note.toStdString());
    EXPECT_EQ(7, info.effort);
    EXPECT_EQ(600, info.seconds);
    EXPECT_DOUBLE_EQ(104.5, info.averagePower);
    EXPECT_DOUBLE_EQ(120, info.averageHeart);
    EXPECT_EQ((QVector<int>{118, 130, 131, 155, 168}), info.zoneLimits);
    EXPECT_EQ("failed", info.transferState.toStdString()) << "it can be sent again";
    EXPECT_EQ("abgelehnt", info.transferError.toStdString());
    EXPECT_EQ(2, info.pauses.size());
    EXPECT_EQ(2, info.modes.size());
    EXPECT_EQ(1, info.recordings.size());
    EXPECT_EQ(1, info.pulseControl.size());
    EXPECT_EQ(28, info.heartRecovery);
    EXPECT_EQ("p1", info.plan.toStdString());
    EXPECT_EQ(0, info.ftp) << "nobody knows it";

    const Training training = store.load(first);
    ASSERT_EQ(600, training.power.size());
    EXPECT_DOUBLE_EQ(8, training.resistance.at(0)) << "as on the trainer, not 80";
    EXPECT_DOUBLE_EQ(11, training.resistance.at(599));
    EXPECT_DOUBLE_EQ(109, training.power.at(599));

    const TrainingInfo corrected = store.info(second);
    EXPECT_DOUBLE_EQ(70, corrected.averagePower);
    EXPECT_TRUE(corrected.excluded);
    EXPECT_EQ("sent", corrected.transferState.toStdString());
    EXPECT_EQ(first, corrected.templateId);
    EXPECT_TRUE(std::isnan(corrected.heartRecovery));
    EXPECT_DOUBLE_EQ(70, store.load(second).power.at(100));
    EXPECT_DOUBLE_EQ(11, store.load(second).resistance.at(100));
    EXPECT_TRUE(store.info(QStringLiteral("20261105T180000Z")).simulated);
}

} // namespace

TEST(MobeatzUpdateTest, TheTrainingsOfBuild61Stay) {
    TestSettings settings(QStringLiteral("QZTests"), settingsName);
    settings.qsettings.clear();
    settings.activate();
    QTemporaryDir folder;
    ASSERT_NO_FATAL_FAILURE(leaveAsBuild61(folder.path()));
    const auto content = [&] {
        QFile file(folder.filePath("Trainings/20261102T180000Z.fit"));
        return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
    };
    const QByteArray before = content();
    for (int start = 0; start < 2; start++) {
        TrainingStore store(folder.path());
        ASSERT_NO_FATAL_FAILURE(expectTheTrainingsOf61(store));
        EXPECT_TRUE(store.recoverable().isEmpty());
        for (const TrainingInfo &info : store.all())
            EXPECT_EQ(QString(), store.resumable(ELLIPTICAL, info.simulated, info.end().toMSecsSinceEpoch() + 60000).id);
        // What was deleted then does not come back
        EXPECT_EQ(QString(), storeTraining(store, day.addDays(2)));
        EXPECT_EQ(3, store.all().size());
    }
    EXPECT_EQ(before, content()) << "the files are not touched";

    // And it goes on with new ones
    TrainingStore store(folder.path());
    const QString id = storeTraining(store, day.addDays(9));
    EXPECT_EQ(4, store.all().size());
    EXPECT_TRUE(store.info(id).levelsAsShown);
    EXPECT_FALSE(store.info(QStringLiteral("20261102T180000Z")).levelsAsShown);
}

TEST(MobeatzUpdateTest, TheAppStartsWithTheSettingsOfBuild61) {
    if (!qEnvironmentVariableIsSet("MOBEATZ_APP_TEST"))
        return WholeApp::runAlone(QStringLiteral("MobeatzUpdateTest.TheAppStartsWithTheSettingsOfBuild61"));

    QTemporaryDir folder;
    QDir::setCurrent(folder.path()); // where homeform writes on Linux
    ASSERT_NO_FATAL_FAILURE(leaveAsBuild61(folder.filePath(QStringLiteral("Mobeatz"))));
    {
        QFile file(QSettings(QStringLiteral("QZTests"), settingsName).fileName());
        ASSERT_TRUE(QDir().mkpath(QFileInfo(file).path()));
        ASSERT_TRUE(file.open(QIODevice::WriteOnly));
        file.write(settingsOf61);
    }
    WholeApp::AppRun run(settingsName, folder.path());
    QSettings &stored = run.settings.qsettings;
    ASSERT_EQ(128, stored.value(QStringLiteral("mobeatz/pulse_target")).toInt());
    ASSERT_NO_FATAL_FAILURE(run.start());
    QTest::qWait(1000);
    EXPECT_FALSE(run.item("wizardPage")) << "not the first start";
    EXPECT_FALSE(run.app.resume()->asking());
    ASSERT_NO_FATAL_FAILURE(expectTheTrainingsOf61(run.trainings));

    // The person
    EXPECT_EQ("80", run.app.body()->weight().toStdString());
    EXPECT_EQ("180", run.app.body()->height().toStdString());
    EXPECT_EQ("Male", run.app.body()->sex().toStdString());
    EXPECT_EQ("", run.app.body()->ftp().toStdString()) << "never entered";
    EXPECT_EQ((QVector<int>{118, 130, 131, 155, 168}), HeartZones::current().limits());
    EXPECT_EQ(180, HeartZones::current().maximum());

    // The functions, and none of the untried ones by itself
    for (const char *function : {"elliptical", "heartBelt", "healthConnect", "targets", "history", "announcements", "pulseControl"})
        EXPECT_TRUE(AppFunctions::isOn(QLatin1String(function))) << function;
    for (const char *function : {"treadmill", "bike", "virtualDevice", "powerHold", "musicBeat", "levelSuggestion", "ftpTransfer"})
        EXPECT_FALSE(AppFunctions::isOn(QLatin1String(function))) << function;
    EXPECT_EQ(128, run.app.live()->pulseControl()->target());
    EXPECT_EQ(9, run.app.live()->pulseControl()->maximumLevel());
    EXPECT_EQ(5, run.app.live()->pulseControl()->window());
    EXPECT_EQ(70, run.app.announcements()->volume());
    for (const QVariant &kind : run.app.announcements()->kinds())
        EXPECT_TRUE(kind.toMap()[QStringLiteral("on")].toBool());
    EXPECT_EQ(30, run.app.live()->targetTime()->suggestion());

    // The trainer is still a cross trainer, also with another address and also as the same model
    const QString name = MatrixPackets::name;
    EXPECT_EQ(TrainerDriver::crossTrainer, TrainerDriver::choice(QBluetoothAddress(QStringLiteral("AA:00:00:00:00:01")), name).driver);
    EXPECT_EQ(TrainerDriver::ByName, TrainerDriver::choice(QBluetoothAddress(QStringLiteral("AA:00:00:00:00:77")), name).origin);
    EXPECT_EQ(TrainerDriver::automatic, TrainerDriver::choice(QBluetoothAddress(QStringLiteral("AA:00:00:00:00:02")), QStringLiteral("MX-AS 1")).driver);
    EXPECT_TRUE(run.app.devices()->automatic());
    EXPECT_EQ("Gurt 1", run.app.devices()->beltName().toStdString());

    // The views: the last one with its field, the order, the hidden ones, and the new ones behind them
    using Access = TreadmillHeartRateTestAccess;
    const QBluetoothDeviceInfo info(QBluetoothAddress(QStringLiteral("AA:00:00:00:00:01")), name, 0);
    run.manager.mobeatzGate.trainer = info.address();
    run.manager.deviceDiscovered(info);
    auto *trainer = dynamic_cast<ypooelliptical *>(run.manager.device());
    ASSERT_TRUE(trainer) << "as chosen in build 61";
    Access::replaceBluetooth(*trainer);
    QTimer sender;
    QObject::connect(&sender, &QTimer::timeout, [&] { Access::feed(*trainer, MatrixPackets::crossTrainerData({})); });
    sender.start(200);
    ASSERT_TRUE(QTest::qWaitFor([&] { return run.app.live()->connected() && run.item("mapView"); }, 5000));
    QStringList modes;
    for (const QVariant &mode : run.app.resistanceBar()->modes())
        modes << mode.toMap()[QStringLiteral("name")].toString();
    EXPECT_EQ("Hand,Puls", modes.join(',').toStdString());
    run.picture(QStringLiteral("nach-dem-aktualisieren"));
    QObject *frame = run.item("pages")->parentItem();
    while (frame && !frame->property("currentView").isValid())
        frame = static_cast<QQuickItem *>(frame)->parentItem();
    ASSERT_TRUE(frame);
    EXPECT_EQ("map", frame->property("currentView").toString().toStdString());
    QStringList views;
    for (const QVariant &view : frame->property("views").value<QJSValue>().toVariant().toList())
        views << view.toMap()[QStringLiteral("id")].toString();
    EXPECT_EQ("map,landscape,poster,mountains,ladder,cycling,comic,horizont", views.join(',').toStdString());
    EXPECT_EQ("{\"field1\":\"distance\"}", stored.value(QStringLiteral("mobeatz/fields/map/landscape")).toString().toStdString());
    EXPECT_EQ(900, stored.value(QStringLiteral("mobeatz/time_window")).toInt());
    EXPECT_FALSE(stored.value(QStringLiteral("mobeatz/curve_rainbow")).toBool());

    std::cout.flush();
    std::_Exit(HasFailure() ? 1 : 0);
}
