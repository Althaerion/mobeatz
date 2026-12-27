#include "Tools/testsettings.h"
#include "devices/bluetooth.h"
#include "mobeatzapp.h"
#include "screenshot.h"
#include "shell.h"
#include "simulatedbike.h"
#include "testmusic.h"

#include <gtest/gtest.h>

namespace {

/** An input that hears the same music again and again, as fast as it is asked. */
struct Loudspeaker : SoundInput {
    QString trouble;
    QString why;
    State now = Off;
    std::vector<float> music = TestMusic().play(TestMusic::Rock, 104, 12).samples;
    double heard = MusicBeat::clock() - 30; // since then, so that the test does not have to wait
    QString obstacle() const override { return trouble; }
    void start(bool) override { now = why.isEmpty() ? On : Failed; }
    QString problem() const override { return why; }
    void stop() override { now = Off; }
    State state() override { return now; }
    QVector<SoundPiece> read() override {
        QVector<SoundPiece> all;
        const int piece = TestMusic::rate / 10, pieces = int(music.size()) / piece;
        for (; heard + 0.1 < MusicBeat::clock(); heard += 0.1, m_piece = (m_piece + 1) % pieces)
            all.append({std::vector<float>(music.begin() + m_piece * piece, music.begin() + (m_piece + 1) * piece),
                        double(TestMusic::rate), heard});
        return all;
    }

  private:
    int m_piece = 0;
};

class MobeatzMusicBeatPageTest : public testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("MobeatzMusicBeatPage")};
    QScopedPointer<bluetooth> manager;
    QScopedPointer<MobeatzApp> app;
    Loudspeaker *microphone = new Loudspeaker;
    Loudspeaker *phoneSound = new Loudspeaker;

    void open(bool on) {
        settings.qsettings.clear();
        settings.qsettings.setValue(QStringLiteral("mobeatz/functions/musicBeat"), on);
        settings.qsettings.setValue(QStringLiteral("mobeatz/wizard_done"), true);
        settings.qsettings.setValue(QZSettings::virtual_device_enabled, false);
        settings.qsettings.sync();
        settings.activate();
        manager.reset(new bluetooth(false, QString(), true, true, 200, true, false, 4, 1.0, false));
        manager->homeformLoaded = true;
        app.reset(new MobeatzApp(manager.data()));
        app->live()->musicBeat()->setMicrophone(microphone);
        app->live()->musicBeat()->setPhoneSound(phoneSound);
    }
    static bool shown(const Shell &shell, const char *name) { return shell[name] && shell[name]->isVisible(); }
    static void tap(Shell &shell, double bpm) {
        QTest::qWait(300);
        QQuickItem *pad = shell["tapPad"];
        ASSERT_TRUE(pad && pad->isVisible());
        const QPoint center = pad->mapToScene(QPointF(pad->width() / 2, pad->height() / 2)).toPoint();
        const double begin = MusicBeat::clock();
        const QPointF place = pad->mapToScene(QPointF());
        for (int i = 0; i < 6; i++) {
            QTest::qWait(qMax(0, qRound((begin + i * 60 / bpm - MusicBeat::clock()) * 1000)));
            QTest::mouseClick(&shell.window, Qt::LeftButton, Qt::NoModifier, center);
        }
        QTest::qWait(50);
        EXPECT_EQ(place, pad->mapToScene(QPointF())) << "stays below the finger";
    }
};

const QSize landscape(952, 427), portrait(427, 952);

} // namespace

TEST_F(MobeatzMusicBeatPageTest, WithoutTheFunctionThereIsNoWayToIt) {
    open(false);
    Shell shell(*app, portrait);
    shell.click("menuButton");
    shell.click("menu_settings");
    EXPECT_FALSE(shown(shell, "musicBeatButton"));
}

TEST_F(MobeatzMusicBeatPageTest, TriesItAtHomeWithoutADevice) {
    open(true);
    for (const QSize &size : {portrait, landscape}) {
        Shell shell(*app, size);
        shell.click("menuButton");
        shell.click("menu_settings");
        shell.click("musicBeatButton");
        ASSERT_TRUE(shown(shell, "musicBeatPage"));
        EXPECT_EQ("–", shell.text("beatNumber"));
        EXPECT_EQ("Quelle: Mittippen", shell.text("beatSource"));
        EXPECT_TRUE(shell.text("privacyNote").contains("speichert und verschickt ihn nicht"));

        tap(shell, 104);
        EXPECT_TRUE(shown(shell, "slowButton"));
        tap(shell, 80);
        EXPECT_NEAR(80, shell.text("beatNumber").toInt(), 3);
        EXPECT_TRUE(shell.text("beatConfidence").startsWith("Sicherheit ")) << qPrintable(shell.text("beatConfidence"));
        EXPECT_TRUE(shell.text("beatCadence").startsWith("Passende Trittfrequenz: "));
        EXPECT_FALSE(shown(shell, "slowButton"));

        shell.click("microphoneButton");
        EXPECT_EQ("Quelle: Mikrofon", shell.text("beatSource"));
        EXPECT_FALSE(shown(shell, "tapPad"));
        ASSERT_TRUE(QTest::qWaitFor([&] { return shown(shell, "slowButton"); }, 10000));
        EXPECT_NEAR(52, shell.text("beatNumber").toInt(), 1) << "nobody pedals";
        EXPECT_EQ("langsam 52", shell.text("slowButton"));
        EXPECT_EQ("schnell 104", shell.text("fastButton"));
        shell.click("fastButton");
        EXPECT_NEAR(104, shell.text("beatNumber").toInt(), 1);
        shell.click("slowButton");
        EXPECT_NEAR(52, shell.text("beatNumber").toInt(), 1);
        EXPECT_NEAR(52, app->live()->musicBeat()->cadence(), 1);
        EXPECT_TRUE(shell["slowButton"]->property("selected").toBool());

        shell.click("closeButton");
        ASSERT_TRUE(QTest::qWaitFor([&] { return microphone->now == SoundInput::Off; }, 1000));
        shell.item.reset();
        app->live()->musicBeat()->update(*app->live(), nullptr);
    }
}

TEST_F(MobeatzMusicBeatPageTest, WithAHeadsetItSaysWhyThereIsOnlyTapping) {
    open(true);
    microphone->trouble = QStringLiteral("Ein Kopfhörer ist verbunden.");
    Shell shell(*app, portrait);
    shell.click("menuButton");
    shell.click("menu_settings");
    shell.click("musicBeatButton");
    EXPECT_FALSE(shown(shell, "microphoneButton"));
    EXPECT_EQ(microphone->trouble, shell.text("microphoneNote"));
    EXPECT_TRUE(shown(shell, "tapPad"));
}

TEST_F(MobeatzMusicBeatPageTest, HearsWhatThePhonePlaysInAHeadset) {
    open(true);
    microphone->trouble = QStringLiteral("Ein Kopfhörer ist verbunden.");
    for (const QSize &size : {portrait, landscape}) {
        Shell shell(*app, size);
        shell.click("menuButton");
        shell.click("menu_settings");
        shell.click("musicBeatButton");
        EXPECT_TRUE(shell.text("phoneSoundNote").contains("Mikrofon bleibt dabei aus"));
        shell.click("phoneSoundButton");
        EXPECT_EQ("Quelle: Ton des Handys", shell.text("beatSource"));
        EXPECT_TRUE(shell["phoneSoundButton"]->property("selected").toBool());
        EXPECT_FALSE(shell["tapsButton"]->property("selected").toBool());
        EXPECT_FALSE(shown(shell, "tapPad"));
        ASSERT_TRUE(QTest::qWaitFor([&] { return shown(shell, "slowButton"); }, 10000));
        EXPECT_NEAR(52, shell.text("beatNumber").toInt(), 1);
        EXPECT_EQ(SoundInput::Off, microphone->now);
        shell.click("tapsButton");
        EXPECT_EQ(SoundInput::Off, phoneSound->now);
        EXPECT_TRUE(shown(shell, "tapPad"));
    }
}

TEST_F(MobeatzMusicBeatPageTest, WhenAndroidRefusesTheSoundOneCanTapAtOnce) {
    open(true);
    phoneSound->why = QStringLiteral("Android gibt den Ton des Handys nicht frei. Tippe den Takt mit.");
    Shell shell(*app, portrait);
    shell.click("menuButton");
    shell.click("menu_settings");
    shell.click("musicBeatButton");
    shell.click("phoneSoundButton");
    ASSERT_TRUE(QTest::qWaitFor([&] { return shown(shell, "beatNotice"); }, 3000));
    EXPECT_EQ(phoneSound->why, shell.text("beatNotice"));
    EXPECT_EQ("Quelle: Mittippen", shell.text("beatSource"));
    tap(shell, 80);
    EXPECT_NEAR(80, shell.text("beatNumber").toInt(), 3);
}

TEST_F(MobeatzMusicBeatPageTest, WithoutTheSoundOfThePhoneItIsNotOffered) {
    open(true);
    phoneSound->trouble = QStringLiteral("Gibt es hier nicht.");
    Shell shell(*app, portrait);
    shell.click("menuButton");
    shell.click("menu_settings");
    shell.click("musicBeatButton");
    EXPECT_FALSE(shown(shell, "phoneSoundButton"));
    EXPECT_FALSE(shown(shell, "phoneSoundNote"));
}

TEST_F(MobeatzMusicBeatPageTest, InATrainingOnTheBikeItOpensFromMehrAndTheMicrophoneStaysOn) {
    open(true);
    app->startSimulation(true);
    auto *bike = dynamic_cast<SimulatedBike *>(manager->device());
    ASSERT_TRUE(bike);
    bike->setPaused(false);
    bike->advance(20);
    ASSERT_TRUE(QTest::qWaitFor([this] { return app->live()->running() && app->live()->seconds() > 0; }, 3000));
    Shell shell(*app, portrait);
    shell.click("moreButton");
    shell.click("musicBeatButton");
    ASSERT_TRUE(shown(shell, "musicBeatPage"));
    shell.click("microphoneButton");
    ASSERT_TRUE(QTest::qWaitFor([&] { return shown(shell, "slowButton"); }, 10000));
    shell.click("closeButton");
    QTest::qWait(500);
    EXPECT_FALSE(shown(shell, "musicBeatPage"));
    EXPECT_EQ(SoundInput::On, microphone->now);
    EXPECT_NEAR(104, app->live()->metric("musicBeat")->value(), 1);
    EXPECT_TRUE(Screenshot().save(QUrl("qrc:/mobeatz/qml/MusicBeatPage.qml"), "musiktakt-mikrofon",
                                  {{"app", QVariant::fromValue(app.data())}}, 600));
    app->live()->musicBeat()->usePhoneSound();
    EXPECT_EQ(SoundInput::Off, microphone->now);
    ASSERT_TRUE(QTest::qWaitFor([&] { return qIsFinite(app->live()->musicBeat()->bpm()); }, 10000));
    EXPECT_TRUE(Screenshot().save(QUrl("qrc:/mobeatz/qml/MusicBeatPage.qml"), "musiktakt-handyton",
                                  {{"app", QVariant::fromValue(app.data())}}, 600));
    app->stopSimulation();
    EXPECT_TRUE(QTest::qWaitFor([&] { return phoneSound->now == SoundInput::Off; }, 2000));
}

TEST_F(MobeatzMusicBeatPageTest, IsPictured) {
    open(true);
    Screenshot screenshot;
    const auto picture = [&](const char *page, const char *name) {
        EXPECT_TRUE(screenshot.save(QUrl(QStringLiteral("qrc:/mobeatz/qml/") + page), name,
                                    {{"app", QVariant::fromValue(app.data())}}, 600));
    };
    MusicBeat &music = *app->live()->musicBeat();
    picture("MusicBeatPage.qml", "musiktakt-leer");
    picture("SettingsPage.qml", "einstellungen-musiktakt");
    for (int i = 0; i < 6; i++) {
        music.tap();
        QTest::qWait(575);
    }
    picture("MusicBeatPage.qml", "musiktakt-tippen");
    microphone->trouble = QStringLiteral("Mit Kopfhörer oder Bluetooth-Lautsprecher gibt es das Mikrofon nicht. Nimm „Ton des Handys“, oder tippe den Takt mit.");
    picture("MusicBeatPage.qml", "musiktakt-kopfhoerer");
}
