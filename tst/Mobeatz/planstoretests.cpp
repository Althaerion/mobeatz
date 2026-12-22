#include "Tools/testsettings.h"
#include "planstore.h"

#include <QDir>
#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <gtest/gtest.h>

namespace {

QVariantMap section(int seconds, const char *kind, int value) {
    return {{QStringLiteral("seconds"), seconds}, {QStringLiteral("kind"), QLatin1String(kind)}, {QStringLiteral("value"), value}};
}
QVariantMap group(int times, const QVariantList &sections) {
    return {{QStringLiteral("times"), times}, {QStringLiteral("sections"), sections}};
}

class MobeatzPlanStoreTest : public testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("MobeatzPlanStore")};
    QTemporaryDir folder;
    PlanStore store{folder.path()};

    MobeatzPlanStoreTest() {
        settings.qsettings.clear();
        settings.activate();
    }
    QVariantMap last() { return store.plans().last().toMap(); }
    void write(const char *name, const QByteArray &content) {
        QFile file(folder.filePath(QLatin1String(name)));
        ASSERT_TRUE(file.open(QIODevice::WriteOnly));
        file.write(content);
    }
};

TEST_F(MobeatzPlanStoreTest, DeliversThreePlans) {
    QStringList names;
    for (const QVariant &plan : store.plans()) {
        names.append(plan.toMap()[QStringLiteral("name")].toString());
        EXPECT_TRUE(plan.toMap()[QStringLiteral("builtin")].toBool());
        EXPECT_EQ(QString(), plan.toMap()[QStringLiteral("error")].toString());
    }
    EXPECT_EQ((QStringList{QStringLiteral("Grundlage"), QStringLiteral("5 × 2 Minuten Intervall"), QStringLiteral("Locker")}), names);

    const QVector<PlanSection> sections = store.plan(QStringLiteral("intervall-5x2")).sections();
    ASSERT_EQ(12, sections.size());
    int hard = 0;
    for (const PlanSection &section : sections)
        hard += section.seconds == 120 && section.value == 14;
    EXPECT_EQ(5, hard);
    EXPECT_EQ(30 * 60, store.plan(QStringLiteral("intervall-5x2")).seconds());
}

TEST_F(MobeatzPlanStoreTest, KeepsAnOwnPlanWithItsGroupsAndItsId) {
    QSignalSpy changed(&store, &PlanStore::changed);
    const QVariantList groups{group(1, {section(300, "zone", 2)}),
                              group(4, {section(90, "power", 180), section(60, "cadence", 55)}),
                              group(1, {section(3700, "resistance", 40)})};
    EXPECT_EQ(QString(), store.save(QString(), QStringLiteral(" Meine <Vorgabe> "), groups));
    EXPECT_EQ(1, changed.count());

    PlanStore again(folder.path());
    ASSERT_EQ(4, again.plans().size());
    const QVariantMap own = again.plans().last().toMap();
    const QString id = own[QStringLiteral("id")].toString();
    EXPECT_FALSE(id.isEmpty());
    EXPECT_EQ(QStringLiteral("Meine <Vorgabe>"), own[QStringLiteral("name")].toString());
    EXPECT_FALSE(own[QStringLiteral("builtin")].toBool());
    EXPECT_FALSE(own[QStringLiteral("foreign")].toBool());
    EXPECT_EQ(300 + 4 * 150 + 3700, own[QStringLiteral("seconds")].toInt());
    EXPECT_EQ(TrainingPlan::groupsFromVariant(groups), again.plan(id).groups);
    EXPECT_EQ(10, again.plan(id).sections().size());

    EXPECT_EQ(QString(), again.save(id, QStringLiteral("Neuer Name"), {groups.first()}));
    ASSERT_EQ(4, again.plans().size());
    EXPECT_EQ(id, again.plans().last().toMap()[QStringLiteral("id")].toString()) << "trainings refer to it";
    EXPECT_EQ(QStringLiteral("Neuer Name"), again.plan(id).name);

    EXPECT_TRUE(again.remove(id));
    EXPECT_EQ(3, again.plans().size());
    EXPECT_TRUE(QDir(folder.path()).entryList(QDir::Files).isEmpty());
}

// The file of a plan is a training program that QZ reads with the repetitions
TEST_F(MobeatzPlanStoreTest, WritesFilesThatQzReads) {
    store.save(QString(), QStringLiteral("Test"),
               {group(1, {section(300, "zone", 2)}), group(2, {section(90, "power", 180), section(60, "resistance", 40)}),
                group(1, {section(3700, "cadence", 70)})});
    const QStringList files = QDir(folder.path()).entryList(QDir::Files);
    ASSERT_EQ(1, files.size());
    const QString file = folder.filePath(files.first());
    EXPECT_EQ(ELLIPTICAL, trainprogram::xmlDeviceType(file));
    const QList<trainrow> rows = trainprogram::loadXML(file, ELLIPTICAL);
    ASSERT_EQ(6, rows.size());
    EXPECT_EQ(QTime(0, 5), rows.at(0).duration);
    EXPECT_EQ(2, rows.at(0).zoneHR);
    EXPECT_EQ(180, rows.at(1).power);
    EXPECT_EQ(-1, rows.at(1).resistance);
    EXPECT_EQ(40, rows.at(4).resistance);
    EXPECT_EQ(QTime(1, 1, 40), rows.at(5).duration);
    EXPECT_EQ(70, rows.at(5).cadence);
}

TEST_F(MobeatzPlanStoreTest, ReadsProgramsOfQz) {
    write("Alt.xml", "<?xml version=\"1.0\"?><rows><row duration=\"00:01:00\" resistance=\"5\" cadence=\"70\"/>"
                     "<repeat times=\"2\"><row duration=\"00:02:00\" power=\"150\"/><row duration=\"00:00:30\" zonehr=\"3\"/>"
                     "</repeat></rows>");
    write("Strecke.xml", "<rows><row distance=\"2.5\" speed=\"9\"/></rows>");
    write("Laufband.xml", "<rows><row duration=\"00:01:00\" speed=\"9\"/></rows>");
    write("kaputt.xml", "<rows><row dur");
    store.refresh();
    ASSERT_EQ(7, store.plans().size());

    const TrainingPlan old = store.plan(QStringLiteral("Alt"));
    EXPECT_EQ(QStringLiteral("Alt"), old.name);
    EXPECT_TRUE(old.foreign);
    EXPECT_EQ(QString(), old.error());
    ASSERT_EQ(5, old.sections().size());
    EXPECT_EQ(QStringLiteral("Stufe 5"), old.sections().at(0).text());
    EXPECT_EQ(QStringLiteral("150 W"), old.sections().at(3).text());
    EXPECT_EQ(QStringLiteral("Zone 3"), old.sections().at(4).text());
    EXPECT_NE(QString(), store.save(QStringLiteral("Alt"), QStringLiteral("Alt"), old.toVariant())) << "it would lose data";

    for (const char *name : {"Strecke", "Laufband", "kaputt"})
        EXPECT_NE(QString(), store.plan(QLatin1String(name)).error()) << name;
}

TEST_F(MobeatzPlanStoreTest, RefusesWhatCannotBeTrained) {
    const QVariantList good{group(1, {section(60, "zone", 2)})};
    const auto refuses = [&](const QString &name, const QVariantList &groups) {
        return !store.save(QString(), name, groups).isEmpty();
    };
    EXPECT_TRUE(refuses(QStringLiteral("  "), good));
    const QString name = QStringLiteral("Test");
    EXPECT_TRUE(refuses(name, {}));
    EXPECT_TRUE(refuses(name, {group(3, {})}));
    EXPECT_TRUE(refuses(name, {group(0, {section(60, "zone", 2)})}));
    EXPECT_TRUE(refuses(name, {group(1, {section(0, "zone", 2)})}));
    EXPECT_TRUE(refuses(name, {group(1, {section(60, "zone", 6)})}));
    EXPECT_TRUE(refuses(name, {group(1, {section(60, "power", 0)})}));
    EXPECT_TRUE(refuses(name, {group(1, {section(60, "tempo", 9)})}));
    EXPECT_TRUE(refuses(name, {group(50, {section(3600, "zone", 2)})})) << "longer than a day";
    EXPECT_NE(QString(), store.save(QStringLiteral("grundlage"), name, good)) << "delivered plans stay";
    EXPECT_NE(QString(), store.save(QStringLiteral("../weg"), name, good));
    EXPECT_FALSE(store.remove(QStringLiteral("grundlage")));
    EXPECT_FALSE(store.remove(QStringLiteral("../weg")));
    EXPECT_EQ(3, store.plans().size());
}

} // namespace
