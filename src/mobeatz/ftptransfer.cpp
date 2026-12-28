#include "ftptransfer.h"

#include "appfunctions.h"
#include "devices/bluetoothdevice.h"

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

} // namespace

void FtpTransfer::readPerson() {
    QStringList missing;
    const IcgBike::UserData person = IcgBike::UserData::ofPerson(missing);
    m_obstacle.clear();
    m_contents.clear();
    if (!missing.isEmpty()) {
        m_obstacle = QStringLiteral("Dafür fehlen noch: %1.").arg(missing.join(QStringLiteral(", ")));
        return;
    }
    m_contents = QStringLiteral("FTP %1 W, Alter %2, Gewicht %3 kg, Maximalpuls %4")
                     .arg(person.ftp).arg(person.age).arg(person.weight).arg(person.maximumHeart);
}

void FtpTransfer::update(bluetoothdevice *device, qint64 now) {
    const QVariantList before{m_offered, m_possible, m_interrupts, m_obstacle, m_contents, m_state, m_result};
    m_now = now;
    const bool connected = device && device->connected();
    if (m_state == QStringLiteral("checking") && (!connected || device != m_device))
        finish(QStringLiteral("unclear"), QStringLiteral("Nicht prüfbar: Die Verbindung zum Rad ist abgebrochen."));
    else if (device && device != m_device && m_state != QStringLiteral("connecting"))
        finish(QString(), QString());
    if (device != m_device || !connected)
        m_values.clear();
    if (device != m_device) {
        m_bike = nullptr;
        m_answers = 0;
    }
    m_device = device;
    IcgBike *bike = connected ? dynamic_cast<IcgBike *>(device) : nullptr;
    if (bike != m_bike)
        m_liveCount = bike ? bike->liveCount() : 0;
    m_bike = bike;

    readPerson();
    if (bike) {
        bike->answer(); // if it was not possible before
        readAnswer();
        readValues();
    }
    if (m_state == QStringLiteral("connecting"))
        waitForQuestion(connected);
    else if (m_state == QStringLiteral("checking"))
        judge();
    // The bike is gone for some seconds after the tap, that shall not close anything
    const bool on = AppFunctions::isOn(QStringLiteral("ftpTransfer")), connecting = m_state == QStringLiteral("connecting");
    m_offered = on && (connecting || (connected && device->deviceType() == BIKE));
    m_possible = on && (connecting || (m_offered && bike && bike->takesUserData()));
    m_interrupts = device && !device->isPaused();
    if (before != QVariantList{m_offered, m_possible, m_interrupts, m_obstacle, m_contents, m_state, m_result})
        emit changed();
}

void FtpTransfer::send() {
    readPerson();
    if (m_state == QStringLiteral("connecting") || m_state == QStringLiteral("checking") || !m_possible || !m_device ||
        !m_obstacle.isEmpty() || !AppFunctions::isOn(QStringLiteral("ftpTransfer")))
        return;
    m_state = QStringLiteral("connecting");
    m_result = QStringLiteral("Das Rad wird neu verbunden, damit es nach deinem FTP fragt.");
    m_tappedAt = m_connectedAt = m_now;
    m_ftpBefore = commonFtp(m_values);
    m_values.clear();
    emit changed();
    emit connectionWanted();
}

void FtpTransfer::readAnswer() {
    if (m_bike->answers() == m_answers)
        return;
    m_answers = m_bike->answers();
    if (m_state != QStringLiteral("connecting"))
        m_ftpBefore = commonFtp(m_values);
    m_state = QStringLiteral("checking");
    m_result = QStringLiteral("Dein FTP ist unterwegs zum Rad. Tritt kräftig, dann prüft die App, ob das Rad ihn übernimmt.");
    m_sentAt = m_now;
    m_sentFtp = m_bike->answered().ftp;
    m_values.clear();
    m_telling.clear();
    m_silent = true;
    m_withoutShare = false;
}

void FtpTransfer::waitForQuestion(bool connected) {
    if (!connected)
        m_connectedAt = m_now;
    if (connected && m_now - m_connectedAt >= questionTime)
        finish(QStringLiteral("unclear"), QStringLiteral("Nicht gesendet: Das Rad hat nach dem Verbinden nicht nach deinem FTP gefragt."));
    else if (!connected && m_now - m_tappedAt >= connectTime)
        finish(QStringLiteral("unclear"), QStringLiteral("Nicht gesendet: Das Rad hat sich noch nicht wieder verbunden."));
}

void FtpTransfer::readValues() {
    if (m_bike->liveCount() == m_liveCount)
        return;
    m_liveCount = m_bike->liveCount();
    const IcgBike::Live live = m_bike->live();
    if (m_silent)
        m_valuesAt = m_now;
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
        // Without values from before it may have been this one all along, which is just as good
        finish(QStringLiteral("taken"), QStringLiteral("Übernommen: Das Rad rechnet jetzt mit etwa %1 W.").arg(m_sentFtp));
        return;
    }
    const bool late = m_now - m_sentAt >= longestCheck;
    if (!late && (m_silent || m_now - m_valuesAt < checkTime))
        return;
    const double ftp = commonFtp(m_telling);
    if (!std::isnan(ftp)) {
        finish(QStringLiteral("notTaken"), QStringLiteral("Nicht übernommen: Das Rad rechnet weiter mit etwa %1 W.").arg(qRound(ftp)));
        return;
    }
    QString reason;
    if (m_silent)
        reason = QStringLiteral("Das Rad sendet seit dem Verbinden keinen FTP-Anteil.");
    else if (m_withoutShare && m_values.isEmpty())
        reason = QStringLiteral("Das Rad sendet keinen FTP-Anteil.");
    else if (std::abs(m_ftpBefore / m_sentFtp - 1) < 0.03) // false for NaN
        reason = QStringLiteral("Das Rad rechnete schon vorher mit etwa %1 W.").arg(qRound(m_ftpBefore));
    else if (!late)
        return; // warming up, or the watts change too fast
    else if (m_telling.size() >= needed)
        reason = QStringLiteral("Der FTP-Anteil des Rads passt zu keinem festen FTP.");
    else
        reason = QStringLiteral("Dafür war zu wenig Leistung da.");
    finish(QStringLiteral("unclear"), QStringLiteral("Nicht prüfbar: ") + reason);
}

void FtpTransfer::finish(const QString &state, const QString &result) {
    m_state = state;
    m_result = result;
}
