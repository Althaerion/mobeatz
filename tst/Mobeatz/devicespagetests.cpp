#include "Tools/testsettings.h"
#include "devices/bluetooth.h"
#include "finditem.h"
#include "founddevices.h"
#include "knowntrainers.h"
#include "mobeatzapp.h"
#include "rawrecorder.h"
#include "screenshot.h"
#include "statictrainer.h"
#include "trainerdriver.h"
#include "trainerservices.h"
#include "treadmillaccess.h"

#include <QQmlComponent>
#include <QQuickWindow>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <gtest/gtest.h>

// The page with the lists and what the training shows, in the start page of Mobeatz with devices found by hand
class MobeatzDevicesPageTest : public testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("MobeatzDevicesPage")};
    bluetooth manager{false, QString(), true, true, 200, true, false, 4, 1.0, false};
    QScopedPointer<MobeatzApp> app;
    QQmlEngine engine;
    QQuickWindow window;
    QScopedPointer<QQuickItem> page;
    const QBluetoothDeviceInfo mine = foundTrainer("AA:00:00:00:00:01", -70), other = foundTrainer("AA:00:00:00:00:02", -50);
    const QBluetoothDeviceInfo belt = foundBelt("BB:00:00:00:00:01");
    const QString mineAddress = mine.address().toString(), otherAddress = other.address().toString();

    MobeatzDevicesPageTest() {
        activateForDevices(settings);
        manager.homeformLoaded = true;
        app.reset(new MobeatzApp(&manager));
    }
    ~MobeatzDevicesPageTest() override {
        page.reset();
        app.reset();
        manager.restart();
    }
    void show(const QSize &size) {
        QQmlComponent component(&engine, QUrl(QStringLiteral("qrc:/mobeatz/qml/MobeatzShell.qml")));
        page.reset(qobject_cast<QQuickItem *>(
            component.createWithInitialProperties({{QStringLiteral("app"), QVariant::fromValue(app.data())}})));
        ASSERT_TRUE(page) << qPrintable(component.errorString());
        window.resize(size);
        page->setParentItem(window.contentItem());
        page->setSize(size);
        window.show();
        ASSERT_TRUE(QTest::qWaitForWindowExposed(&window));
    }
    void find(std::initializer_list<QBluetoothDeviceInfo> devices) {
        for (const QBluetoothDeviceInfo &device : devices)
            manager.deviceDiscovered(device);
        app->devices()->update(manager.device(), QDateTime::currentMSecsSinceEpoch());
        settle();
    }
    /** The rows have moved to their places and take a tap. */
    void settle() {
        QTest::qWait(300);
        EXPECT_TRUE(QTest::qWaitFor([this] {
            QQuickItem *rows = page ? item(QStringLiteral("deviceRows")) : nullptr;
            return !rows || rows->property("settled").toBool();
        }, 5000));
    }
    QQuickItem *item(const QString &name) { return findItem(page.data(), name); }
    QString text(const char *name) {
        QQuickItem *found = item(QLatin1String(name));
        return found && found->isVisible() ? found->property("text").toString() : QStringLiteral("not visible");
    }
    QPoint centerOf(const QString &name) {
        QQuickItem *target = item(name);
        EXPECT_TRUE(target && target->isVisible()) << qPrintable(name);
        return target ? target->mapToScene(QPointF(target->width() / 2, target->height() / 2)).toPoint() : QPoint();
    }
    void click(const QString &name) {
        QTest::mouseClick(&window, Qt::LeftButton, Qt::NoModifier, centerOf(name));
        QTest::qWait(50);
    }
    QString connectedAddress() {
        return manager.device() ? manager.device()->bluetoothDevice.address().toString() : QString();
    }
};

TEST_F(MobeatzDevicesPageTest, OneTapConnectsTheTrainerOfTheRow) {
    for (const QSize &size : {QSize(952, 427), QSize(427, 952)}) {
        show(size);
        find({mine, other});
        EXPECT_EQ(QStringLiteral("Trainer wählen"), text("pageTitle"));
        EXPECT_LT(centerOf("row " + otherAddress).y(), centerOf("row " + mineAddress).y());
        EXPECT_FALSE(manager.device());

        click("row " + mineAddress);
        EXPECT_EQ(mineAddress, connectedAddress());
        EXPECT_EQ(QStringLiteral("MX-AS 1234"), text("chosenName"));
        EXPECT_EQ(QStringLiteral("Verbinde … · Adresse …00:01"), text("chosenState"));

        click(QStringLiteral("dropButton"));
        EXPECT_FALSE(manager.device());
        EXPECT_EQ(QStringLiteral("not visible"), text("chosenName"));
    }
}

TEST_F(MobeatzDevicesPageTest, MarksTheKnownOneOfTwoTrainersWithTheSameName) {
    KnownTrainers::remember(mineAddress, QStringLiteral("MX-AS 1234"), QDateTime(QDate(2026, 12, 20), QTime(17, 0)));
    show(QSize(427, 952));
    find({mine, other});
    const auto marked = [this](const QString &address) {
        QQuickItem *mark = findItem(item("row " + address), QStringLiteral("knownMark"));
        return mark && mark->isVisible();
    };
    EXPECT_TRUE(marked(mineAddress));
    EXPECT_FALSE(marked(otherAddress));
}

TEST_F(MobeatzDevicesPageTest, AKnownTrainerIsForgottenAfterAQuestion) {
    KnownTrainers::remember(mineAddress, QStringLiteral("MX-AS 1234"), QDateTime::currentDateTime());
    show(QSize(427, 952));
    find({mine, other});
    const auto hold = [this](const QString &address) {
        const QPoint finger = centerOf("row " + address);
        QTest::mousePress(&window, Qt::LeftButton, Qt::NoModifier, finger);
        QTest::qWait(1200);
        QTest::mouseRelease(&window, Qt::LeftButton, Qt::NoModifier, finger);
        QTest::qWait(50);
    };
    hold(mineAddress);
    EXPECT_FALSE(manager.device()); // no tap
    EXPECT_EQ(QStringLiteral("MX-AS 1234 vergessen?"), text("forgetQuestion"));
    if (qEnvironmentVariableIsSet("MOBEATZ_SHOTS"))
        window.grabWindow().save(qEnvironmentVariable("MOBEATZ_SHOTS") + QStringLiteral("/geraete-vergessen.png"));
    click(QStringLiteral("forgetNo"));
    EXPECT_TRUE(KnownTrainers::contains(mineAddress));
    EXPECT_EQ(QStringLiteral("not visible"), text("forgetQuestion"));
    hold(mineAddress);
    click(QStringLiteral("forgetYes"));
    EXPECT_FALSE(KnownTrainers::contains(mineAddress));
    EXPECT_FALSE(manager.device());

    app->devices()->chooseTrainer(mineAddress);
    KnownTrainers::remember(mineAddress, QStringLiteral("MX-AS 1234"), QDateTime::currentDateTime());
    app->devices()->forgetTrainer(mineAddress); // in use
    EXPECT_TRUE(KnownTrainers::contains(mineAddress));
}

TEST_F(MobeatzDevicesPageTest, TheRowUnderTheFingerIsTheOneThatConnects) {
    show(QSize(427, 952));
    find({mine, other});
    const QPoint finger = centerOf("row " + otherAddress);
    QTest::mousePress(&window, Qt::LeftButton, Qt::NoModifier, finger);
    QTest::qWait(50);
    // Meanwhile the other trainer becomes much stronger
    for (int second = 1; second <= 20; second++) {
        manager.deviceDiscovered(foundTrainer("AA:00:00:00:00:01", -30));
        app->devices()->update(nullptr, QDateTime::currentMSecsSinceEpoch() + second * 1000);
    }
    QTest::qWait(300);
    EXPECT_EQ(finger, centerOf("row " + otherAddress));
    QTest::mouseRelease(&window, Qt::LeftButton, Qt::NoModifier, finger);
    EXPECT_EQ(otherAddress, connectedAddress());
}

TEST_F(MobeatzDevicesPageTest, ATapRightAfterAMoveDoesNothing) {
    show(QSize(427, 952));
    find({mine, other});
    const QPoint first = centerOf("row " + otherAddress);
    for (int second = 1; second <= 20 && app->devices()->trainers()->addresses().constFirst() != mineAddress; second++) {
        manager.deviceDiscovered(foundTrainer("AA:00:00:00:00:01", -30));
        app->devices()->update(nullptr, QDateTime::currentMSecsSinceEpoch() + second * 1000);
    }
    ASSERT_EQ(mineAddress, app->devices()->trainers()->addresses().constFirst());
    QTest::mouseClick(&window, Qt::LeftButton, Qt::NoModifier, first);
    EXPECT_FALSE(manager.device());
    settle();
    QTest::mouseClick(&window, Qt::LeftButton, Qt::NoModifier, first);
    EXPECT_EQ(mineAddress, connectedAddress());
}

TEST_F(MobeatzDevicesPageTest, ChoosesTheBeltTheSameWay) {
    show(QSize(952, 427));
    find({mine, belt});
    click(QStringLiteral("beltsTab"));
    EXPECT_EQ(QStringLiteral("Pulsgurt wählen"), text("pageTitle"));
    click("row " + belt.address().toString());
    EXPECT_EQ(belt.address().toString(), app->devices()->beltAddress());
    EXPECT_EQ(belt.name(), text("chosenName"));
    click(QStringLiteral("dropButton"));
    EXPECT_EQ(QString(), app->devices()->beltName());
}

TEST_F(MobeatzDevicesPageTest, SwitchesTheAutomaticConnection) {
    show(QSize(427, 952));
    EXPECT_EQ(QStringLiteral("Bekannte automatisch verbinden: aus"), text("automaticButton"));
    click(QStringLiteral("automaticButton"));
    EXPECT_EQ(QStringLiteral("Bekannte automatisch verbinden: an"), text("automaticButton"));
    EXPECT_TRUE(app->devices()->automatic());
}

TEST_F(MobeatzDevicesPageTest, ExplainsWhyNothingIsShown) {
    show(QSize(427, 952));
    DeviceSelection *devices = app->devices();
    devices->setOpen(true);
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    const auto hintFor = [&](const QString &problem, qint64 time) {
        devices->problemOfPhone = [problem] { return problem; };
        devices->update(nullptr, time);
        return text("hint");
    };
    EXPECT_TRUE(hintFor(QStringLiteral("bluetooth"), now).startsWith(QStringLiteral("Bluetooth ist ausgeschaltet")));
    EXPECT_EQ(QStringLiteral("Bluetooth einschalten"), text("solveButton"));
    EXPECT_TRUE(hintFor(QStringLiteral("permission"), now).contains(QStringLiteral("darf nicht")));
    EXPECT_EQ(QStringLiteral("Berechtigung erteilen"), text("solveButton"));
    EXPECT_EQ(QStringLiteral("Suche läuft …"), hintFor(QString(), now));
    EXPECT_EQ(QStringLiteral("not visible"), text("solveButton"));
    EXPECT_TRUE(hintFor(QString(), now + 20000).startsWith(QStringLiteral("Kein Trainer gefunden")));
}

TEST_F(MobeatzDevicesPageTest, TheTrainingLeadsToTheLists) {
    StaticTrainer trainer(150, 130, 60, 8);
    trainer.bluetoothDevice = mine;
    trainer.setSeconds(100);
    LiveState live;
    live.update(&trainer);
    for (const QSize &size : {QSize(952, 427), QSize(427, 952)}) {
        QQmlComponent component(&engine, QUrl(QStringLiteral("qrc:/mobeatz/qml/LiveFrame.qml")));
        page.reset(qobject_cast<QQuickItem *>(
            component.createWithInitialProperties({{QStringLiteral("live"), QVariant::fromValue(&live)}})));
        ASSERT_TRUE(page) << qPrintable(component.errorString());
        window.resize(size);
        page->setParentItem(window.contentItem());
        page->setSize(size);
        window.show();
        ASSERT_TRUE(QTest::qWaitForWindowExposed(&window));
        QSignalSpy clicked(page.data(), SIGNAL(devicesClicked()));
        click(QStringLiteral("moreButton"));
        QTest::qWait(50);
        click(QStringLiteral("devicesButton"));
        EXPECT_EQ(1, clicked.count());
    }
    EXPECT_TRUE(Screenshot().save(QUrl(QStringLiteral("qrc:/mobeatz/qml/LiveFrame.qml")), "training-geraete",
                                  {{QStringLiteral("live"), QVariant::fromValue(&live)}}));
    trainer.online = false;
    live.update(&trainer);
    EXPECT_TRUE(Screenshot().save(QUrl(QStringLiteral("qrc:/mobeatz/qml/LiveFrame.qml")), "training-unterbrochen",
                                  {{QStringLiteral("live"), QVariant::fromValue(&live)}}));
}

namespace {
// QZ takes this name for a treadmill
const QBluetoothDeviceInfo unclear = foundTrainer("AA:00:00:00:00:03", -60, "HORIZON 1");
/** Connected, and sends the data of an elliptical. */
class UnclearTrainer : public horizontreadmill {
  public:
    UnclearTrainer() : horizontreadmill(false, false) {
        bluetoothDevice = unclear;
        rawRecorder.setReplaying();
        HorizonTreadmillHeartRateTestAccess::feed(*this, QByteArray::fromHex("88 01 00 20 03 6e 00 6e 00 0c 00 94 00 00"));
    }
    void setSeconds(int seconds) { elapsed.setValue(seconds); }
};
} // namespace

TEST_F(MobeatzDevicesPageTest, TheDriverIsChosenForTheTrainer) {
    for (const QSize &size : {QSize(952, 427), QSize(427, 952)}) {
        show(size);
        EXPECT_EQ(QStringLiteral("not visible"), text("driverText"));
        find({unclear});
        click("row " + unclear.address().toString());
        EXPECT_TRUE(item(QStringLiteral("driver_automatik"))->property("selected").toBool());
        EXPECT_TRUE(text("driverText").contains(QStringLiteral("Namen")));

        click(QStringLiteral("driver_crosstrainer"));
        EXPECT_TRUE(item(QStringLiteral("driver_crosstrainer"))->property("selected").toBool());
        EXPECT_FALSE(item(QStringLiteral("driver_automatik"))->property("selected").toBool());
        EXPECT_EQ(TrainerDriver::crossTrainer, TrainerDriver::choice(unclear.address(), unclear.name()).driver);
        for (const QString &driver : {TrainerDriver::treadmill, TrainerDriver::cycling}) {
            click(QStringLiteral("driver_") + driver);
            EXPECT_EQ(driver, TrainerDriver::choice(unclear.address(), unclear.name()).driver);
        }
        click(QStringLiteral("driver_automatik"));
        app->devices()->releaseTrainer();
    }
}

TEST_F(MobeatzDevicesPageTest, TheDriverIsChosenDuringATraining) {
    show(QSize(427, 952));
    find({unclear});
    app->devices()->chooseTrainer(unclear.address().toString());
    TrainerDriver::choose(unclear.address(), unclear.name(), TrainerDriver::treadmill);
    UnclearTrainer trainer;
    trainer.setSeconds(100);
    // Instead of the timer, which knows only the devices of bluetooth. No event loop in between
    app->live()->update(&trainer);
    page->setProperty("devicesOpen", true);
    EXPECT_TRUE(text("driverText").contains(QStringLiteral("das Training läuft weiter")));
    QMetaObject::invokeMethod(item(QStringLiteral("driver_crosstrainer")), "clicked");
    EXPECT_EQ(TrainerDriver::crossTrainer, TrainerDriver::choice(unclear.address(), unclear.name()).driver);
    ASSERT_TRUE(manager.device());
    EXPECT_EQ(QStringLiteral("ypooelliptical"), QString::fromLatin1(manager.device()->metaObject()->className()));
}

TEST_F(MobeatzDevicesPageTest, TheChoiceOfTheDriverIsPictured) {
    const QUrl url(QStringLiteral("qrc:/mobeatz/qml/DevicesPage.qml"));
    // Not the one of the app: its timer knows only the devices of bluetooth
    DeviceSelection devices(&manager);
    manager.deviceDiscovered(unclear);
    manager.deviceDiscovered(mine);
    devices.chooseTrainer(unclear.address().toString());
    QVariantMap properties{{QStringLiteral("devices"), QVariant::fromValue(&devices)}, {QStringLiteral("connected"), true}, {QStringLiteral("canClose"), true}};
    EXPECT_TRUE(Screenshot().save(url, "geraeteart-automatik", properties));
    TrainerDriver::crossTrainerDataSeen(unclear.address(), unclear.name());
    EXPECT_TRUE(Screenshot().save(url, "geraeteart-automatik-erkannt", properties));
    TrainerDriver::choose(QBluetoothAddress(QStringLiteral("AA:00:00:00:00:09")), QStringLiteral("HORIZON 2"), TrainerDriver::cycling);
    EXPECT_TRUE(Screenshot().save(url, "geraeteart-baugleich", properties));
    devices.setTraining(true);
    devices.chooseDriver(TrainerDriver::crossTrainer);
    EXPECT_TRUE(Screenshot().save(url, "geraeteart-im-training", properties));
}

TEST_F(MobeatzDevicesPageTest, TellsThatTheServicesOfTheTrainerAreStored) {
    QTemporaryDir recordings;
    TrainerServices services;
    StaticTrainer trainer(100, 120, 60, 8);
    trainer.bluetoothDevice = mine;
    // Not the one of the app: its timer knows only the devices of bluetooth
    DeviceSelection devices(&manager);
    manager.deviceDiscovered(mine);
    devices.chooseTrainer(mineAddress);
    const auto line = [&](const char *picture) {
        RawRecorder::waitForWrites();
        devices.update(&trainer, QDateTime::currentMSecsSinceEpoch());
        QVariantMap properties{{QStringLiteral("devices"), QVariant::fromValue(&devices)}, {QStringLiteral("connected"), true}, {QStringLiteral("canClose"), true}};
        EXPECT_TRUE(Screenshot().save(QUrl(QStringLiteral("qrc:/mobeatz/qml/DevicesPage.qml")), picture, properties));
        QQmlComponent component(&engine, QUrl(QStringLiteral("qrc:/mobeatz/qml/DevicesPage.qml")));
        page.reset(qobject_cast<QQuickItem *>(component.createWithInitialProperties(properties)));
        page->setParentItem(window.contentItem());
        page->setSize(QSize(427, 952));
        window.resize(427, 952);
        window.show();
        EXPECT_TRUE(QTest::qWaitForWindowExposed(&window));
        return text("deviceReport");
    };
    EXPECT_EQ(QStringLiteral("not visible"), line("geraetebericht-keiner"));
    trainer.rawRecorder.services({}, services.all());
    services.readAll();
    EXPECT_EQ(QStringLiteral("Kein Gerätebericht. Dafür muss die Rohaufzeichnung eingeschaltet sein."), line("geraetebericht-aus"));
    RawRecorder::setFolder(recordings.path());
    trainer.rawRecorder.packet(QBluetoothUuid(quint16(0x2ACE)), QByteArray(1, 0));
    trainer.rawRecorder.paused(true); // written at once
    EXPECT_EQ(QStringLiteral("Gerätebericht gespeichert: 3 Dienste"), line("geraetebericht"));
    RawRecorder::setFolder(QString());
    page.reset();
}

TEST_F(MobeatzDevicesPageTest, IsPictured) {
    const QUrl url(QStringLiteral("qrc:/mobeatz/qml/DevicesPage.qml"));
    QVariantMap properties{{QStringLiteral("devices"), QVariant::fromValue(app->devices())}};
    app->devices()->setOpen(true);
    EXPECT_TRUE(Screenshot().save(url, "geraete-suche", properties));

    KnownTrainers::remember(mineAddress, QStringLiteral("MX-AS 1234"), QDateTime(QDate(2026, 12, 20), QTime(17, 0)));
    find({mine, other, foundTrainer("AA:00:00:00:00:03", -84, "MX-TM 0815"), belt, foundBelt("BB:00:00:00:00:02", -80, "HRM-Dual:4711")});
    EXPECT_TRUE(Screenshot().save(url, "geraete-trainer", properties));

    app->devices()->chooseTrainer(mineAddress);
    app->devices()->chooseBelt(belt.address().toString());
    EXPECT_TRUE(Screenshot().save(url, "geraete-verbinde", properties));
    properties.insert(QStringLiteral("belts"), true);
    properties.insert(QStringLiteral("connected"), true);
    properties.insert(QStringLiteral("canClose"), true);
    EXPECT_TRUE(Screenshot().save(url, "geraete-gurt", properties));

    app->devices()->releaseTrainer();
    properties.clear();
    properties.insert(QStringLiteral("devices"), QVariant::fromValue(app->devices()));
    app->devices()->problemOfPhone = [] { return QStringLiteral("bluetooth"); };
    app->devices()->update(nullptr, QDateTime::currentMSecsSinceEpoch() + 60000);
    EXPECT_TRUE(Screenshot().save(url, "geraete-bluetooth-aus", properties));
    app->devices()->problemOfPhone = [] { return QString(); };
    app->devices()->update(nullptr, QDateTime::currentMSecsSinceEpoch() + 61000);
    app->devices()->update(nullptr, QDateTime::currentMSecsSinceEpoch() + 90000);
    EXPECT_TRUE(Screenshot().save(url, "geraete-nichts-gefunden", properties));
}
