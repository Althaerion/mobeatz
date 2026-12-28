#include "appfunctions.h"

#include "qzsettings.h"

#include <QSettings>

namespace {
const QString stateKey = QStringLiteral("mobeatz/functions/");
const QString keptKey = QStringLiteral("mobeatz/kept/"); // the values of the person while a function is off
const QString wizardDone = QStringLiteral("mobeatz/wizard_done");
const QString voiceTold = QStringLiteral("mobeatz/voice_replaced"); // present until it was told
const QString neverSet = QStringLiteral("@never-set"); // kept for a setting that QZ had not stored

const QString disabled = QStringLiteral("Disabled");
const QString devices = QStringLiteral("devices");
const QString sensors = QStringLiteral("sensors");
const QString services = QStringLiteral("services");
const QString extras = QStringLiteral("extras");
const QString beta = QStringLiteral("beta");
} // namespace

// A setting that fits several entries belongs to the longest one, an exact name wins. What is in no entry is always
// shown. The order is that of the wizard.
const QVector<AppFunction> &AppFunctions::table() {
    using Q = QZSettings;
    // {id, group, name, text, on at first, restart, menu, metrics, sections, settings, off}
    static const QVector<AppFunction> functions = {
        {"elliptical", devices, "Crosstrainer", "Auch Trainer, die sich als Laufband melden", true, true, {}, {},
         {"Elliptical Options", "iConcept Elliptical Options", "Life Fitness 95xi (CSAFE)"},
         {"proform_elliptical_ip", "csafe_elliptical_port", "iconsole_elliptical"},
         {{Q::ftms_elliptical, disabled}, {Q::proform_elliptical_ip, ""}, {Q::csafe_elliptical_port, ""}}},
        // ftms_treadmill stays: a crosstrainer that reports itself as a treadmill may be chosen with it
        {"treadmill", devices, "Laufband", "Tempo, Steigung, Laufwerte", false, true, {}, {},
         {"Treadmill Options", "Treadmill Inclination Overrides", "Toorx/iConsole Options"},
         {"treadmill_*", "tile_preset_speed_*", "tile_ground_contact_*", "tile_vertical_oscillation_*",
          "tile_instantaneous_stride_length_*", "tile_grade_adjusted_pace_*", "tile_step_count_*",
          "shortcut_preset_speed_*", "applewatch_as_treadmill_speed", "fakedevice_treadmill", "pacef_*",
          "pace_default", "stryd_*", "power_sensor_as_treadmill", "cadence_sensor_as_treadmill",
          "real_inclination_to_virtual_treamill_bridge"},
         {{Q::proformtreadmillip, ""}, {Q::nordictrack_2950_ip, ""}, {Q::fakedevice_treadmill, false}}},
        {"bike", devices, "Fahrrad", "Heimtrainer und Rollentrainer, mit Gängen", false, true, {}, {"gear"},
         {"Bike Options", "Automatic Virtual Shifting", "Custom Inclination to Resistance Table", "NordicTrack",
          "Saris/Cycleops Hammer trainer Options", "Snode Bike Options", "Tacx Neo Options", "Toputure Bikes",
          "Trixter X-Dream Bike Options (Windows/Linux only)", "Wahoo Options"},
         {"bike_*", "gears_*", "gear_*", "antbike", "android_antbike", "applewatch_fakedevice", "toorx_bike*",
          "tile_gears_*", "tile_biggears_*", "tile_erg_mode_*", "tile_auto_virtual_shifting_*", "shortcut_gears_*",
          "shortcut_biggears_*", "shortcut_avs_*", "shortcut_erg_mode", "power_sensor_as_bike",
          "cadence_sensor_as_bike", "speed_sensor_as_bike", "cscbike_*"},
         {{Q::ftms_bike, disabled},
          {Q::tdf_10_ip, ""},
          {Q::proformtdf1ip, ""},
          {Q::proformtdf4ip, ""},
          {Q::freebeat_serialport, ""},
          {Q::daum_serialport, ""},
          {Q::computrainer_serialport, ""},
          {Q::volava_usb_serialport, ""},
          {Q::kettler_usb_serialport, ""},
          {Q::trixter_xdream_bike_enabled, false},
          {Q::antbike, false},
          {Q::android_antbike, false},
          {Q::applewatch_fakedevice, false},
          {Q::automatic_virtual_shifting_enabled, false}}},
        {"rower", devices, "Rudergerät", "Schläge und Zeit pro 500 Meter", false, true, {}, {},
         {"Rower Options"},
         {"tile_strokes_*", "tile_pace_last500m_*", "fakedevice_rower", "iconsole_rower"},
         {{Q::ftms_rower, disabled},
          {Q::csafe_rower, ""},
          {Q::proform_rower_ip, ""},
          {Q::waterrower_usb, false},
          {Q::fakedevice_rower, false}}},

        {"heartBelt", sensors, "Pulsgurt", "Puls, Pulszonen und Effizienz", true, true, {"zones"},
         {"heart", "averageHeart", "maximumHeart", "heartZone", "zoneTime1", "zoneTime2", "zoneTime3", "zoneTime4",
          "zoneTime5", "heartVariability", "efficiency"},
         {"Heart Rate Options"},
         {"ant_heart*", "tile_heart_*", "tile_hr_time_in_zone_*", "tile_hrv_*"},
         {{Q::heart_rate_belt_name, disabled}, {Q::ant_heart, false}}},
        {"cadenceSensor", sensors, "Trittfrequenz- und Temposensor", "Für Geräte, die selbst nichts melden", false,
         true, {}, {},
         {"Cadence Sensor Options", "Speed Sensor Options"},
         {"rogue_echo_bike"},
         {{Q::cadence_sensor_name, disabled}, {Q::speed_sensor_name, disabled}}},
        {"powerSensor", sensors, "Leistungssensor", "Wattwerte von einem eigenen Sensor", false, true, {}, {},
         {"Power Sensor Options"},
         {},
         {{Q::power_sensor_name, disabled}}},
        // QZ has no setting for it, bluetooth.cpp asks isOn()
        {"coreSensor", sensors, "Temperatursensor CORE", "Körpertemperatur und Hitzebelastung", false, true, {},
         {"coreTemperature", "skinTemperature", "heatStrain"},
         {},
         {"tile_coretemperature_*", "tile_heat_time_in_zone_*"},
         {}},

        // Sent by healthconnect.cpp, which asks isOn()
        {"healthConnect", services, "Health Connect", "Trainings an Google Fit, Samsung Health und andere geben, Gewicht und Größe abgleichen", true,
         false, {"healthConnect"}, {}, {}, {}, {}},
        {"strava", services, "Strava", "Trainings nach dem Ende hochladen", false, false, {"strava"}, {}, {},
         {"strava_*", "powr_sensor_running_cadence_half_on_strava"},
         {{Q::strava_upload_mode, disabled, false}}},
        {"garmin", services, "Garmin", "Trainings hochladen, geplante Trainings laden", false, true, {"garmin"}, {},
         {"Garmin Options", "Garmin"},
         {"garmin_*", "fit_file_garmin_*", "ant_garmin", "ant_cadence", "ant_speed_*"},
         {{Q::garmin_upload_enabled, false}, {Q::garmin_companion, false}, {Q::ant_cadence, false}}},
        {"intervals", services, "Intervals.icu", "Trainings hochladen, geplante Trainings laden", false, true,
         {"intervals"}, {},
         {"Intervals.icu"},
         {"intervalsicu_*"},
         {{Q::intervalsicu_upload_enabled, false, false},
          {Q::intervalsicu_accesstoken, ""},
          {Q::intervalsicu_refreshtoken, ""}}},
        {"peloton", services, "Peloton", "Kurse und Peloton-Widerstand", false, true, {"peloton"},
         {"pelotonResistance"},
         {"Peloton Options", "Peloton"},
         {"peloton_*", "pzp_*", "tile_peloton_*", "tile_target_peloton_resistance_*", "shortcut_peloton_*",
          "bike_cadence_sensor", "tacx_neo2_peloton", "history_chart_peloton_resistance_order"},
         {{Q::peloton_username, "username"},
          {Q::peloton_password, "password"},
          {Q::peloton_current_user_id, ""},
          {Q::peloton_accesstoken, ""},
          {Q::peloton_refreshtoken, ""},
          {Q::peloton_workout_ocr, false},
          {Q::peloton_companion_workout_ocr, false},
          {Q::peloton_bike_ocr, false},
          {Q::bike_cadence_sensor, false}}},
        {"virtualDevice", services, "Zwift und andere Apps", "Mobeatz gibt sich dort als Trainer aus", false, true, {},
         {},
         {"Zwift Options", "Zwift Devices Options", "Rouvy Options", "OpenBikeControl"},
         {"zwift_*", "zwiftplay_*", "rouvy_*", "mywhoosh_*", "virtual_device_*", "virtualbike_*", "dircon_*",
          "wahoo_rgt_dircon", "race_mode", "run_cadence_sensor", "bike_power_sensor", "watt_bike_emulator",
          "bike_heartrate_service", "gears_zwift_ratio"},
         {{Q::virtual_device_enabled, false, false},
          {Q::zwift_username, ""},
          {Q::zwift_ocr, false},
          {Q::zwift_workout_ocr, false},
          {Q::zwift_ocr_climb_portal, false},
          {Q::zwift_click, false},
          {Q::zwift_play, false},
          {Q::mywhoosh_link_enabled, false}}},
        {"homeAutomation", services, "MQTT und OSC", "Werte an die Haussteuerung und andere Programme senden", false,
         true, {}, {},
         {"MQTT Settings", "OSC Settings"},
         {"mqtt_*", "osc_*"},
         {{Q::mqtt_host, ""}, {Q::OSC_ip, ""}}},

        {"targets", extras, "Vorgaben", "Trainings mit Zielwerten nachfahren", true, false, {"targets"},
         {"targetCadence", "targetResistance", "planTarget", "planRemaining", "planDeviation", "planNext", "planSection",
          "planTotalRemaining"},
         {"Training Program Options"},
         {"tile_target*", "tile_pid_hr_*", "tile_remainingtimetrainprogramrow_*", "tile_nextrowstrainprogram_*",
          "treadmill_pid_heart_*", "trainprogram_*", "pid_heart_zone_erg_mode_watt_step", "shortcut_target_*",
          "shortcut_pid_hr_*", "shortcut_remaining_time_*"},
         {{Q::treadmill_pid_heart_zone, disabled},
          {Q::treadmill_pid_heart_min, 0},
          {Q::treadmill_pid_heart_max, 0},
          {Q::trainprogram_random, false}}},
        {"history", extras, "Historie", "Gespeicherte Trainings ansehen und vergleichen", true, false, {"history"},
         {"templateGap", "templateEfficiency"},
         {"Workout History Charts"},
         {},
         {}},
        // Announcements asks isOn()
        {"announcements", extras, "Ansagen", "Eine Stimme sagt Wechsel, Hälfte und Ende an, Musik wird kurz leiser",
         false, false, {}, {}, {}, {}, {}},
        // QZ reads out values. Retired: with the announcements two voices would talk
        {"speech", {}, "Sprachansagen", {}, false, false, {}, {},
         {"TTS (Text to Speech) Settings 🔊"},
         {"tts_*"},
         {{Q::tts_enabled, false}}},
        {"routes", extras, "Karten, Strecken und Videos", "GPX-Strecken abfahren", false, false, {}, {},
         {"Maps 🗺️", "Video 🎥"},
         {},
         {}},
        {"accessories", extras, "Zubehör", "Ventilator, Steigungsheber, Lenkung, Schaltgriffe", false, true, {}, {},
         {"Accessories", "GEM Module Options", "Shimano Di2 Options", "Thinkrider Options", "CYCPLUS Options"},
         {"sram_axs_controller", "tile_fan_*", "tile_ext_incline_*", "tile_steering_angle_*", "shortcut_fan_*",
          "shortcut_ext_incline_*"},
         {{Q::elite_rizer_name, disabled},
          {Q::elite_sterzo_smart_name, disabled},
          {Q::fitmetria_fanfit_enable, false},
          {Q::ftms_accessory_name, disabled},
          {Q::sram_axs_controller, false},
          {Q::shimano_di2_controller, false},
          {Q::cycplus_bc2_controller, false},
          {Q::thinkrider_controller, false},
          {Q::gem_module_inclination, false}}},

        // Untried functions, off at first and without a restart. Each comes with its ticket, in this order: Watt
        // halten, Puls halten, Musiktakt, Stufenvorschlag, FTP ans Rad senden
        // PowerControl asks isOn()
        {"powerHold", beta, "Watt halten", "Hält die Watt über den Widerstand", false, false, {}, {}, {}, {}, {}},
        // PulseControl asks isOn(). The id is from the time it was called Pulsregelung
        {"pulseControl", beta, "Puls halten", "Hält den Puls über den Widerstand", false, false, {}, {}, {}, {}, {}},
        // MusicBeat asks isOn()
        {"musicBeat", beta, "Musiktakt", "Erkennt den Takt deiner Musik aus dem Ton des Handys, mit dem Mikrofon oder durch Mittippen", false,
         false, {}, {"musicBeat"}, {}, {}, {}},
        // LevelSuggestion asks isOn()
        {"levelSuggestion", beta, "Stufenvorschlag", "Sagt dir am Rad, welche Stufe zu deiner Farbe passt", false, false, {}, {}, {}, {}, {}},
        // FtpTransfer and IcgBike ask isOn()
        {"ftpTransfer", beta, "FTP ans Rad senden", "Gibt einem Rad von ICG beim Verbinden FTP, Alter, Gewicht und Maximalpuls", false, false, {}, {}, {}, {}, {}},
    };
    return functions;
}

bool AppFunctions::isOn(const QString &id) {
    for (const AppFunction &function : table())
        if (function.id == id)
            return !function.retired() && QSettings().value(stateKey + id, function.onAtFirst).toBool();
    return true;
}

QVariantList AppFunctions::list() const {
    QVariantList list;
    for (const AppFunction &function : table()) {
        if (function.retired())
            continue;
        list << QVariantMap{{"id", function.id},     {"group", function.group}, {"name", function.name},
                            {"text", function.text}, {"on", isOn(function.id)}};
    }
    return list;
}

bool AppFunctions::voiceReplaced() const { return QSettings().contains(voiceTold); }

void AppFunctions::voiceReplacementSeen() {
    QSettings().remove(voiceTold);
    emit changed();
}

bool AppFunctions::firstStart() const { return !QSettings().value(wizardDone).toBool(); }

QStringList AppFunctions::select(const QStringList &ids) {
    QStringList restart;
    QSettings settings;
    for (const AppFunction &function : table()) {
        const bool on = !function.retired() && ids.contains(function.id);
        settings.setValue(stateKey + function.id, on);
        if ((on ? restore(function) : quiet(function)) && function.restart)
            restart << function.name;
    }
    settings.setValue(wizardDone, true);
    emit changed();
    return restart;
}

QStringList AppFunctions::switchOn(const QString &id) {
    QStringList ids(id);
    for (const AppFunction &function : table())
        if (isOn(function.id))
            ids << function.id;
    return select(ids);
}

void AppFunctions::switchOff(const QString &id) {
    QStringList ids;
    for (const AppFunction &function : table())
        if (function.id != id && isOn(function.id))
            ids << function.id;
    select(ids);
}

void AppFunctions::skip() {
    QSettings().setValue(wizardDone, true);
    emit changed();
}

bool AppFunctions::isMetricVisible(const QString &id) {
    for (const AppFunction &function : table())
        if (function.metrics.contains(id) && !isOn(function.id))
            return false;
    return true;
}

bool AppFunctions::isMenuVisible(const QString &id) const {
    for (const AppFunction &function : table())
        if (function.menu.contains(id) && !isOn(function.id))
            return false;
    return true;
}

void AppFunctions::enforce() {
    // Until build 41, or in a backup or profile from then
    const QString voice = stateKey + QStringLiteral("speech");
    if (QSettings().value(voice).toBool()) {
        QSettings().setValue(voice, false);
        QSettings().setValue(voiceTold, true);
        emit changed();
    }
    for (const AppFunction &function : table())
        if (!isOn(function.id))
            quiet(function);
}

bool AppFunctions::quiet(const AppFunction &function) {
    QSettings settings;
    bool written = false;
    for (const AppFunction::Off &off : function.off) {
        const bool stored = settings.contains(off.key);
        // As text: the file of the settings gives back only texts
        if (stored ? settings.value(off.key).toString() == off.value.toString() : off.isDefault)
            continue;
        settings.setValue(keptKey + off.key, stored ? settings.value(off.key) : neverSet);
        settings.setValue(off.key, off.value);
        emit settingWritten(off.key, off.value);
        written = true;
    }
    return written;
}

bool AppFunctions::restore(const AppFunction &function) {
    QSettings settings;
    bool written = false;
    for (const AppFunction::Off &off : function.off) {
        if (!settings.contains(keptKey + off.key))
            continue;
        const QVariant kept = settings.value(keptKey + off.key);
        settings.remove(keptKey + off.key);
        if (kept.toString() == neverSet) {
            settings.remove(off.key);
        } else {
            settings.setValue(off.key, kept);
            emit settingWritten(off.key, kept);
        }
        written = true;
    }
    return written;
}
