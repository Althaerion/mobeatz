#include "Tools/testsettings.h"
#include "appfunctions.h"
#include "backup.h"
#include "bodysync.h"
#include "qzsettings.h"
#include "testhealthconnect.h"
#include "trainingstore.h"

#include <QJsonArray>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <gtest/gtest.h>

/** Weight and height in Mobeatz and in Health Connect, of which TestHealthConnect notes what is written. */
class MobeatzBodySyncTest : public testing::Test {
  protected:
    static constexpr qint64 day = 24LL * 60 * 60 * 1000;
    struct Entry {
        double value;
        qint64 time;
        bool own = false;
    };
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("MobeatzBodySync")};
    QSettings &stored = settings.qsettings;
    QTemporaryDir folder;
    qint64 now = 1798000000000;
    MobeatzBodySyncTest() {
        stored.clear();
        settings.activate();
        sync.setHealth(&health);
    }
    TrainingStore store{folder.path()};
    TestHealthConnect health{&store};
    BodyData body{[this] { return now; }};
    BodySync sync{&body, [this] { return now; }};
    // What is in Health Connect, written entries come in by themselves
    QList<Entry> weights, heights;
    bool canWrite = true;

    /** The app is opened and Health Connect answers. What is written afterwards arrives there. */
    void open() {
        body.update();
        sync.sync();
        answer();
    }
    void answer() {
        const auto json = [this](const QList<Entry> &entries) {
            QJsonArray array;
            for (const Entry &entry : entries)
                array.append(QJsonObject{{"value", entry.value}, {"time", double(entry.time)}, {"own", entry.own}});
            return QJsonObject{{"canWrite", canWrite}, {"entries", array}};
        };
        const int before = health.bodyEntries.size();
        emit health.bodyRead({{"weight", json(weights)}, {"height", json(heights)}});
        for (const QJsonObject &entry : health.bodyEntries.mid(before)) {
            const QString kind = entry["kind"].toString();
            (kind == "weight" ? weights : heights).append({entry["value"].toDouble(), qint64(entry["time"].toDouble()), true});
            emit health.bodyWritten(kind, qint64(entry["changed"].toDouble()));
        }
    }
    int written() const { return health.bodyEntries.size(); }
};

TEST_F(MobeatzBodySyncTest, AChangeInMobeatzIsWrittenOnce) {
    const int reads = health.bodyReads;
    ASSERT_EQ(QString(), body.save("82,4", "", ""));
    EXPECT_GT(health.bodyReads, reads) << "at once, not only when the app is opened again";
    answer();
    ASSERT_EQ(1, written());
    EXPECT_EQ("weight", health.bodyEntries[0]["kind"].toString());
    EXPECT_DOUBLE_EQ(82.4, health.bodyEntries[0]["value"].toDouble());
    EXPECT_EQ(now, qint64(health.bodyEntries[0]["time"].toDouble()));
    EXPECT_EQ(now, qint64(health.bodyEntries[0]["changed"].toDouble()));
    now += day;
    open();
    weights.clear(); // deleted there, or older than what may be read
    open();
    EXPECT_EQ(1, written());
    EXPECT_EQ("82,4", body.weight());
}

TEST_F(MobeatzBodySyncTest, ANewerEntryOfAnotherAppIsAdoptedWithItsTime) {
    body.save("82", "183", "");
    answer();
    const qint64 before = now;
    now += 40 * day;
    ASSERT_TRUE(body.reminderDue());
    weights += {{80.46, now - 2 * day}, {81, now - 3 * day}}; // in any order
    open();
    EXPECT_EQ("80,5", body.weight());
    EXPECT_DOUBLE_EQ(80.5, stored.value(QZSettings::weight).toDouble());
    EXPECT_EQ(now - 2 * day, body.weightChanged());
    EXPECT_FALSE(body.reminderDue());
    EXPECT_EQ("183", body.height());
    EXPECT_EQ(before, body.heightChanged());
    now += day;
    open();
    EXPECT_EQ(now - 3 * day, body.weightChanged());
    EXPECT_EQ(2, written()) << "only what was entered here";
}

TEST_F(MobeatzBodySyncTest, WeightAndHeightAreComparedApart) {
    body.save("82", "183", "");
    weights += {90, now - day};
    heights += {181, now + 1};
    now += 2;
    answer();
    EXPECT_EQ("82", body.weight());
    EXPECT_EQ("181", body.height());
    ASSERT_EQ(1, written());
    EXPECT_EQ("weight", health.bodyEntries[0]["kind"].toString());
}

TEST_F(MobeatzBodySyncTest, TheSameValueWithANewTimeIsNoChange) {
    stored.setValue(QZSettings::weight, 70);
    body.update();
    stored.setValue(QZSettings::weight, 81.6466); // on a page of QZ, with more decimals
    body.save("81,6", "183", "");
    answer();
    ASSERT_EQ(2, written());
    const qint64 changed = body.weightChanged();
    for (const double repeated : {81.65, 81.6, 81.6466}) {
        now += day;
        weights += {repeated, now - 1};
        heights += {182.88, now - 1};
        open();
    }
    EXPECT_EQ(2, written());
    EXPECT_EQ(changed, body.weightChanged());
    EXPECT_DOUBLE_EQ(81.6466, stored.value(QZSettings::weight).toDouble());
    EXPECT_EQ("183", body.height());
}

TEST_F(MobeatzBodySyncTest, WritesNothingThatIsThereAlready) {
    weights += {82, now - day};
    body.save("82", "", ""); // was missing here
    answer();
    now += day;
    open();
    EXPECT_EQ(0, written());
}

TEST_F(MobeatzBodySyncTest, NonsenseIsNotAdoptedButTheEntryBelowIt) {
    body.save("82", "183", "");
    answer();
    now += 10 * day;
    weights += {{29, now - 1}, {0, now - 2}, {81, now - 3}};
    heights += {{1.83, now - 1}, {251, now - 2}};
    open();
    EXPECT_EQ("81", body.weight());
    EXPECT_EQ("183", body.height());
    EXPECT_EQ(2, written());
}

TEST_F(MobeatzBodySyncTest, AValueWithoutTimeIsOlderThanEveryEntryAndStaysHere) {
    stored.setValue(QZSettings::weight, 91.3); // from QZ
    stored.setValue(QZSettings::height, 188);
    open();
    EXPECT_EQ("91,3", body.weight());
    EXPECT_EQ(0, written());
    weights += {88, now - 300 * day};
    heights += {188, now - 300 * day};
    open();
    EXPECT_EQ("88", body.weight());
    EXPECT_EQ(now - 300 * day, body.weightChanged());
    EXPECT_EQ(now - 300 * day, body.heightChanged()) << "the same value, now with its time";
    EXPECT_EQ(0, written());
}

TEST_F(MobeatzBodySyncTest, AConfirmedWeightGivesWayOnlyToANewerEntry) {
    body.save("82", "", "");
    answer();
    now += 10 * day;
    body.confirmWeight();
    weights += {80, now - 2 * day}; // after the change, before "Stimmt noch"
    open();
    EXPECT_EQ("82", body.weight());
    now += 2 * day;
    weights += {79, now - day};
    open();
    EXPECT_EQ("79", body.weight());
    EXPECT_EQ(now - day, body.weightChanged());
    EXPECT_EQ(1, written());
}

TEST_F(MobeatzBodySyncTest, AConfirmedWeightNeedsNoTimeOfItsChange) {
    stored.setValue(QZSettings::weight, 91.3); // from QZ
    body.update();
    body.confirmWeight();
    weights += {88, now - day};
    open();
    EXPECT_EQ("91,3", body.weight());
    EXPECT_EQ(0, written());
}

TEST_F(MobeatzBodySyncTest, WhatIsMissingHereComesFromThere) {
    weights += {75, now - day}; // the default of QZ, but somebody entered it
    open();
    EXPECT_EQ("75", body.weight());
    EXPECT_EQ("", body.height());
    EXPECT_FALSE(body.reminderDue());
}

TEST_F(MobeatzBodySyncTest, WhatIsClearedHereDoesNotComeBack) {
    weights += {80, now - day};
    body.save("82", "", "");
    answer();
    now += day;
    body.save("", "", "");
    answer();
    now += day;
    open();
    EXPECT_EQ("", body.weight());
    EXPECT_EQ(1, written());
    weights += {81, now - 1};
    open();
    EXPECT_EQ("81", body.weight());
}

// Installed again: the entries of the installation before are the best there is
TEST_F(MobeatzBodySyncTest, OwnEntriesCountOnlyInANewInstallation) {
    weights += {82, now - 5 * day, true};
    open();
    EXPECT_EQ("82", body.weight());
    EXPECT_EQ(0, written());
}

TEST_F(MobeatzBodySyncTest, AWrongClockDoesNotStopIt) {
    const qint64 right = now;
    now += 3650 * day; // ten years ahead
    body.save("82", "", "");
    answer();
    now = right;
    weights += {80, now - day};
    open();
    EXPECT_EQ("80", body.weight()) << "nobody knows when 82 was entered";
    now += day;
    body.save("81", "", "");
    answer();
    EXPECT_EQ(2, written());
    now = right + 3651 * day; // the own entry of that time is not newer than what was entered since
    open();
    EXPECT_EQ("81", body.weight());

    now = right;
    stored.setValue("mobeatz/weight_changed", double(right + 10 * day)); // changed with a wrong clock, not written yet
    weights = {{79, right - 1}};
    open();
    ASSERT_EQ(3, written());
    EXPECT_EQ(now, qint64(health.bodyEntries[2]["time"].toDouble())) << "Health Connect takes nothing from the future";
}

TEST_F(MobeatzBodySyncTest, EachPermissionWorksOnItsOwn) {
    canWrite = false;
    weights += {80, now - day};
    body.save("82", "", "");
    answer();
    EXPECT_EQ(0, written());
    EXPECT_EQ("82", body.weight());
    now += 2 * day;
    weights += {81, now - day};
    open(); // reading alone
    EXPECT_EQ("81", body.weight());

    body.save("83", "184", "");
    answer();
    canWrite = true;
    weights.clear(); // writing alone
    emit health.bodyGranted();
    answer();
    EXPECT_EQ(2, written());
    now += day;
    body.save("84", "184", "");
    emit health.bodyRead({}); // neither, or Health Connect reports an error
    EXPECT_EQ(2, written());
    EXPECT_EQ("84", body.weight());
}

TEST_F(MobeatzBodySyncTest, AFailedEntryIsWrittenAtTheNextOpening) {
    body.save("82", "", "");
    emit health.bodyRead({{"weight", QJsonObject{{"canWrite", true}, {"entries", QJsonArray()}}}});
    ASSERT_EQ(1, written()); // no bodyWritten()
    now += day;
    open();
    open();
    ASSERT_EQ(2, written());
    EXPECT_EQ(health.bodyEntries[0], health.bodyEntries[1]) << "the same name: at worst it replaces the first";
}

TEST_F(MobeatzBodySyncTest, AConfirmationIsNotWritten) {
    body.save("82", "", "");
    answer();
    const int reads = health.bodyReads;
    now += 40 * day;
    body.confirmWeight();
    EXPECT_EQ(reads, health.bodyReads);
    open();
    EXPECT_EQ(1, written());
}

TEST_F(MobeatzBodySyncTest, HeldItChangesNothingAndMakesUpForIt) {
    body.save("82", "", "");
    answer();
    now += day;
    weights += {80, now - 1};
    sync.sync();
    sync.setHeld(true); // the training begins before the answer comes
    answer();
    EXPECT_EQ("82", body.weight());
    const int reads = health.bodyReads;
    QSignalSpy checked(&sync, &BodySync::checked);
    sync.sync();
    EXPECT_EQ(reads, health.bodyReads);
    EXPECT_EQ(1, checked.size());
    sync.setHeld(false);
    EXPECT_EQ(reads + 1, health.bodyReads);
    answer();
    EXPECT_EQ("80", body.weight());
    sync.setHeld(true);
    sync.setHeld(false);
    EXPECT_EQ(reads + 1, health.bodyReads) << "nothing was left out";
}

TEST_F(MobeatzBodySyncTest, WaitsOnlyShortlyForTheAnswer) {
    QSignalSpy checked(&sync, &BodySync::checked);
    sync.sync();
    sync.sync(); // twice at the start
    EXPECT_EQ(0, checked.size());
    answer();
    EXPECT_EQ(1, checked.size());

    sync.sync();
    EXPECT_TRUE(QTest::qWaitFor([&] { return checked.size() == 2; }, 3000));
    weights += {80, now - 1}; // late, but it still counts
    answer();
    EXPECT_EQ("80", body.weight());
    EXPECT_EQ(2, checked.size());
}

TEST_F(MobeatzBodySyncTest, DoesNothingWhileTheFunctionIsOff) {
    AppFunctions().select({"elliptical", "history"});
    QSignalSpy checked(&sync, &BodySync::checked);
    body.save("82", "", "");
    sync.sync();
    EXPECT_EQ(0, health.bodyReads);
    EXPECT_GE(checked.size(), 1);
    sync.setHealth(nullptr);
    sync.sync();
    EXPECT_GE(checked.size(), 2);
}

TEST_F(MobeatzBodySyncTest, ARestoredValueIsComparedAnew) {
    const auto restore = [this](const QJsonObject &saved) {
        stored.setValue(QStringLiteral("mobeatz/backup_pending"), QString::fromUtf8(QJsonDocument(saved).toJson()));
        Backup::applySettings();
    };
    weights += {80, now - 2 * day};
    body.save("82", "", "");
    answer();
    now += day;
    restore({{"weight", 90}}); // saved by build 41, without a time
    open();
    EXPECT_EQ("82", body.weight());
    restore({{"weight", 88}, {"mobeatz/weight_seen", 88}, {"mobeatz/weight_changed", double(now - 10 * day)}});
    open();
    EXPECT_EQ("82", body.weight());
    EXPECT_EQ(1, written());
    for (const QString &key : stored.allKeys())
        if (key.startsWith("mobeatz/health_connect_"))
            EXPECT_FALSE(Backup::isAllowed(key)) << key.toStdString();
}
