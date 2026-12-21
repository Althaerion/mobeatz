#include "heartzones.h"

#include "qzsettings.h"
#include <QSettings>
#include <QStringList>
#include <QtMath>

HeartZones::HeartZones(int maximum, int resting) : m_maximum(maximum) {
    for (const double part : {0.5, 0.6, 0.7, 0.8, 0.9})
        m_limits.append(qRound(resting + part * (maximum - resting)));
}

HeartZones HeartZones::current() {
    const int age = QSettings().value(QZSettings::age, QZSettings::default_age).toInt();
    return HeartZones(qRound(208 - 0.7 * age));
}

int HeartZones::zoneOf(double heart) const {
    if (!(heart > 0))
        return 0;
    int zone = 1;
    while (zone < m_limits.size() && qRound(heart) >= m_limits.at(zone))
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
