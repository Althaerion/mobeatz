#include "announcements.h"
#include "plantraining.h"
#include "screenshot.h"
#include "shell.h"
#include "standardtest.h"
#include "statictrainer.h"

#include <QDir>
#include <QFile>
#include <memory>

namespace {

/** What a phone would have said. */
struct Speaker : AnnouncementOutput {
    QStringList said;
    int stops = 0;
    bool speaking = false; // until the end of the test, nothing ends by itself here
    Loudness loudness;
    void play(const Announcement &announcement, const Loudness &how) override {
        loudness = how;
        said.append(announcement.files.isEmpty() ? QStringLiteral("(") + announcement.sentence + QStringLiteral(")")
                                                 : announcement.files.join(QLatin1Char('+')));
        speaking = true;
    }
    void stop() override {
        stops++;
        speaking = false;
    }
};

/** To read in a failure. */
std::string lines(const QStringList &all) { return all.join(QLatin1Char('\n')).toStdString(); }

constexpr auto Zone = PlanSection::Zone;
constexpr auto Power = PlanSection::Power;
constexpr auto Resistance = PlanSection::Resistance;
constexpr auto Cadence = PlanSection::Cadence;

class MobeatzAnnouncementsTest : public PlanTraining {
  protected:
    Announcements announcements{live};
    Speaker *speaker = new Speaker;
    QStringList heard; // with the second of the plan

    MobeatzAnnouncementsTest() {
        announcements.setOutput(speaker);
        switchOn(true);
    }
    void switchOn(bool on) { settings.qsettings.setValue(QStringLiteral("mobeatz/functions/announcements"), on); }
    void train(int seconds) {
        for (int i = 0; i < seconds; i++) {
            run(1);
            const int before = speaker->said.size();
            announcements.update();
            announcements.update(); // comes some times a second
            for (int j = before; j < speaker->said.size(); j++)
                heard.append(QStringLiteral("%1 %2").arg(clock + i + 1).arg(speaker->said.at(j)));
        }
        clock += seconds;
    }
    /** What was heard since the last call. */
    QStringList take() {
        const QStringList all = heard;
        heard.clear();
        return all;
    }
    int clock = 0;
};

} // namespace

// ---- The recordings

TEST_F(MobeatzAnnouncementsTest, ListFilesAndCodeKnowTheSameRecordings) {
    QFile list(QStringLiteral(":/mobeatz/ansagen/saetze.csv"));
    ASSERT_TRUE(list.open(QFile::ReadOnly));
    QStringList listed;
    for (const QByteArray &line : list.readAll().split('\n').mid(1))
        if (!line.isEmpty())
            listed.append(QString::fromUtf8(line.split(';').constFirst()));
    listed.sort();
    EXPECT_EQ(166, listed.size());

    QStringList files;
    const QDir folder(QStringLiteral("../src/android/assets/mobeatz/ansagen"));
    for (const QFileInfo &file : folder.entryInfoList({QStringLiteral("*.mp3")}, QDir::Files, QDir::Name)) {
        EXPECT_GT(file.size(), 5000) << qPrintable(file.fileName());
        files.append(file.completeBaseName());
    }
    files.sort();
    EXPECT_EQ(lines(listed), lines(files));

    // All the code can ask for
    QSet<QString> used;
    const auto use = [&used](const QStringList &names) { for (const QString &name : names) used.insert(name); };
    for (const PlanSection::Kind kind : {Zone, Power, Resistance, Cadence})
        for (int value = 1; value <= PlanSection::maximum(kind); value++)
            use(Announcement::of(section(60, kind, value)).files);
    for (int seconds = 1; seconds <= 7200; seconds++)
        use(Announcement::of(section(seconds, Zone, 1)).files);
    for (int i = 0; i < 6; i++) {
        load({{1, {section(120, Zone, 1), section(180, Zone, 2)}}});
        begin();
        train(310);
        QMetaObject::invokeMethod(live.targetTime(), "fiveMinutesLeft");
    }
    for (const QString &said : speaker->said)
        use(said.split(QLatin1Char('+')));
    QStringList all = used.values();
    all.sort();
    EXPECT_EQ(lines(listed), lines(all));
}

TEST_F(MobeatzAnnouncementsTest, WithoutARecordingForAPartThePhoneSaysTheWholeSentence) {
    const auto sentence = [](int seconds, PlanSection::Kind kind, int value) {
        const Announcement announcement = Announcement::of(section(seconds, kind, value));
        EXPECT_EQ(QStringList(), announcement.files);
        return announcement.sentence;
    };
    EXPECT_EQ(QStringLiteral("Jetzt 155 Watt! 3 Minuten lang."), sentence(180, Power, 155));
    EXPECT_EQ(QStringLiteral("Jetzt Stufe 35! Eine Minute lang."), sentence(60, Resistance, 35));
    EXPECT_EQ(QStringLiteral("Jetzt 78 Umdrehungen pro Minute! 45 Sekunden lang."), sentence(45, Cadence, 78));
    EXPECT_EQ(QStringLiteral("Jetzt Zone 2! 7 Minuten und 35 Sekunden lang."), sentence(455, Zone, 2));
    EXPECT_EQ(QStringLiteral("Jetzt Zone 2! Eine Minute und eine Sekunde lang."), sentence(61, Zone, 2));
    EXPECT_EQ(QStringLiteral("Jetzt Zone 2! Eine Stunde und 5 Minuten lang."), sentence(3900, Zone, 2));
    EXPECT_EQ(QStringLiteral("Jetzt Zone 2! 2 Stunden lang."), sentence(7200, Zone, 2));
}

// ---- With a plan

TEST_F(MobeatzAnnouncementsTest, TellsTheSectionsTheHalfAndTheEndOfAPlan) {
    load({{1, {section(60, Zone, 1), section(180, Resistance, 12), section(60, Zone, 1)}}});
    begin();
    train(320);
    EXPECT_EQ(lines({"1 zone-1+dauer-60s", "50 vorwarnung-1", "61 stufe-12+dauer-180s", "150 haelfte-1",
                           "230 vorwarnung-2", "241 zone-1+dauer-60s+letzter-1", "301 geschafft-1"}),
              lines(take()));
}

TEST_F(MobeatzAnnouncementsTest, IsSilentUnlessSwitchedOn) {
    switchOn(false);
    load({{1, {section(60, Zone, 1), section(60, Zone, 2)}}});
    begin();
    train(80);
    EXPECT_EQ("", lines(take()));
    switchOn(true);
    train(61);
    EXPECT_EQ(lines({"121 geschafft-1"}), lines(take())) << "what is over is not made up for";
}

TEST_F(MobeatzAnnouncementsTest, SwitchingOffEndsTheCurrentOne) {
    load({{1, {section(60, Zone, 1)}}});
    begin();
    train(2);
    EXPECT_TRUE(speaker->speaking);
    switchOn(false);
    train(1);
    EXPECT_FALSE(speaker->speaking);
}

TEST_F(MobeatzAnnouncementsTest, AShortSectionHasNoWarning) {
    load({{1, {section(19, Zone, 1), section(20, Zone, 2), section(5, Zone, 3), section(200, Zone, 1)}}});
    begin();
    train(50);
    EXPECT_EQ(lines({"1 (Jetzt Zone 1! 19 Sekunden lang.)", "20 zone-2+dauer-20s", "29 vorwarnung-1",
                           "40 (Jetzt Zone 3! 5 Sekunden lang.)",
                           "45 (Jetzt Zone 1! 3 Minuten und 20 Sekunden lang. Letzter Abschnitt, gleich hast du es geschafft!)"}),
              lines(take()));
}

TEST_F(MobeatzAnnouncementsTest, ASinglePartIsNotCalledTheLastOne) {
    load({{1, {section(60, Zone, 1)}}});
    begin();
    train(5);
    EXPECT_EQ(lines({"1 zone-1+dauer-60s"}), lines(take()));
}

TEST_F(MobeatzAnnouncementsTest, TheHalfKeepsAwayFromChanges) {
    const auto half = [](const QVector<PlanSection> &sections) { return Announcements::halfOf(sections); };
    EXPECT_EQ(1200, half({section(2400, Zone, 1)}));
    EXPECT_EQ(300, half({section(285, Zone, 1), section(315, Zone, 2)})) << "15 s are enough";
    EXPECT_EQ(301, half({section(286, Zone, 1), section(314, Zone, 2)}));
    EXPECT_EQ(315, half({section(300, Zone, 1), section(300, Zone, 2)}));
    EXPECT_EQ(325, half({section(310, Zone, 1), section(290, Zone, 2)})) << "never before the half";
    EXPECT_EQ(0, half({section(60, Zone, 1), section(60, Zone, 2)})) << "too late for so short a plan";
    QVector<PlanSection> interval;
    for (int i = 0; i < 40; i++)
        interval.append(section(20, Zone, 1 + i % 2));
    EXPECT_EQ(0, half(interval)) << "no room anywhere";
    // the delivered one: its half is a change
    EXPECT_EQ(915, half(TrainingPlan::builtins().at(1).sections()));
}

TEST_F(MobeatzAnnouncementsTest, SkippingTellsOnlyTheNewSection) {
    load({{1, {section(300, Zone, 1), section(100, Zone, 2), section(150, Zone, 3)}}});
    begin();
    train(100);
    EXPECT_EQ(1, take().size());
    plan.skip();
    train(3);
    ASSERT_EQ(1, heard.size()) << qPrintable(heard.join(", ")); // not the half, not the warning
    EXPECT_TRUE(take().first().contains("Zone 2")) << qPrintable(speaker->said.value(speaker->said.size() - 1));
    plan.skip();
    train(20);
    ASSERT_EQ(1, heard.size()) << qPrintable(heard.join(", "));
    EXPECT_TRUE(take().first().contains("zone-3")) << qPrintable(speaker->said.value(speaker->said.size() - 1));
}

TEST_F(MobeatzAnnouncementsTest, APauseEndsTheCurrentOneAndNothingIsRepeated) {
    load({{1, {section(60, Zone, 1), section(60, Zone, 2)}}});
    begin();
    train(61);
    EXPECT_EQ(3, take().size());
    trainer->setPaused(true);
    live.update(trainer);
    announcements.update();
    EXPECT_FALSE(speaker->speaking);
    const int stops = speaker->stops;
    live.update(trainer);
    announcements.update();
    EXPECT_EQ(stops, speaker->stops) << "a sample may be heard in the pause";
    trainer->setPaused(false);
    train(5);
    EXPECT_EQ("", lines(take()));
}

TEST_F(MobeatzAnnouncementsTest, AbortingEndsTheCurrentOneWithoutAnEnd) {
    load({{1, {section(60, Zone, 1), section(60, Zone, 2)}}});
    begin();
    train(61);
    take();
    plan.abort();
    EXPECT_FALSE(speaker->speaking);
    train(80);
    EXPECT_EQ("", lines(take()));
}

TEST_F(MobeatzAnnouncementsTest, TheEndOfTheTrainingInThePlanIsNoEndOfThePlan) {
    load({{1, {section(60, Zone, 1), section(60, Zone, 2)}}});
    begin();
    train(61);
    take();
    trainer->setPaused(true); // homeform::Stop()
    program.reset();
    live.update(trainer);
    announcements.update();
    EXPECT_FALSE(plan.active());
    EXPECT_FALSE(speaker->speaking);
    EXPECT_EQ("zone-2+dauer-60s+letzter-1", speaker->said.value(speaker->said.size() - 1));
}

// The plan goes on while the connection is lost, and when the app sleeps it catches up afterwards
TEST_F(MobeatzAnnouncementsTest, InAGapThePlanIsHeardAndAfterASleepNothingThatIsNoLongerTrue) {
    StaticTrainer lost(150, 120, 60, 7);
    int seconds = 0;
    const auto pass = [&](int count, bool online) {
        lost.online = online;
        for (int i = 0; i < count; i++) {
            lost.setSeconds(++seconds);
            trainer->advance(1);
            program->enabled = false; // see PlanTraining::run()
            program->scheduler();
            program->enabled = true;
            program->scheduler();
            live.update(&lost);
            announcements.update();
        }
    };
    const auto sleep = [&](int count) {
        seconds += count;
        program->increaseElapsedTime(count);
    };
    load({{1, {section(60, Zone, 1), section(120, Zone, 2), section(60, Zone, 3)}}});
    begin();
    pass(45, true);
    sleep(45);
    pass(5, true);
    EXPECT_EQ(lines({"zone-1+dauer-60s", "zone-2"}), lines(speaker->said)) << "not two minutes any more";
    speaker->said.clear();
    pass(75, true); // to 170
    pass(12, false);
    pass(5, true);
    EXPECT_EQ("zone-3+dauer-60s+letzter-1", speaker->said.constLast().toStdString()) << "just begun";
    speaker->said.clear();
    pass(80, false);
    EXPECT_TRUE(plan.finished());
    pass(10, true);
    EXPECT_EQ(lines({"geschafft-1"}), lines(speaker->said));
}

TEST_F(MobeatzAnnouncementsTest, EachPlanBeginsAnew) {
    load({{1, {section(60, Zone, 1), section(60, Zone, 2)}}});
    begin();
    train(10);
    take();
    load({{1, {section(60, Zone, 3), section(60, Zone, 2)}}});
    EXPECT_FALSE(speaker->speaking);
    train(5);
    ASSERT_EQ(1, heard.size());
    EXPECT_TRUE(take().first().endsWith("zone-3+dauer-60s"));
}

TEST_F(MobeatzAnnouncementsTest, TheScoredPartOfTheStandardtestIsNotCheeredOn) {
    ASSERT_TRUE(plan.load(StandardTest::plan(12)));
    begin();
    train(1810);
    EXPECT_EQ(lines({"1 stufe-7+dauer-300s", "290 vorwarnung-1", "301 stufe-12+dauer-1200s", "900 haelfte-1",
                           "1490 vorwarnung-2", "1501 stufe-7+dauer-300s+letzter-1", "1801 geschafft-1"}),
              lines(take()));
}

TEST_F(MobeatzAnnouncementsTest, NeverSaysTheSameVariantTwiceInARowAlsoAfterAStartOfTheApp) {
    QStringList ends;
    for (int i = 0; i < 4; i++) {
        Announcements started(live);
        Speaker *own = new Speaker;
        started.setOutput(own);
        load({{1, {section(30, Zone, 1)}}});
        begin();
        for (int j = 0; j < 35; j++) {
            run(1);
            started.update();
        }
        ends.append(own->said.value(own->said.size() - 1));
    }
    EXPECT_EQ(lines({"geschafft-1", "geschafft-2", "geschafft-3", "geschafft-1"}), lines(ends));
}

// ---- With a Zielzeit

TEST_F(MobeatzAnnouncementsTest, TellsTheMarksOfAZielzeit) {
    trainer->setPaused(false);
    live.targetTime()->choose(20);
    for (int i = 0; i < 1300; i++) {
        trainer->advance(1);
        live.update(trainer);
        announcements.update();
    }
    EXPECT_EQ(lines({"haelfte-1", "fuenf-minuten-1", "geschafft-1"}), lines(speaker->said));
}

TEST_F(MobeatzAnnouncementsTest, ALostConnectionEndsTheCurrentOneAndNothingIsRepeated) {
    auto lost = std::make_unique<StaticTrainer>(150, 120, 60, 7);
    live.targetTime()->choose(15);
    int seconds = 0;
    const auto pedal = [&](int count) {
        for (int i = 0; i < count; i++) {
            lost->setSeconds(++seconds);
            live.update(lost.get());
            announcements.update();
        }
    };
    pedal(450);
    EXPECT_EQ(lines({"haelfte-1"}), lines(speaker->said));
    lost->online = false;
    live.update(lost.get());
    announcements.update();
    EXPECT_FALSE(speaker->speaking);
    lost = std::make_unique<StaticTrainer>(150, 120, 60, 7);
    seconds = 0;
    pedal(100);
    EXPECT_EQ(1, speaker->said.size());
}

// ---- To listen to

TEST_F(MobeatzAnnouncementsTest, ASampleIsHeardAlsoWithoutTheFunctionAndATraining) {
    switchOn(false);
    announcements.update();
    announcements.playSample();
    announcements.update();
    EXPECT_TRUE(speaker->speaking);
    announcements.playSample();
    announcements.playSample();
    announcements.playSample();
    EXPECT_EQ(lines({"stufe-12+dauer-180s", "vorwarnung-1", "geschafft-1", "stufe-12+dauer-180s"}), lines(speaker->said));
}

// ---- The page

class MobeatzAnnouncementsPageTest : public testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("MobeatzAnnouncementsPage")};
    bluetooth manager{false, QString(), true, true, 200, true, false, 4, 1.0, false};
    QScopedPointer<MobeatzApp> app;
    Speaker *speaker = new Speaker;

    MobeatzAnnouncementsPageTest() {
        settings.qsettings.clear();
        settings.qsettings.setValue(QStringLiteral("mobeatz/wizard_done"), true);
        settings.qsettings.sync();
        settings.activate();
        manager.homeformLoaded = true;
    }
    void open() {
        app.reset(new MobeatzApp(&manager));
        app->announcements()->setOutput(speaker);
    }
};

TEST_F(MobeatzAnnouncementsPageTest, SettingsLeadToTheSwitchAndTheSample) {
    open();
    Shell shell(*app, QSize(427, 952));
    EXPECT_FALSE(shell["announcementsPage"]);
    shell.click("menuButton");
    shell.click("menu_settings");
    shell.click("announcementsButton");
    ASSERT_TRUE(shell["announcementsPage"]);
    EXPECT_FALSE(shell["voiceReplacedCard"]->isVisible());
    shell.click("sampleButton");
    EXPECT_EQ("stufe-12+dauer-180s", lines(speaker->said));
    shell.click("announcementsSwitch");
    EXPECT_TRUE(AppFunctions::isOn("announcements"));
    EXPECT_TRUE(AppFunctions::isOn("history")) << "the others stay";
    EXPECT_TRUE(shell["announcementsSwitch"]->property("checked").toBool());
    shell.click("announcementsSwitch");
    EXPECT_FALSE(AppFunctions::isOn("announcements"));
    EXPECT_TRUE(AppFunctions::isOn("history"));
}

// In the first test on the trainer nobody heard anything and nobody knew why
TEST_F(MobeatzAnnouncementsPageTest, SaysClearlyThatWithoutPlanAndTargetTimeNothingIsSaid) {
    open();
    for (const QSize &size : {QSize(952, 427), QSize(427, 952)}) {
        Shell shell(*app, size);
        shell.click("menuButton");
        shell.click("menu_settings");
        shell.click("announcementsButton");
        QTest::qWait(50);
        QQuickItem *note = shell["silentNote"];
        ASSERT_TRUE(note && note->isVisible());
        for (const char *word : {"Vorgabe", "Zielzeit", "stumm"})
            EXPECT_TRUE(shell.text("silentNote").contains(QLatin1String(word))) << word;
        EXPECT_LE(note->mapToScene(QPointF(0, note->height())).y(), size.height()) << "seen without scrolling " << size.width();
    }
}

TEST_F(MobeatzAnnouncementsTest, AQuieterVoiceMakesTheMusicQuieterToo) {
    EXPECT_EQ(70, Announcements::volume()) << "quieter than the recordings are";
    double before = 0;
    for (int volume = 10; volume <= 100; volume += 10) {
        const Loudness loudness = Loudness::of(volume);
        EXPECT_GT(loudness.voice, before);
        EXPECT_EQ(volume <= 60, loudness.lowMusic) << volume;
        before = loudness.voice;
    }
    EXPECT_EQ(1, before);
    EXPECT_NEAR(0.5, Loudness::of(70).voice, 0.01);
}

TEST_F(MobeatzAnnouncementsPageTest, TheVolumeIsHeardWhenTheFingerLeavesAndStays) {
    open();
    Shell shell(*app, QSize(427, 952));
    shell.click("menuButton");
    shell.click("menu_settings");
    shell.click("announcementsButton");
    QQuickItem *slider = shell["volumeSlider"];
    ASSERT_TRUE(slider);
    EXPECT_EQ(70, slider->property("value").toInt());
    shell.click("volumeSlider"); // in the middle
    EXPECT_EQ(1, speaker->said.size());
    const int volume = Announcements::volume();
    EXPECT_TRUE(volume == 50 || volume == 60) << volume;
    EXPECT_EQ(volume, slider->property("value").toInt());
    EXPECT_TRUE(speaker->loudness.lowMusic);
    EXPECT_DOUBLE_EQ(Loudness::of(volume).voice, speaker->loudness.voice);
    shell.click("volumeSlider");
    EXPECT_EQ(1, speaker->said.size()) << "nothing changed";
    app->announcements()->setVolume(100);
    EXPECT_EQ(100, slider->property("value").toInt());
    app->announcements()->playSample();
    EXPECT_FALSE(speaker->loudness.lowMusic);
    EXPECT_EQ(1, speaker->loudness.voice);
}

TEST_F(MobeatzAnnouncementsPageTest, SaysThatWithoutTheServiceTheyMayBeMissingBehindOtherApps) {
    open();
    for (const bool on : {true, false}) {
        settings.qsettings.setValue(QZSettings::android_notification_v2, on);
        settings.qsettings.sync();
        Shell shell(*app, QSize(427, 952));
        shell.click("menuButton");
        shell.click("menu_settings");
        shell.click("announcementsButton");
        ASSERT_TRUE(shell["serviceNote"]);
        EXPECT_EQ(!on, shell["serviceNote"]->isVisible());
    }
}

TEST_F(MobeatzAnnouncementsPageTest, WhoUsedTheVoiceOfQzSeesOnceWhatReplacesIt) {
    settings.qsettings.setValue(QStringLiteral("mobeatz/functions/speech"), true);
    settings.qsettings.setValue(QZSettings::tts_enabled, true);
    open();
    {
        Shell shell(*app, QSize(427, 952));
        ASSERT_TRUE(QTest::qWaitFor([&] { return shell["announcementsPage"] != nullptr; }, 1000));
        EXPECT_TRUE(shell["voiceReplacedCard"]->isVisible());
        EXPECT_FALSE(shell["announcementsSwitch"]->property("checked").toBool());
        shell.click("closeButton");
        EXPECT_FALSE(app->functions()->voiceReplaced());
    }
    Shell shell(*app, QSize(427, 952));
    EXPECT_FALSE(shell["announcementsPage"]);
}

TEST_F(MobeatzAnnouncementsPageTest, IsPictured) {
    settings.qsettings.setValue(QStringLiteral("mobeatz/functions/speech"), true);
    open();
    Screenshot screenshot;
    const QVariantMap properties{{"app", QVariant::fromValue(app.data())}};
    EXPECT_TRUE(screenshot.save(QUrl("qrc:/mobeatz/qml/AnnouncementsPage.qml"), "ansagen-neu", properties));
    app->functions()->voiceReplacementSeen();
    app->functions()->switchOn("announcements");
    EXPECT_TRUE(screenshot.save(QUrl("qrc:/mobeatz/qml/AnnouncementsPage.qml"), "ansagen", properties));
    settings.qsettings.setValue(QZSettings::android_notification_v2, false);
    settings.qsettings.sync();
    EXPECT_TRUE(screenshot.save(QUrl("qrc:/mobeatz/qml/AnnouncementsPage.qml"), "ansagen-ohne-dienst", properties));
    EXPECT_TRUE(screenshot.save(QUrl("qrc:/mobeatz/qml/SettingsPage.qml"), "einstellungen-ansagen", properties));
    EXPECT_TRUE(screenshot.save(QUrl("qrc:/mobeatz/qml/WizardPage.qml"), "wizard-ansagen",
                                {{"app", QVariant::fromValue(app.data())}, {"step", 3}}));
}
