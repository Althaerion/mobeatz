#include "announcements.h"
#include "plantraining.h"
#include "screenshot.h"
#include "shell.h"
#include "standardtest.h"
#include "statictrainer.h"

#include <QDir>
#include <QFile>
#include <QSignalSpy>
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
    EXPECT_EQ(227, listed.size());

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
    for (int i = 0; i < 2; i++) { // both variants
        for (const int minutes : {10, 20, 30, 40, 50, 60, 70, 80, 90, 100, 110, 120, 150, 180, 210, 240, 270, 300})
            QMetaObject::invokeMethod(live.targetTime(), "praise", Q_ARG(int, minutes));
        for (int minutes = 10; minutes <= 140; minutes += 10)
            QMetaObject::invokeMethod(live.targetTime(), "remainingTime", Q_ARG(int, minutes));
    }
    for (int levels = 1; levels <= 10; levels++) {
        announcements.sayLevel(11, 11 + levels);
        announcements.sayLevel(11, 11 - levels);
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

// ---- The level to set by hand (Halbautomatik)

TEST_F(MobeatzAnnouncementsTest, TellsDirectionNumberAndLevel) {
    announcements.sayLevel(6, 9);
    announcements.sayLevel(9, 8);
    EXPECT_EQ(lines({"hoeher-3+stufe-9", "tiefer-1+stufe-8"}), lines(speaker->said));
    speaker->said.clear();
    announcements.sayLevel(3, 16);
    announcements.sayLevel(33, 32);
    EXPECT_EQ(lines({"(13 Stufen höher! Jetzt Stufe 16!)", "(Eine Stufe tiefer! Jetzt Stufe 32!)"}), lines(speaker->said))
        << "without a recording";
}

TEST_F(MobeatzAnnouncementsTest, TheLevelToSetCanBeSwitchedOffByItself) {
    EXPECT_TRUE(announcements.tellsLevels());
    announcements.setKind("handstufe", false);
    EXPECT_FALSE(announcements.tellsLevels());
    announcements.sayLevel(6, 9);
    EXPECT_EQ("", lines(speaker->said));
    announcements.playExample("handstufe");
    EXPECT_EQ("hoeher-3+stufe-9", lines(speaker->said));
    announcements.setKind("handstufe", true);
    switchOn(false);
    EXPECT_FALSE(announcements.tellsLevels());
    announcements.sayLevel(6, 9);
    EXPECT_EQ(1, speaker->said.size());
}

TEST_F(MobeatzAnnouncementsTest, TellsThatItSpeaksAboutSomethingElse) {
    QSignalSpy others(&announcements, &Announcements::otherSaid);
    announcements.sayLevel(6, 9);
    EXPECT_EQ(0, others.count());
    QMetaObject::invokeMethod(live.targetTime(), "praise", Q_ARG(int, 10));
    EXPECT_EQ(1, others.count());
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

// ---- Between the marks

namespace {
/** The trainer of a free training, its clock second by second. */
class MobeatzTimesTest : public MobeatzAnnouncementsTest {
  protected:
    std::unique_ptr<StaticTrainer> pedalled = std::make_unique<StaticTrainer>(150, 120, 60, 7);
    int seconds = 0;
    QStringList said; // with the minute of the training, without the variant
    int total = 0;

    void second() {
        pedalled->setSeconds(++seconds);
        total++;
        live.update(pedalled.get());
        announcements.update();
        for (; said.size() < speaker->said.size();) {
            const QString file = speaker->said.at(said.size());
            const QString time = total % 60 ? QString::number(total / 60.0) : QString::number(total / 60);
            said.append(time + QLatin1Char(' ') + file.left(file.lastIndexOf(QLatin1Char('-'))));
        }
    }
    void until(int minute) {
        while (total < minute * 60)
            second();
    }
    QString all() const { return said.join(QStringLiteral(", ")); }
};
} // namespace

TEST_F(MobeatzTimesTest, PraisesInAFreeTrainingEveryTenMinutesAndLaterEveryHalfHour) {
    until(310);
    QStringList expected;
    for (const int minute : {10, 20, 30, 40, 50, 60, 70, 80, 90, 100, 110, 120, 150, 180, 210, 240, 270, 300})
        expected.append(QStringLiteral("%1 zeit-%1").arg(minute));
    EXPECT_EQ(expected.join(QStringLiteral(", ")).toStdString(), all().toStdString());
}

TEST_F(MobeatzTimesTest, SaysWithATargetTimeFromItsHalfOnWhatIsLeftButNeverTooMuch) {
    const QPair<int, const char *> table[] = {
        {15, "7.5 haelfte, 10 fuenf-minuten, 15 geschafft"},
        {20, "10 haelfte, 15 fuenf-minuten, 20 geschafft"},
        {30, "10 zeit-10, 15 haelfte, 20 rest-10, 25 fuenf-minuten, 30 geschafft"},
        {45, "10 zeit-10, 22.5 haelfte, 35 rest-10, 40 fuenf-minuten, 45 geschafft"},
        {60, "10 zeit-10, 20 zeit-20, 30 haelfte, 40 rest-20, 50 rest-10, 55 fuenf-minuten, 60 geschafft"},
        {90, "10 zeit-10, 20 zeit-20, 30 zeit-30, 40 zeit-40, 45 haelfte, 50 rest-40, 60 rest-30, 70 rest-20, "
             "80 rest-10, 85 fuenf-minuten, 90 geschafft"},
        {120, "10 zeit-10, 20 zeit-20, 30 zeit-30, 40 zeit-40, 50 zeit-50, 60 haelfte, 70 rest-50, 80 rest-40, "
              "90 rest-30, 100 rest-20, 110 rest-10, 115 fuenf-minuten, 120 geschafft"}};
    for (const auto &row : table) {
        pedalled = std::make_unique<StaticTrainer>(150, 120, 60, 7);
        live.clear();
        seconds = total = 0;
        speaker->said.clear();
        said.clear();
        ASSERT_TRUE(live.targetTime()->choose(row.first));
        until(row.first);
        EXPECT_EQ(std::string(row.second), all().toStdString()) << row.first;
    }
}

TEST_F(MobeatzTimesTest, PraisesAgainAfterTheTargetTimeButNotRightBehindIt) {
    ASSERT_TRUE(live.targetTime()->choose(48));
    until(70);
    EXPECT_EQ("10 zeit-10, 20 zeit-20, 24 haelfte, 28 rest-20, 38 rest-10, 43 fuenf-minuten, 48 geschafft, 60 zeit-60, 70 zeit-70",
              all().toStdString());
    live.clear();
    pedalled = std::make_unique<StaticTrainer>(150, 120, 60, 7);
    seconds = total = 0;
    speaker->said.clear();
    said.clear();
    ASSERT_TRUE(live.targetTime()->choose(58));
    until(70);
    EXPECT_TRUE(all().endsWith("58 geschafft, 70 zeit-70")) << qPrintable(all()); // not 60
}

TEST_F(MobeatzTimesTest, NothingPastIsMadeUpFor) {
    until(5);
    pedalled->online = false;
    second(); // counts, also without the connection
    pedalled = std::make_unique<StaticTrainer>(150, 120, 60, 7);
    seconds = 0;
    until(9);
    trainer->setPaused(false);
    EXPECT_EQ("", all().toStdString()) << "a gap does not begin the time anew";
    until(11);
    EXPECT_EQ("10 zeit-10", all().toStdString());
    seconds += 600; // the clock runs on in a gap
    total += 600;
    until(29);
    EXPECT_EQ("10 zeit-10", all().toStdString()) << "20 was long ago";
    ASSERT_TRUE(live.targetTime()->choose(40));
    until(40);
    EXPECT_EQ("10 zeit-10, 30 rest-10, 35 fuenf-minuten, 40 geschafft", all().toStdString());
}

TEST_F(MobeatzAnnouncementsTest, WithAPlanNothingIsSaidAboutTheTime) {
    load({{1, {section(700, Zone, 1), section(100, Zone, 2)}}});
    begin();
    train(1300);
    for (const QString &said : speaker->said)
        EXPECT_FALSE(said.startsWith("zeit") || said.startsWith("rest")) << qPrintable(said);
}

// ---- Each kind by itself

TEST_F(MobeatzAnnouncementsTest, EachKindOfAPlanCanBeSwitchedOffByItself) {
    const QStringList all{"zone-1+dauer-60s", "vorwarnung", "stufe-12+dauer-180s", "haelfte", "vorwarnung",
                          "zone-1+dauer-60s+letzter", "geschafft"};
    const QPair<const char *, QStringList> without[] = {
        {"wechsel", {"vorwarnung", "haelfte", "vorwarnung", "letzter", "geschafft"}},
        {"letzter", {"zone-1+dauer-60s", "vorwarnung", "stufe-12+dauer-180s", "haelfte", "vorwarnung",
                     "zone-1+dauer-60s", "geschafft"}},
        {"vorwarnung", {"zone-1+dauer-60s", "stufe-12+dauer-180s", "haelfte", "zone-1+dauer-60s+letzter", "geschafft"}},
        {"haelfte", {"zone-1+dauer-60s", "vorwarnung", "stufe-12+dauer-180s", "vorwarnung",
                     "zone-1+dauer-60s+letzter", "geschafft"}},
        {"geschafft", all.mid(0, all.size() - 1)},
        {"zeit", all}};
    for (const auto &row : without) {
        announcements.setKind(row.first, false);
        speaker->said.clear();
        load({{1, {section(60, Zone, 1), section(180, Resistance, 12), section(60, Zone, 1)}}});
        begin();
        train(320);
        QStringList said; // without the variants
        for (const QString &files : qAsConst(speaker->said)) {
            QStringList parts = files.split('+');
            for (QString &part : parts)
                for (const char *name : {"vorwarnung-", "letzter-", "haelfte-", "geschafft-"})
                    if (part.startsWith(name))
                        part = QString(name).chopped(1);
            said.append(parts.join('+'));
        }
        EXPECT_EQ(lines(row.second), lines(said)) << row.first;
        announcements.setKind(row.first, true);
    }
}

TEST_F(MobeatzTimesTest, EachKindAboutTheTimeCanBeSwitchedOffByItself) {
    const QPair<const char *, const char *> without[] = {
        {"zeit", "15 haelfte, 20 rest-10, 25 fuenf-minuten, 30 geschafft"},
        {"rest", "10 zeit-10, 15 haelfte, 25 fuenf-minuten, 30 geschafft"},
        {"haelfte", "10 zeit-10, 20 rest-10, 25 fuenf-minuten, 30 geschafft"},
        {"fuenf-minuten", "10 zeit-10, 15 haelfte, 20 rest-10, 30 geschafft"},
        {"geschafft", "10 zeit-10, 15 haelfte, 20 rest-10, 25 fuenf-minuten"}};
    for (const auto &row : without) {
        live.clear();
        pedalled = std::make_unique<StaticTrainer>(150, 120, 60, 7);
        seconds = total = 0;
        speaker->said.clear();
        said.clear();
        announcements.setKind(row.first, false);
        ASSERT_TRUE(live.targetTime()->choose(30));
        until(30);
        EXPECT_EQ(std::string(row.second), all().toStdString()) << row.first;
        announcements.setKind(row.first, true);
    }
}

// ---- To listen to

TEST_F(MobeatzAnnouncementsTest, TheExampleOfAKindIsItsSentenceAlsoWithEverythingOff) {
    QFile list(QStringLiteral(":/mobeatz/ansagen/saetze.csv"));
    ASSERT_TRUE(list.open(QFile::ReadOnly));
    QHash<QString, QString> sentences;
    for (const QByteArray &line : list.readAll().split('\n'))
        sentences.insert(QString::fromUtf8(line.split(';').value(0)), QString::fromUtf8(line.split(';').value(1)));

    QStringList titles;
    for (const QVariant &entry : announcements.kinds()) {
        const QVariantMap kind = entry.toMap();
        EXPECT_TRUE(kind["on"].toBool()) << "all are on from the start";
        titles.append(kind["title"].toString());
        const QString id = kind["id"].toString();
        announcements.setKind(id, false);
    }
    EXPECT_EQ(lines({"Geschaffte Zeit", "Restzeit", "Hälfte", "Letzte fünf Minuten", "Geschafft", "Stufe, die du stellst",
                     "Wechsel der Vorgabe", "Zehn Sekunden vorher", "Letzter Abschnitt"}),
              lines(titles));
    switchOn(false);
    announcements.update();
    for (const QVariant &entry : announcements.kinds()) {
        const QVariantMap kind = entry.toMap();
        EXPECT_FALSE(kind["on"].toBool());
        speaker->said.clear();
        announcements.playExample(kind["id"].toString());
        announcements.playExample(kind["id"].toString());
        announcements.update();
        ASSERT_EQ(2, speaker->said.size());
        EXPECT_EQ(speaker->said.at(0), speaker->said.at(1)) << "always the same";
        QStringList heardSentences;
        for (const QString &file : speaker->said.at(0).split('+'))
            heardSentences.append(sentences.value(file));
        EXPECT_EQ(kind["sentence"].toString().toStdString(), heardSentences.join(' ').toStdString());
    }
}

// ---- To listen to, the sample of the volume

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

TEST_F(MobeatzAnnouncementsPageTest, EachKindHasASwitchAndAButtonToListenTo) {
    open();
    Shell shell(*app, QSize(427, 1600));
    shell.click("menuButton");
    shell.click("menu_settings");
    shell.click("announcementsButton");
    for (const QVariant &entry : app->announcements()->kinds()) {
        const QString id = entry.toMap()["id"].toString();
        const QByteArray row = ("kind_" + id).toUtf8(), listen = ("example_" + id).toUtf8();
        ASSERT_TRUE(shell[row.constData()]) << row.constData();
        EXPECT_TRUE(shell[row.constData()]->property("checked").toBool());
        speaker->said.clear();
        shell.click(listen.constData());
        EXPECT_EQ(1, speaker->said.size()) << listen.constData();
        for (const bool on : {false, true}) {
            shell.click(row.constData());
            QTest::qWait(20);
            EXPECT_EQ(on, shell[row.constData()]->property("checked").toBool()) << row.constData();
            for (const QVariant &kind : app->announcements()->kinds())
                if (kind.toMap()["id"] == id)
                    EXPECT_EQ(on, kind.toMap()["on"].toBool()) << row.constData();
        }
    }
    EXPECT_FALSE(AppFunctions::isOn("announcements")) << "the main switch stays as it is";
}

// The rows below what the first picture of the page shows
TEST_F(MobeatzAnnouncementsPageTest, TheKindsArePictured) {
    const QString folder = qEnvironmentVariable("MOBEATZ_SHOTS");
    open();
    app->functions()->switchOn("announcements");
    app->announcements()->setKind("rest", false);
    const QPair<QSize, const char *> shots[] = {{QSize(952, 427), "quer"}, {QSize(427, 952), "hochkant"}};
    for (const auto &shot : shots) {
        Shell shell(*app, shot.first);
        shell.click("menuButton");
        shell.click("menu_settings");
        shell.click("announcementsButton");
        QTest::qWait(100);
        QQuickItem *flickable = shell["announcementsScroll"];
        ASSERT_TRUE(flickable);
        const double end = flickable->property("contentHeight").toDouble() - flickable->height();
        int part = 0;
        for (double y = 0;; y += flickable->height() - 40) {
            flickable->setProperty("contentY", qMin(y, qMax(0.0, end)));
            QTest::qWait(100);
            if (!folder.isEmpty())
                EXPECT_TRUE(shell.window.grabWindow().save(
                    QStringLiteral("%1/ansagen-arten-%2-%3.png").arg(folder, shot.second).arg(++part)));
            if (y >= end)
                break;
        }
    }
}

// Nobody shall wonder why a free training speaks, or why it does not before the first ten minutes
TEST_F(MobeatzAnnouncementsPageTest, SaysWhatIsHeardInAFreeTraining) {
    open();
    for (const QSize &size : {QSize(952, 427), QSize(427, 952)}) {
        Shell shell(*app, size);
        shell.click("menuButton");
        shell.click("menu_settings");
        shell.click("announcementsButton");
        QTest::qWait(50);
        QQuickItem *note = shell["freeNote"];
        ASSERT_TRUE(note && note->isVisible());
        for (const char *word : {"freien Training", "zehn Minuten", "Zielzeit"})
            EXPECT_TRUE(shell.text("freeNote").contains(QString::fromUtf8(word))) << word;
        EXPECT_FALSE(shell.text("freeNote").contains(QLatin1String("stumm")));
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
