#include "Tools/testsettings.h"
#include "appfunctions.h"
#include "livemetric.h"
#include "qzsettings.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>
#include <gtest/gtest.h>

class MobeatzAppFunctionsTest : public testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("MobeatzAppFunctions")};
    AppFunctions functions;

    MobeatzAppFunctionsTest() {
        settings.qsettings.clear();
        settings.qsettings.sync();
        settings.activate();
    }
    static QStringList on() {
        QStringList ids;
        for (const AppFunction &function : AppFunctions::table())
            if (AppFunctions::isOn(function.id))
                ids << function.id;
        return ids;
    }
    static QVariant qz(const QString &key) { return QSettings().value(key); }
};

TEST_F(MobeatzAppFunctionsTest, StartsWithThePresetFunctions) {
    EXPECT_EQ(QStringList({"elliptical", "heartBelt", "healthConnect", "targets", "history"}), on());
    EXPECT_TRUE(functions.firstStart());
}

TEST_F(MobeatzAppFunctionsTest, SkippingKeepsThePresetAndEndsTheFirstStart) {
    const QStringList preset = on();
    functions.skip();
    EXPECT_EQ(preset, on());
    EXPECT_FALSE(functions.firstStart());
}

TEST_F(MobeatzAppFunctionsTest, KeepsTheChoiceForTheNextStart) {
    functions.select({"bike", "garmin"});
    EXPECT_EQ(QStringList({"bike", "garmin"}), on());
    EXPECT_FALSE(AppFunctions().firstStart());
}

TEST_F(MobeatzAppFunctionsTest, HidesMetricsAndMenuEntriesOfAFunctionThatIsOff) {
    EXPECT_TRUE(functions.isMetricVisible("heart"));
    EXPECT_TRUE(functions.isMenuVisible("zones"));
    functions.select({"elliptical"});
    for (const char *id : {"heart", "averageHeart", "maximumHeart", "heartZone", "zoneTime1", "zoneTime5", "efficiency",
                           "targetCadence", "pelotonResistance", "coreTemperature"})
        EXPECT_FALSE(functions.isMetricVisible(id)) << id;
    for (const char *id : {"zones", "history", "targets", "healthConnect", "peloton"})
        EXPECT_FALSE(functions.isMenuVisible(id)) << id;
    EXPECT_TRUE(functions.isMetricVisible("power"));
    EXPECT_TRUE(functions.isMenuVisible("trainer"));
}

TEST_F(MobeatzAppFunctionsTest, SwitchesServicesOffAndBringsTheirSettingsBack) {
    functions.select({"peloton", "strava", "garmin", "heartBelt", "virtualDevice"});
    QSettings store;
    store.setValue(QZSettings::peloton_username, "me@example.org");
    store.setValue(QZSettings::peloton_password, "secret");
    store.setValue(QZSettings::strava_upload_mode, "Request");
    store.setValue(QZSettings::garmin_upload_enabled, true);
    store.setValue(QZSettings::heart_rate_belt_name, "Belt");

    functions.select({"elliptical"});
    EXPECT_EQ("username", qz(QZSettings::peloton_username).toString());
    EXPECT_EQ("password", qz(QZSettings::peloton_password).toString());
    EXPECT_EQ("Disabled", qz(QZSettings::strava_upload_mode).toString());
    EXPECT_FALSE(qz(QZSettings::garmin_upload_enabled).toBool());
    EXPECT_EQ("Disabled", qz(QZSettings::heart_rate_belt_name).toString());
    EXPECT_FALSE(qz(QZSettings::virtual_device_enabled).toBool());

    // another start in between
    AppFunctions next;
    next.enforce();
    next.select({"peloton", "strava", "garmin", "heartBelt", "virtualDevice"});
    EXPECT_EQ("me@example.org", qz(QZSettings::peloton_username).toString());
    EXPECT_EQ("secret", qz(QZSettings::peloton_password).toString());
    EXPECT_EQ("Request", qz(QZSettings::strava_upload_mode).toString());
    EXPECT_TRUE(qz(QZSettings::garmin_upload_enabled).toBool());
    EXPECT_EQ("Belt", qz(QZSettings::heart_rate_belt_name).toString());
    // never set by the person: the default of QZ counts again
    EXPECT_FALSE(QSettings().contains(QZSettings::virtual_device_enabled));
}

TEST_F(MobeatzAppFunctionsTest, EveryValueOfEveryFunctionSurvivesBeingOff) {
    QStringList all;
    for (const AppFunction &function : AppFunctions::table())
        all << function.id;
    functions.select(all);
    QSettings store;
    for (const AppFunction &function : AppFunctions::table())
        for (const AppFunction::Off &off : function.off)
            store.setValue(off.key, "own " + off.key);
    functions.select({});
    for (const AppFunction &function : AppFunctions::table())
        for (const AppFunction::Off &off : function.off)
            EXPECT_EQ(off.value.toString(), qz(off.key).toString()) << off.key.toStdString();
    functions.enforce();
    functions.select(all);
    for (const AppFunction &function : AppFunctions::table())
        if (!function.retired())
            for (const AppFunction::Off &off : function.off)
                EXPECT_EQ("own " + off.key, qz(off.key).toString()) << off.key.toStdString();
}

TEST_F(MobeatzAppFunctionsTest, KeepsAValueWrittenWhileTheFunctionIsOff) {
    functions.select({});
    QSettings().setValue(QZSettings::garmin_upload_enabled, true); // a page or a profile of QZ
    functions.enforce();
    EXPECT_FALSE(qz(QZSettings::garmin_upload_enabled).toBool());
    functions.switchOn("garmin");
    EXPECT_TRUE(qz(QZSettings::garmin_upload_enabled).toBool());
}

TEST_F(MobeatzAppFunctionsTest, SaysWhatNeedsARestart) {
    functions.select({});
    EXPECT_EQ(QStringList(), functions.switchOn("strava"));
    EXPECT_EQ(QStringList(), functions.switchOn("peloton")); // no account yet
    QSettings().setValue(QZSettings::peloton_username, "me@example.org");
    EXPECT_EQ(QStringList("Peloton"), functions.select({}));
}

// The untried functions are a group of their own. Each ticket adds its own, so only what is built is named
TEST_F(MobeatzAppFunctionsTest, TheBetaGroupIsOffAtFirstAndKeepsTheChoiceOfBefore) {
    const auto beta = [this] {
        QStringList names;
        for (const QVariant &function : functions.list())
            if (function.toMap()["group"].toString() == "beta")
                names << function.toMap()["name"].toString() + (function.toMap()["on"].toBool() ? " an" : " aus");
        return names;
    };
    EXPECT_EQ(QStringList({"Watt halten aus", "Puls halten aus", "Musiktakt aus", "Stufenvorschlag aus", "FTP ans Rad senden aus"}), beta());
    // stored by the builds before, when it was called Pulsregelung
    QSettings().setValue("mobeatz/functions/pulseControl", true);
    EXPECT_EQ(QStringList({"Watt halten aus", "Puls halten an", "Musiktakt aus", "Stufenvorschlag aus", "FTP ans Rad senden aus"}), beta());
}

// Build 41 had a function for the values QZ reads out. Now Mobeatz has its own announcements, and only one talks
TEST_F(MobeatzAppFunctionsTest, TheVoiceOfQzIsSilentAndNoFunctionAnyMore) {
    for (const QVariant &function : functions.list())
        EXPECT_NE("speech", function.toMap()["id"].toString());
    EXPECT_FALSE(AppFunctions::isOn("announcements"));
    functions.enforce();
    EXPECT_FALSE(functions.voiceReplaced()) << "nobody misses it";
    functions.select({"speech", "announcements"});
    EXPECT_FALSE(AppFunctions::isOn("speech"));
    EXPECT_TRUE(AppFunctions::isOn("announcements"));
    QSettings().setValue(QZSettings::tts_enabled, true); // a page or a profile of QZ
    functions.enforce();
    EXPECT_FALSE(qz(QZSettings::tts_enabled).toBool());
}

TEST_F(MobeatzAppFunctionsTest, WhoHadSwitchedOnTheVoiceOfQzIsToldOnce) {
    QSettings().setValue("mobeatz/functions/speech", true);
    QSettings().setValue("mobeatz/functions/strava", true);
    QSettings().setValue(QZSettings::tts_enabled, true);
    int changes = 0;
    QObject::connect(&functions, &AppFunctions::changed, [&changes] { changes++; });
    functions.enforce();
    functions.enforce();
    EXPECT_EQ(1, changes);
    EXPECT_FALSE(qz(QZSettings::tts_enabled).toBool());
    EXPECT_FALSE(AppFunctions::isOn("announcements")) << "nothing new talks by itself";
    EXPECT_TRUE(AppFunctions::isOn("strava"));
    EXPECT_TRUE(functions.voiceReplaced());
    EXPECT_TRUE(AppFunctions().voiceReplaced()) << "until it was seen";
    functions.voiceReplacementSeen();
    EXPECT_FALSE(functions.voiceReplaced());
    AppFunctions next;
    next.enforce();
    EXPECT_FALSE(next.voiceReplaced());
}

// The table is typed by hand
TEST_F(MobeatzAppFunctionsTest, NamesOnlyThingsThatExist) {
    QFile catalogFile(":/settings-catalog.json"), page(":/settings.qml");
    ASSERT_TRUE(catalogFile.open(QFile::ReadOnly) && page.open(QFile::ReadOnly));
    const QJsonObject catalog = QJsonDocument::fromJson(catalogFile.readAll()).object();
    const QString source = QString::fromUtf8(page.readAll());
    QStringList keys;
    QHash<QString, QVariant> defaults;
    QSet<QString> sections, metrics, ids, offKeys, exact;
    for (const QJsonValue &entry : catalog["settings"].toArray()) {
        keys << entry.toObject()["key"].toString();
        sections << entry.toObject()["parent"].toString();
        defaults[keys.last()] = entry.toObject()["defaultValue"].toVariant();
    }
    for (const LiveMetricDefinition &metric : liveMetricDefinitions())
        metrics << metric.id;
    for (const AppFunction &function : AppFunctions::table()) {
        EXPECT_FALSE(ids.contains(function.id)) << function.id.toStdString();
        ids << function.id;
        for (const QString &metric : function.metrics)
            EXPECT_TRUE(metrics.contains(metric)) << metric.toStdString();
        for (const QString &section : function.sections)
            EXPECT_TRUE(sections.contains(section) || source.contains("qsTr(\"" + section + "\")"))
                << section.toStdString();
        for (const QString &setting : function.settings) {
            const bool prefix = setting.endsWith('*');
            const QString name = prefix ? setting.chopped(1) : setting;
            bool found = false;
            for (const QString &key : keys)
                found = found || (prefix ? key.startsWith(name) : key == name);
            EXPECT_TRUE(found) << setting.toStdString();
            EXPECT_FALSE(exact.contains(setting)) << setting.toStdString() << " twice";
            exact << setting;
        }
        for (const AppFunction::Off &off : function.off) {
            EXPECT_TRUE(keys.contains(off.key)) << off.key.toStdString();
            EXPECT_FALSE(offKeys.contains(off.key)) << off.key.toStdString() << " twice";
            offKeys << off.key;
            EXPECT_EQ(off.isDefault, defaults[off.key].toString() == off.value.toString()) << off.key.toStdString();
        }
    }
}
