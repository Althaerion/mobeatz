#include "heartzones.h"

#include "qzsettings.h"
#include <QSettings>
#include <QStringList>
#include <QtMath>

const QString HeartZones::ageKey = QStringLiteral("mobeatz/age");
const QString HeartZones::restingKey = QStringLiteral("mobeatz/resting_heart_rate");
const QString HeartZones::maximumKey = QStringLiteral("mobeatz/maximum_heart_rate");
const QString HeartZones::limitsKey = QStringLiteral("mobeatz/zone_limits");

namespace {
// Only writes what differs, this runs several times a second
void set(QSettings &settings, const QString &key, double value) {
    if (!settings.contains(key) || settings.value(key).toDouble() != value)
        settings.setValue(key, value);
}
} // namespace

HeartZones::HeartZones(int maximum, int resting) : m_maximum(maximum) {
    for (const double part : {0.5, 0.6, 0.7, 0.8, 0.9})
        m_limits.append(qRound(resting + part * (maximum - resting)));
}

int HeartZones::currentAge() {
    const QSettings settings;
    return settings.value(ageKey, settings.value(QZSettings::age, QZSettings::default_age)).toInt();
}

HeartZones HeartZones::current() {
    const QSettings settings;
    const int entered = settings.value(maximumKey).toInt();
    const int maximum = entered > 0 ? entered : qRound(208 - 0.7 * currentAge());
    HeartZones zones(maximum, settings.value(restingKey).toInt());
    zones.m_estimated = entered <= 0;

    QVector<int> moved;
    for (const QString &limit : settings.value(limitsKey).toStringList())
        moved.append(limit.toInt());
    // Moved limits count while they fit the maximum
    bool fits = moved.size() == zones.m_limits.size() && moved.last() <= maximum;
    for (int i = 1; fits && i < moved.size(); i++)
        fits = moved.at(i) > moved.at(i - 1);
    if (fits) {
        zones.m_limits = moved;
        zones.m_moved = true;
    }
    return zones;
}

int HeartZones::zoneOf(double heart, const QVector<int> &limits) {
    if (!(heart > 0))
        return 0;
    int zone = 1;
    while (zone < limits.size() && qRound(heart) >= limits.at(zone))
        zone++;
    return zone;
}

QString HeartZones::name(int zone) {
    static const QStringList names{QString(),
                                   QStringLiteral("Locker"),
                                   QStringLiteral("Grundlage"),
                                   QStringLiteral("Ausdauer"),
                                   QStringLiteral("Schwelle"),
                                   QStringLiteral("Maximum")};
    return names.value(zone);
}

// QZ has five zones too, but only the four limits between them, in percent of its own maximum heart rate. Half a beat
// below the limit: QZ then changes the zone where zoneOf() does, and shows the same whole beats.
void HeartZones::applyToQz() const {
    QSettings settings;
    const int age = settings.value(ageKey).toInt();
    if (age > 0 && settings.value(QZSettings::age, QZSettings::default_age).toInt() != age)
        settings.setValue(QZSettings::age, age);
    const int resting = settings.value(restingKey).toInt();
    if (resting > 0)
        set(settings, QZSettings::heart_rate_resting, resting);
    if (!settings.value(QZSettings::heart_max_override_enable).toBool())
        settings.setValue(QZSettings::heart_max_override_enable, true);
    set(settings, QZSettings::heart_max_override_value, m_maximum);

    const QString keys[] = {QZSettings::heart_rate_zone1, QZSettings::heart_rate_zone2, QZSettings::heart_rate_zone3,
                            QZSettings::heart_rate_zone4};
    for (int i = 0; i < 4; i++)
        set(settings, keys[i], (m_limits.at(i + 1) - 0.5) * 100 / m_maximum);
}
