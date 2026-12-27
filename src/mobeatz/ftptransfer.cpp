#include "ftptransfer.h"

#include "appfunctions.h"
#include "bodydata.h"
#include "devices/bluetoothdevice.h"
#include "heartzones.h"
#include "qzsettings.h"

#include <QSettings>
#include <algorithm>
#include <cmath>

namespace {

constexpr int needed = 3;             // values in a row that say the same
constexpr double tolerance = 1;       // percent of the FTP: the bike sends whole ones, rounded or cut off
constexpr double leastPercent = 25;   // below, one percent more or less is too much of the FTP
constexpr double leastAlone = 40;     // the same if the FTP before is not known

double percentOf(const IcgBike::Live &live, double ftp) { return live.power * 100.0 / ftp; }
bool fits(const IcgBike::Live &live, double ftp) { return std::abs(live.ftpPercent - percentOf(live, ftp)) <= tolerance; }

/** The FTP that the last values were computed with. NaN if there are too few or they do not agree. */
double commonFtp(const QVector<IcgBike::Live> &values) {
    if (values.size() < needed)
        return NAN;
    const QVector<IcgBike::Live> last = values.mid(values.size() - needed);
    QVector<double> ftps;
    for (const IcgBike::Live &live : last)
        ftps.append(live.power * 100.0 / live.ftpPercent);
    std::sort(ftps.begin(), ftps.end());
    const double middle = ftps.at(needed / 2);
    const bool same = std::all_of(last.begin(), last.end(), [middle](const IcgBike::Live &live) { return fits(live, middle); });
    return same ? middle : NAN;
}

bool ageEntered() {
    const QSettings settings;
    return settings.value(HeartZones::ageKey).toInt() > 0 ||
           (settings.contains(QZSettings::age) && settings.value(QZSettings::age).toInt() != int(QZSettings::default_age));
}

} // namespace

void FtpTransfer::readPerson() {
    const double ftp = BodyData::number(QZSettings::ftp), weight = BodyData::number(QZSettings::weight);
    QStringList missing;
    if (std::isnan(ftp))
        missing.append(QStringLiteral("FTP"));
    if (std::isnan(weight))
        missing.append(QStringLiteral("Gewicht"));
    if (!ageEntered())
        missing.append(QStringLiteral("Alter"));
    m_obstacle.clear();
    m_contents.clear();
    if (!missing.isEmpty()) {
        m_obstacle = QStringLiteral("Dafür fehlen noch: %1.").arg(missing.join(QStringLiteral(", ")));
        return;
    }
    m_person = {HeartZones::currentAge(), qRound(weight), qRound(ftp), HeartZones::current().maximum()};
    m_contents = QStringLiteral("FTP %1 W, Alter %2, Gewicht %3 kg, Maximalpuls %4")
                     .arg(m_person.ftp).arg(m_person.age).arg(m_person.weight).arg(m_person.maximumHeart);
}

void FtpTransfer::update(bluetoothdevice *device, qint64 now) {
    const QVariantList before{m_offered, m_possible, m_obstacle, m_contents, m_state, m_result};
    m_now = now;
    const bool connected = device && device->connected();
    if (m_state == QStringLiteral("checking") && (!connected || device != m_device))
        finish(QStringLiteral("unclear"), QStringLiteral("Nicht prüfbar: Die Verbindung zum Rad ist abgebrochen."));
    else if (device && device != m_device)
        finish(QString(), QString());
    if (device != m_device || !connected)
        m_values.clear();
    m_device = device;
    IcgBike *bike = connected ? dynamic_cast<IcgBike *>(device) : nullptr;
    if (bike != m_bike)
        m_liveCount = bike ? bike->liveCount() : 0;
    m_bike = bike;

    m_offered = connected && device->deviceType() == BIKE && AppFunctions::isOn(QStringLiteral("ftpTransfer"));
    m_possible = m_offered && bike && bike->takesUserData();
    readPerson();
    if (bike)
        readValues();
    if (m_state == QStringLiteral("checking"))
        judge();
    if (before != QVariantList{m_offered, m_possible, m_obstacle, m_contents, m_state, m_result})
        emit changed();
}

void FtpTransfer::send() {
    readPerson();
    if (m_state == QStringLiteral("checking") || !m_possible || !m_device || !m_obstacle.isEmpty() ||
        !AppFunctions::isOn(QStringLiteral("ftpTransfer")) || !m_bike->send(m_person))
        return;
    m_state = QStringLiteral("checking");
    m_result = QStringLiteral("Gesendet. Tritt kräftig weiter, die App prüft gerade, ob das Rad den Wert übernimmt.");
    m_sentAt = m_now;
    m_sentFtp = m_person.ftp;
    m_ftpBefore = commonFtp(m_values);
    m_values.clear();
    m_telling.clear();
    m_silent = true;
    m_withoutShare = false;
    emit changed();
}

void FtpTransfer::readValues() {
    if (m_bike->liveCount() == m_liveCount)
        return;
    m_liveCount = m_bike->liveCount();
    const IcgBike::Live live = m_bike->live();
    m_silent = false;
    if (live.power > 0 && live.ftpPercent == 0)
        m_withoutShare = true;
    if (live.power <= 0 || live.ftpPercent < leastPercent)
        return;
    m_values.append(live);
    if (m_values.size() > 60)
        m_values.removeFirst();
    if (m_state != QStringLiteral("checking"))
        return;
    const bool telling = std::isnan(m_ftpBefore)
                             ? percentOf(live, m_sentFtp) >= leastAlone
                             : std::abs(percentOf(live, m_ftpBefore) - percentOf(live, m_sentFtp)) > 2 * tolerance;
    if (telling)
        m_telling.append(live);
}

void FtpTransfer::judge() {
    const QVector<IcgBike::Live> last = m_telling.mid(qMax(0, m_telling.size() - needed));
    if (last.size() == needed &&
        std::all_of(last.begin(), last.end(), [this](const IcgBike::Live &live) { return fits(live, m_sentFtp); })) {
        if (std::isnan(m_ftpBefore)) // it may have been this one all along
            finish(QStringLiteral("unclear"), QStringLiteral("Nicht prüfbar: Das Rad rechnet mit etwa %1 W, aber vor dem "
                                                             "Senden kamen keine Werte zum Vergleich.").arg(m_sentFtp));
        else
            finish(QStringLiteral("taken"), QStringLiteral("Übernommen: Das Rad rechnet jetzt mit etwa %1 W.").arg(m_sentFtp));
        return;
    }
    if (m_now - m_sentAt < checkTime)
        return;
    const double ftp = commonFtp(m_telling);
    if (!std::isnan(ftp)) {
        finish(QStringLiteral("notTaken"), QStringLiteral("Nicht übernommen: Das Rad rechnet weiter mit etwa %1 W.").arg(qRound(ftp)));
        return;
    }
    QString reason;
    if (m_silent)
        reason = QStringLiteral("Das Rad sendet keine Werte mehr.");
    else if (m_telling.size() >= needed)
        reason = QStringLiteral("Der FTP-Anteil des Rads passt zu keinem festen FTP.");
    else if (m_withoutShare && m_values.isEmpty())
        reason = QStringLiteral("Das Rad sendet keinen FTP-Anteil.");
    else if (std::abs(m_ftpBefore / m_sentFtp - 1) < 0.03) // false for NaN
        reason = QStringLiteral("Das Rad rechnete schon vorher mit etwa %1 W.").arg(qRound(m_ftpBefore));
    else
        reason = QStringLiteral("Dafür war zu wenig Leistung da. Tritt nach dem Senden eine halbe Minute kräftig weiter.");
    finish(QStringLiteral("unclear"), QStringLiteral("Nicht prüfbar: ") + reason);
}

void FtpTransfer::finish(const QString &state, const QString &result) {
    m_state = state;
    m_result = result;
}
