#include "Tools/testsettings.h"
#include "heartzoneeditor.h"
#include "qzsettings.h"

#include <gtest/gtest.h>

namespace {
const QVariantList prototypeLimits{120, 132, 145, 157, 170};
} // namespace

class MobeatzHeartZoneEditorTest : public testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("MobeatzHeartZoneEditor")};
    MobeatzHeartZoneEditorTest() {
        settings.qsettings.clear();
        settings.activate();
    }
};

TEST_F(MobeatzHeartZoneEditorTest, BuildsTheZonesFromWhatThePersonEnters) {
    HeartZoneEditor editor;
    EXPECT_EQ(QString(), editor.save("40", "58", "182"));
    EXPECT_EQ(prototypeLimits, editor.limits());
    EXPECT_EQ(prototypeLimits.first().toInt(), HeartZones::current().limits().first());
    EXPECT_EQ(40, editor.age());
    EXPECT_EQ(58, editor.restingHeartRate());
    EXPECT_EQ(182, editor.maximumHeartRate());
    EXPECT_EQ(182, editor.maximum());
    EXPECT_FALSE(editor.estimated());
}

TEST_F(MobeatzHeartZoneEditorTest, EstimatesTheMaximumWhenNoneIsEnteredAndSaysSo) {
    HeartZoneEditor editor;
    EXPECT_EQ(QString(), editor.save(" 40 ", "", ""));
    EXPECT_EQ(0, editor.restingHeartRate());
    EXPECT_EQ(0, editor.maximumHeartRate());
    EXPECT_EQ(180, editor.maximum()); // 208 - 0.7 * 40
    EXPECT_TRUE(editor.estimated());
    EXPECT_EQ(QVariantList({90, 108, 126, 144, 162}), editor.limits());
}

TEST_F(MobeatzHeartZoneEditorTest, RejectsNonsenseWithAnExplanationAndKeepsTheOldZones) {
    HeartZoneEditor editor;
    ASSERT_EQ(QString(), editor.save("40", "58", "182"));
    EXPECT_EQ(QStringLiteral("Bitte gib dein Alter zwischen 10 und 100 Jahren ein."), editor.save("", "58", "182"));
    EXPECT_EQ(QStringLiteral("Bitte gib dein Alter zwischen 10 und 100 Jahren ein."), editor.save("4o", "", ""));
    EXPECT_EQ(QStringLiteral("Der Ruhepuls liegt zwischen 30 und 120. Sonst lass das Feld leer."),
              editor.save("40", "200", "182"));
    EXPECT_EQ(QStringLiteral("Der Maximalpuls liegt zwischen 100 und 230. Sonst lass das Feld leer."),
              editor.save("40", "58", "18"));
    EXPECT_EQ(QStringLiteral("Der Ruhepuls (110) muss deutlich unter dem Maximalpuls (105) liegen."),
              editor.save("40", "110", "105"));
    EXPECT_EQ(prototypeLimits, editor.limits());
}

TEST_F(MobeatzHeartZoneEditorTest, KeepsMovedLimitsAscending) {
    HeartZoneEditor editor;
    ASSERT_EQ(QString(), editor.save("40", "58", "182"));
    EXPECT_FALSE(editor.moved());
    editor.moveLimit(2, 138);
    EXPECT_TRUE(editor.moved());
    EXPECT_EQ(QVariantList({120, 138, 145, 157, 170}), editor.limits());
    editor.moveLimit(3, 100);
    editor.moveLimit(5, 999);
    editor.moveLimit(1, 0);
    EXPECT_EQ(QVariantList({30, 138, 139, 157, 182}), editor.limits());
    editor.moveLimit(1, 500);
    EXPECT_EQ(137, editor.limits().first().toInt());
    EXPECT_EQ(3, HeartZones::current().zoneOf(139));
}

TEST_F(MobeatzHeartZoneEditorTest, ResetsMovedLimits) {
    HeartZoneEditor editor;
    ASSERT_EQ(QString(), editor.save("40", "58", "182"));
    editor.moveLimit(2, 138);
    editor.reset();
    EXPECT_FALSE(editor.moved());
    EXPECT_EQ(prototypeLimits, editor.limits());
}

TEST_F(MobeatzHeartZoneEditorTest, KeepsMovedLimitsOnlyAsLongAsTheyFitTheMaximum) {
    HeartZoneEditor editor;
    ASSERT_EQ(QString(), editor.save("40", "58", "182"));
    editor.moveLimit(5, 175);
    ASSERT_EQ(QString(), editor.save("41", "58", "182"));
    EXPECT_EQ(175, editor.limits().last().toInt());
    ASSERT_EQ(QString(), editor.save("41", "58", "170"));
    EXPECT_FALSE(editor.moved());
}

TEST_F(MobeatzHeartZoneEditorTest, SetsAgeRestingAndMaximumOfQz) {
    HeartZoneEditor editor;
    ASSERT_EQ(QString(), editor.save("40", "58", "182"));
    const QSettings stored;
    EXPECT_EQ(40, stored.value(QZSettings::age).toInt());
    EXPECT_EQ(58, stored.value(QZSettings::heart_rate_resting).toInt());
    EXPECT_TRUE(stored.value(QZSettings::heart_max_override_enable).toBool());
    EXPECT_EQ(182, stored.value(QZSettings::heart_max_override_value).toInt());
}
