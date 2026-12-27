#include "cycling.h"

#include "bodydata.h"
#include "devices/bluetoothdevice.h"
#include "livestate.h"
#include "qzsettings.h"

#include <QtMath>

namespace {
constexpr int count = 5;
// First and last percent of the colors. Red has no end, the last one is only for its picture
constexpr int first[count] = {0, 56, 76, 91, 106}, last[count] = {55, 75, 90, 105, 130};
constexpr double whiteTarget = 50, redTarget = 112;
} // namespace

QString Cycling::name(int zone) {
    static const QStringList names{QStringLiteral("Weiß"), QStringLiteral("Blau"), QStringLiteral("Grün"),
                                   QStringLiteral("Gelb"), QStringLiteral("Rot")};
    return names.value(zone - 1);
}

int Cycling::zoneOf(double percent) {
    if (percent < 0)
        return 0;
    int zone = 1;
    while (zone < count && percent >= first[zone])
        zone++;
    return zone;
}

double Cycling::placeOf(double percent) {
    const int zone = zoneOf(percent);
    return zone == 0 ? 0 : qMin(1.0, (percent - first[zone - 1]) / (last[zone - 1] - first[zone - 1]));
}

int Cycling::from(int zone) const {
    return zone < 1 || zone > count ? 0 : (first[zone - 1] * m_ftp + 99) / 100; // rounded up
}

double Cycling::targetPercent() const {
    if (m_targetZone == 0)
        return -1;
    if (m_targetZone == 1)
        return whiteTarget;
    if (m_targetZone == count)
        return redTarget;
    // The middle of the color, of its upper and of its lower third
    const double part = m_targetPart == Middle ? 1 / 2.0 : m_targetPart == Upper ? 5 / 6.0 : 1 / 6.0;
    return first[m_targetZone - 1] + part * (last[m_targetZone - 1] - first[m_targetZone - 1]);
}

int Cycling::targetPower() const { return m_targetZone == 0 ? 0 : qRound(targetPercent() * m_ftp / 100); }

void Cycling::choose(int zone) {
    if (m_ftp == 0 || zone < 1 || zone > count)
        return;
    const bool again = zone == m_targetZone && zone != 1 && zone != count;
    m_targetPart = !again ? Middle : m_targetPart == Middle ? Upper : m_targetPart == Upper ? Lower : Middle;
    m_targetZone = zone;
    emit changed();
}

void Cycling::update(const LiveState &live, bluetoothdevice *device) {
    const bool bike = device && device->connected() ? device->deviceType() == BIKE : m_bike;
    const double entered = BodyData::number(QZSettings::ftp);
    const int ftp = qIsFinite(entered) ? qRound(entered) : 0;
    const LiveMetric *power = live.metric(QStringLiteral("power"));
    const double percent = ftp > 0 && power->available() ? power->value() * 100 / ftp : -1;
    if (bike == m_bike && ftp == m_ftp && qFuzzyCompare(percent, m_percent))
        return;
    m_bike = bike;
    m_ftp = ftp;
    m_percent = percent;
    if (ftp == 0)
        m_targetZone = 0;
    emit changed();
}

void Cycling::trainingFinished() {
    m_targetZone = 0;
    emit changed();
}
