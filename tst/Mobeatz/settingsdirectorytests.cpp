#include "Tools/testsettings.h"
#include "appfunctions.h"
#include "homeform.h"
#include "settingsdirectory.h"

#include <QTranslator>
#include <gtest/gtest.h>

class MobeatzSettingsDirectoryTest : public testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("MobeatzSettingsDirectory")};
    AppFunctions functions;
    SettingsDirectory directory;
    QTranslator german;

    MobeatzSettingsDirectoryTest() {
        settings.qsettings.clear();
        settings.qsettings.sync();
        settings.activate();
        EXPECT_TRUE(german.load(QStringLiteral(":/translations/translations/qdomyos-zwift_de")));
        QCoreApplication::installTranslator(&german);
    }
    static QStringList values(const QVariantList &list, const char *key) {
        QStringList values;
        for (const QVariant &entry : list)
            values << entry.toMap().value(key).toString();
        return values;
    }
    static QVariantMap entry(const QVariantList &list, const QString &key) {
        for (const QVariant &entry : list)
            if (entry.toMap().value("key") == key)
                return entry.toMap();
        return {};
    }
};

TEST_F(MobeatzSettingsDirectoryTest, ListsOnlySectionsOfFunctionsThatAreOn) {
    const QStringList preset = values(directory.sections(), "name");
    for (const char *name : {"General Options", "Heart Rate Options", "Elliptical Options", "Training Program Options"})
        EXPECT_TRUE(preset.contains(name)) << name;
    for (const char *name : {"Bike Options", "Treadmill Options", "Rower Options", "Peloton Options", "Zwift Options",
                             "Garmin Options", "Tacx Neo Options", "MQTT Settings"})
        EXPECT_FALSE(preset.contains(name)) << name;
    functions.switchOn("bike");
    EXPECT_TRUE(values(directory.sections(), "name").contains("Bike Options"));
}

TEST_F(MobeatzSettingsDirectoryTest, NamesSectionsAndSettingsInTheLanguageOfTheApp) {
    QString title;
    for (const QVariant &section : directory.sections())
        if (section.toMap()["name"] == "Heart Rate Options")
            title = section.toMap()["title"].toString();
    EXPECT_EQ(QCoreApplication::translate("settings", "Heart Rate Options"), title);
    EXPECT_NE("Heart Rate Options", title);
    const QVariantMap age = entry(directory.settingsIn("General Options"), "age");
    EXPECT_EQ("Alter des Fahrers", age["name"].toString());
}

TEST_F(MobeatzSettingsDirectoryTest, LeavesOutSettingsOfFunctionsThatAreOffInsideASharedSection) {
    EXPECT_TRUE(entry(directory.settingsIn("Advanced Settings"), "strava_suffix").isEmpty());
    EXPECT_FALSE(entry(directory.settingsIn("Advanced Settings"), "watt_gain").isEmpty());
    functions.switchOn("strava");
    EXPECT_FALSE(entry(directory.settingsIn("Advanced Settings"), "strava_suffix").isEmpty());
}

TEST_F(MobeatzSettingsDirectoryTest, SearchFindsSettingsOfFunctionsThatAreOffAndSaysSo) {
    QVariantMap hit = entry(directory.search("strava Upload"), "strava_upload_mode");
    ASSERT_FALSE(hit.isEmpty());
    EXPECT_FALSE(hit["on"].toBool());
    EXPECT_EQ("strava", hit["functionId"].toString());
    EXPECT_EQ("Strava", hit["functionName"].toString());
    functions.switchOn("strava");
    EXPECT_TRUE(entry(directory.search("strava Upload"), "strava_upload_mode")["on"].toBool());

    EXPECT_FALSE(entry(directory.search("alter"), "age").isEmpty());
    EXPECT_TRUE(directory.search("  ").isEmpty());
    EXPECT_TRUE(directory.search("gibtesnicht").isEmpty());
}

TEST_F(MobeatzSettingsDirectoryTest, DoesNotOfferTheVoiceOfQz) {
    EXPECT_TRUE(directory.search("tts_enabled").isEmpty());
    EXPECT_FALSE(directory.showsSetting("tts_enabled"));
    EXPECT_FALSE(directory.showsSection(QCoreApplication::translate("settings", "TTS (Text to Speech) Settings 🔊")));
}

TEST_F(MobeatzSettingsDirectoryTest, SearchPutsWhatIsOnFirst) {
    const QStringList on = values(directory.search("puls"), "on");
    ASSERT_GT(on.count("true"), 0);
    EXPECT_EQ(on.lastIndexOf("true"), on.count("true") - 1);
}

TEST_F(MobeatzSettingsDirectoryTest, TellsThePagesOfQzWhatToShow) {
    EXPECT_FALSE(directory.showsSetting("peloton_gain"));
    EXPECT_FALSE(directory.showsSetting("tile_target_peloton_resistance_enabled"));
    EXPECT_FALSE(directory.showsSetting("dircon_id")); // through its parent, the switch of the virtual device
    EXPECT_TRUE(directory.showsSetting("age"));
    EXPECT_TRUE(directory.showsSetting("not_in_the_catalog"));
    EXPECT_FALSE(directory.showsSection(QCoreApplication::translate("settings", "Bike Options")));
    EXPECT_FALSE(directory.showsSection(QCoreApplication::translate("settings", "Garmin Options") + "\U0001F947"));
    EXPECT_FALSE(directory.showsSection(QCoreApplication::translate("settings", "Video 🎥")));
    EXPECT_TRUE(directory.showsSection(QCoreApplication::translate("settings", "General Options")));
    EXPECT_TRUE(directory.showsSection("Unknown"));
    // A crosstrainer is in this section too
    EXPECT_TRUE(directory.showsSection(QCoreApplication::translate("settings", "Toorx/iConsole Options")));
    functions.switchOn("bike");
    EXPECT_TRUE(directory.showsSection(QCoreApplication::translate("settings", "Bike Options")));
}
