#include "Tools/testsettings.h"
#include "backup.h"
#include "bodydata.h"
#include "metric.h"
#include "qzsettings.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <gtest/gtest.h>

/** Weight, height and sex, the ones QZ computes with, and when the weight was checked last. */
class MobeatzBodyDataTest : public testing::Test {
  protected:
    static constexpr qint64 day = 24LL * 60 * 60 * 1000;
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("MobeatzBodyData")};
    QSettings &stored = settings.qsettings;
    qint64 now = 1798000000000;
    MobeatzBodyDataTest() {
        stored.clear();
        settings.activate();
    }
    BodyData body{[this] { return now; }};

    // What a page of QZ does as soon as it is opened
    void openPageOfQz() {
        for (const auto &key : {QZSettings::weight, QZSettings::height, QZSettings::sex})
            if (!stored.contains(key))
                stored.setValue(key, key == QZSettings::weight   ? QVariant(75.0)
                                     : key == QZSettings::height ? QVariant(175.0)
                                                                 : QVariant("Male"));
    }
};

TEST_F(MobeatzBodyDataTest, QzComputesWithWhatIsEntered) {
    body.update();
    stored.setValue(QZSettings::age, 40);
    EXPECT_EQ(QString(), body.save("82,4", "183", "Female"));
    EXPECT_EQ("82,4", body.weight());
    EXPECT_EQ("183", body.height());
    EXPECT_EQ("Female", body.sex());
    EXPECT_NEAR(10 * 82.4 + 6.25 * 183 - 5 * 40 - 161, metric::calculateBMR(), 0.01);
    EXPECT_EQ(QString(), body.save("82.4", "183", "Male"));
    EXPECT_NEAR(10 * 82.4 + 6.25 * 183 - 5 * 40 + 5, metric::calculateBMR(), 0.01);
}

TEST_F(MobeatzBodyDataTest, StoresKilogramsWhateverUnitQzShows) {
    stored.setValue(QZSettings::miles_unit, true);
    stored.setValue(QZSettings::weight_kg_unit, false);
    EXPECT_EQ(QString(), body.save("82,4", "", ""));
    EXPECT_NEAR(82.4, stored.value(QZSettings::weight).toDouble(), 0.001);
    EXPECT_EQ("82,4", body.weight());
}

TEST_F(MobeatzBodyDataTest, RefusesNonsenseAndKeepsWhatWasThere) {
    body.save("82", "183", "");
    for (const char *weight : {"29,9", "250,1", "-80", "abc", "8 2", "nan", "1e2", "8,2,4"})
        EXPECT_EQ("Bitte gib dein Gewicht zwischen 30 und 250 kg ein.", body.save(weight, "170", "")) << weight;
    for (const char *height : {"99", "251", "1,83", "x"})
        EXPECT_EQ("Bitte gib deine Größe zwischen 100 und 250 cm ein.", body.save("80", height, "")) << height;
    EXPECT_EQ("82", body.weight());
    EXPECT_EQ("183", body.height());
}

TEST_F(MobeatzBodyDataTest, TheDefaultsOfQzAreNotEntered) {
    body.update();
    openPageOfQz();
    body.update();
    EXPECT_EQ("", body.weight());
    EXPECT_EQ("", body.height());
    EXPECT_EQ("", body.sex());
    EXPECT_EQ(0, body.weightChanged());
    // Entered here they are
    EXPECT_EQ(QString(), body.save("75", "175", "Male"));
    EXPECT_EQ("75", body.weight());
    EXPECT_EQ("175", body.height());
    EXPECT_EQ("Male", body.sex());
    EXPECT_EQ(now, body.weightChanged());
}

TEST_F(MobeatzBodyDataTest, KeepsWhatWasEnteredInQzBefore) {
    stored.setValue(QZSettings::weight, 81.6466);
    stored.setValue(QZSettings::height, 182.88);
    stored.setValue(QZSettings::sex, "Female");
    body.update();
    EXPECT_EQ("81,6", body.weight());
    EXPECT_EQ("183", body.height());
    EXPECT_EQ("Female", body.sex());
    EXPECT_EQ(0, body.weightChanged()) << "nobody knows when that was";
    // Saving what is shown changes nothing
    EXPECT_EQ(QString(), body.save("81,6", "183", "Female"));
    EXPECT_DOUBLE_EQ(81.6466, stored.value(QZSettings::weight).toDouble());
    EXPECT_DOUBLE_EQ(182.88, stored.value(QZSettings::height).toDouble());
    EXPECT_EQ(0, body.weightChanged());
    EXPECT_EQ(0, body.heightChanged());
}

TEST_F(MobeatzBodyDataTest, NoticesAChangeOnThePagesOfQz) {
    body.update();
    stored.setValue(QZSettings::weight, 82.0);
    now += day;
    body.update();
    EXPECT_EQ("82", body.weight());
    EXPECT_EQ(now, body.weightChanged());
    EXPECT_EQ(0, body.heightChanged());

    now += day;
    stored.setValue(QZSettings::weight, 75.0); // from another value it is a real one
    stored.setValue(QZSettings::height, 180.0);
    body.update();
    EXPECT_EQ("75", body.weight());
    EXPECT_EQ(now, body.weightChanged());
    EXPECT_EQ(now, body.heightChanged());
    const qint64 then = now;
    now += day;
    body.update();
    EXPECT_EQ(then, body.weightChanged());
}

TEST_F(MobeatzBodyDataTest, SaysOnlyOnceThatNothingIsThere) {
    int changes = 0;
    QObject::connect(&body, &BodyData::changed, [&] { changes++; });
    for (int i = 0; i < 5; i++)
        body.update();
    EXPECT_EQ(1, changes);
    stored.setValue(QZSettings::weight, 82);
    body.update();
    stored.remove(QZSettings::weight); // reset
    body.update();
    body.update();
    EXPECT_EQ(3, changes);
    EXPECT_EQ(0, body.weightChanged());
}

TEST_F(MobeatzBodyDataTest, EmptyFieldsAreMissingAgain) {
    body.save("82", "183", "Female");
    EXPECT_EQ(QString(), body.save("", " ", ""));
    openPageOfQz();
    body.update();
    EXPECT_EQ("", body.weight());
    EXPECT_EQ("", body.height());
    EXPECT_EQ("", body.sex());
}

TEST_F(MobeatzBodyDataTest, AsksWhenTheWeightWasNotCheckedForAMonth) {
    body.save("82", "", "");
    EXPECT_FALSE(body.reminderDue());
    now += 30 * day - 1;
    EXPECT_FALSE(body.reminderDue());
    now += 1;
    EXPECT_TRUE(body.reminderDue());

    const qint64 changed = body.weightChanged();
    body.confirmWeight();
    EXPECT_EQ(changed, body.weightChanged()) << "confirmed is not changed";
    EXPECT_EQ(now, body.weightConfirmed());
    EXPECT_FALSE(body.reminderDue());
    now += 30 * day;
    EXPECT_TRUE(body.reminderDue());

    stored.setValue(QZSettings::weight, 81); // on a page of QZ
    body.update();
    EXPECT_FALSE(body.reminderDue());
}

TEST_F(MobeatzBodyDataTest, AnswersTheReminder) {
    body.save("82", "", "");
    now += 40 * day;
    EXPECT_EQ("Bitte gib dein Gewicht zwischen 30 und 250 kg ein.", body.answerReminder(""));
    EXPECT_TRUE(body.reminderDue());
    EXPECT_EQ(QString(), body.answerReminder("82,0")); // the same is a confirmation
    EXPECT_NE(now, body.weightChanged());
    EXPECT_FALSE(body.reminderDue());
    now += 40 * day;
    EXPECT_EQ(QString(), body.answerReminder("80,5"));
    EXPECT_EQ("80,5", body.weight());
    EXPECT_EQ(now, body.weightChanged());
    EXPECT_FALSE(body.reminderDue());
}

TEST_F(MobeatzBodyDataTest, TheIntervalCanBeChosen) {
    EXPECT_EQ(30, body.reminderDays());
    body.save("82", "", "");
    for (const int days : {14, 60, 90}) {
        body.setReminderDays(days);
        body.confirmWeight();
        now += days * day - 1;
        EXPECT_FALSE(body.reminderDue()) << days;
        now += 1;
        EXPECT_TRUE(body.reminderDue()) << days;
    }
    body.setReminderDays(0);
    now += 1000 * day;
    EXPECT_FALSE(body.reminderDue());
}

TEST_F(MobeatzBodyDataTest, PostponedItAsksAgainTheNextDay) {
    body.save("82", "", "");
    now += 30 * day;
    body.postponeReminder();
    now += day - 1;
    EXPECT_FALSE(body.reminderDue());
    now += 1;
    EXPECT_TRUE(body.reminderDue());
}

TEST_F(MobeatzBodyDataTest, AsksForAMissingWeightOncePerInterval) {
    EXPECT_TRUE(body.reminderDue());
    body.postponeReminder();
    now += 30 * day - 1;
    EXPECT_FALSE(body.reminderDue());
    now += 1;
    EXPECT_TRUE(body.reminderDue());
}

TEST_F(MobeatzBodyDataTest, AWrongClockNeitherNagsNorSilencesForever) {
    const qint64 right = now;
    now += 3650 * day; // ten years ahead
    body.save("82", "", "");
    body.postponeReminder();
    now = right;
    EXPECT_TRUE(body.reminderDue());
    body.confirmWeight();
    EXPECT_FALSE(body.reminderDue()); // one answer is enough
    now += 30 * day;
    EXPECT_TRUE(body.reminderDue());
}

// A weight without its time must not look like a new one
TEST_F(MobeatzBodyDataTest, ARestoredWeightBringsItsOwnTime) {
    const auto restore = [this](const QJsonObject &saved) {
        stored.setValue(QStringLiteral("mobeatz/backup_pending"), QString::fromUtf8(QJsonDocument(saved).toJson()));
        Backup::applySettings();
        body.update();
    };
    body.save("82", "183", "");
    restore({{"weight", 90}}); // saved by build 41
    EXPECT_EQ("90", body.weight());
    EXPECT_EQ(0, body.weightChanged());
    EXPECT_EQ(now, body.heightChanged());
    restore({{"weight", 88}, {"mobeatz/weight_seen", 88}, {"mobeatz/weight_changed", double(now - 5 * day)}});
    EXPECT_EQ("88", body.weight());
    EXPECT_EQ(now - 5 * day, body.weightChanged());
    EXPECT_FALSE(Backup::isAllowed(QStringLiteral("mobeatz/weight_asked")));
    EXPECT_TRUE(Backup::isAllowed(QStringLiteral("mobeatz/weight_changed")));
}

TEST_F(MobeatzBodyDataTest, KeepsTheFtpQzComputesWith) {
    stored.setValue(QZSettings::ftp, 200.0); // written by a page of QZ
    body.update();
    EXPECT_EQ("", body.ftp());
    EXPECT_TRUE(std::isnan(BodyData::number(QZSettings::ftp)));
    EXPECT_EQ(QString(), body.saveFtp("200")); // entered here it is one
    EXPECT_EQ("200", body.ftp());
    EXPECT_EQ(QString(), body.saveFtp("235"));
    EXPECT_DOUBLE_EQ(235, stored.value(QZSettings::ftp).toDouble());
    for (const char *ftp : {"49", "601", "-200", "x"})
        EXPECT_EQ("Bitte gib deinen FTP zwischen 50 und 600 Watt ein.", body.saveFtp(ftp)) << ftp;
    EXPECT_EQ("235", body.ftp());
    EXPECT_EQ(QString(), body.saveFtp(""));
    EXPECT_EQ("", body.ftp());
    stored.setValue(QZSettings::ftp, 260.0); // on the page of QZ
    body.update();
    EXPECT_EQ("260", body.ftp());
}
