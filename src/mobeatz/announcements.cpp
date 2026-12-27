#include "announcements.h"

#include "androidannouncer.h"
#include "appfunctions.h"
#include "livestate.h"
#include "qzsettings.h"

#include <QFile>
#include <QSettings>
#include <QtDebug>
#include <cmath>

namespace {

constexpr int warning = 10;       // seconds before the end of a section
constexpr int shortestWarned = 20; // a shorter section has only just been announced
constexpr int late = 2;           // so many seconds later "noch zehn Sekunden" is no longer true
constexpr int entering = 5;       // seconds, longer ago a section no longer lasts as long as it is
constexpr int roomForHalf = 15;   // to a change
constexpr int latestHalf = 60;    // later it is no half any more
constexpr int usualVolume = 70;   // %, at 100 % the voice is clearly louder than music
constexpr int lowMusicUpTo = 60;  // %

const QString volumeKey = QStringLiteral("mobeatz/announcement_volume");
const QString warningName = QStringLiteral("vorwarnung"), lastName = QStringLiteral("letzter"),
              halfName = QStringLiteral("haelfte"), fiveMinutesName = QStringLiteral("fuenf-minuten"),
              doneName = QStringLiteral("geschafft");

/** Name and sentence of all recordings. */
const QHash<QString, QString> &recordings() {
    static const QHash<QString, QString> all = [] {
        QHash<QString, QString> all;
        QFile file(QStringLiteral(":/mobeatz/ansagen/saetze.csv"));
        if (!file.open(QFile::ReadOnly))
            qWarning() << "Mobeatz: no list of the recordings";
        const QStringList lines = QString::fromUtf8(file.readAll()).split(QLatin1Char('\n'), Qt::SkipEmptyParts);
        for (const QString &line : lines.mid(1)) {
            const QStringList cells = line.split(QLatin1Char(';'));
            all.insert(cells.value(0), cells.value(1));
        }
        return all;
    }();
    return all;
}

QString durationText(int seconds) {
    const auto part = [](int count, const QString &one, const QString &many) {
        return count == 0 ? QString() : count == 1 ? QStringLiteral("eine ") + one : QString::number(count) + QLatin1Char(' ') + many;
    };
    QStringList parts{part(seconds / 3600, QStringLiteral("Stunde"), QStringLiteral("Stunden")),
                      part(seconds / 60 % 60, QStringLiteral("Minute"), QStringLiteral("Minuten")),
                      part(seconds % 60, QStringLiteral("Sekunde"), QStringLiteral("Sekunden"))};
    parts.removeAll(QString());
    QString text = parts.join(QStringLiteral(" und "));
    text[0] = text.at(0).toUpper();
    return text + QStringLiteral(" lang.");
}

} // namespace

Announcement Announcement::of(const PlanSection &section, bool withDuration) {
    // In the order of PlanSection::Kind
    static const struct {
        const char *file, *sentence;
    } targets[] = {{"zone-%1", "Jetzt Zone %1!"},
                   {"watt-%1", "Jetzt %1 Watt!"},
                   {"stufe-%1", "Jetzt Stufe %1!"},
                   {"tritte-%1", "Jetzt %1 Umdrehungen pro Minute!"}};
    Announcement announcement;
    announcement.files.append(QString::fromLatin1(targets[section.kind].file).arg(section.value));
    announcement.sentence = QString::fromLatin1(targets[section.kind].sentence).arg(section.value);
    if (withDuration) {
        announcement.files.append(QStringLiteral("dauer-%1s").arg(section.seconds));
        announcement.sentence += QLatin1Char(' ') + durationText(section.seconds);
    }
    for (const QString &file : qAsConst(announcement.files)) {
        if (!recordings().contains(file)) {
            announcement.files.clear();
            break;
        }
    }
    return announcement;
}

Announcement Announcement::operator+(const Announcement &next) const {
    return {files.isEmpty() || next.files.isEmpty() ? QStringList() : files + next.files,
            sentence + QLatin1Char(' ') + next.sentence};
}

// 2 dB for 10 %. The recordings are about as loud as music (-16 LUFS), which Android lowers by 14 dB: with 8 dB less the
// voice is hardly above it any more
Loudness Loudness::of(int volume) { return {std::pow(10., (volume - 100) / 100.), volume <= lowMusicUpTo}; }

int Announcements::volume() {
    return qBound(10, QSettings().value(volumeKey, usualVolume).toInt(), 100);
}

void Announcements::setVolume(int percent) {
    percent = qBound(10, percent, 100);
    if (percent == volume())
        return;
    QSettings().setValue(volumeKey, percent);
    emit volumeChanged();
}

Announcements::Announcements(LiveState &live, QObject *parent)
    : QObject(parent), m_live(live), m_output(AndroidAnnouncer::create()) {
    connect(live.plan(), &PlanState::loaded, this, &Announcements::begin);
    connect(live.plan(), &PlanState::aborted, this, [this] { m_output->stop(); });
    connect(live.targetTime(), &TargetTime::half, this, [this] { say(next(halfName)); });
    connect(live.targetTime(), &TargetTime::fiveMinutesLeft, this, [this] { say(next(fiveMinutesName)); });
    connect(live.targetTime(), &TargetTime::reached, this, [this] { say(next(doneName)); });
}

int Announcements::halfOf(const QVector<PlanSection> &sections) {
    int total = 0;
    for (const PlanSection &section : sections)
        total += section.seconds;
    const int half = (total + 1) / 2;
    int second = half, change = 0;
    for (const PlanSection &section : sections) {
        change += section.seconds;
        if (qAbs(second - change) < roomForHalf)
            second = change + roomForHalf;
    }
    return second - half <= qMin(latestHalf, total / 10) ? second : 0;
}

// Also comes in a running plan, when the trainer tells its highest level
void Announcements::begin() {
    if (m_live.plan()->started())
        return;
    if (m_index >= 0)
        m_output->stop();
    m_finished = false;
    m_index = -1;
    m_elapsed = 0;
    m_total = m_live.plan()->totalRemaining(); // 0 seconds are over
    QVector<PlanSection> sections;
    for (const QVariant &section : m_live.plan()->sections()) {
        PlanSection duration;
        duration.seconds = section.toMap()[QStringLiteral("seconds")].toInt();
        sections.append(duration);
    }
    m_half = halfOf(sections);
}

// What has happened is remembered in any case, also while nothing may be said: else it would come later
void Announcements::update() {
    const bool on = AppFunctions::isOn(QStringLiteral("announcements")), running = m_live.running();
    if ((m_on && !on) || (m_running && !running))
        m_output->stop();
    m_on = on;
    m_running = running;

    const PlanState &plan = *m_live.plan();
    if (plan.finished() != m_finished) {
        m_finished = plan.finished();
        if (m_finished && !m_live.paused()) // also in a gap of the connection
            say(next(doneName));
        return;
    }
    if (!plan.started())
        return;
    const PlanSection &section = *plan.section();
    const bool last = plan.index() == plan.count() - 1;
    const int remaining = plan.remaining(), before = m_remaining;
    const bool entered = plan.index() != m_index;
    m_index = plan.index();
    m_remaining = remaining;
    m_elapsed = m_total - plan.totalRemaining();
    const bool half = m_half > 0 && m_elapsed >= m_half;
    const bool halfIsNow = half && m_elapsed <= m_half + late;
    if (half)
        m_half = 0;

    if (entered) {
        // Older after the app has slept, the program catches up then
        const Announcement now = Announcement::of(section, section.seconds - remaining <= entering);
        say(last && m_index > 0 ? now + next(lastName) : now);
    } else if (!last && section.seconds >= shortestWarned && before > warning && remaining <= warning &&
             remaining >= warning - late)
        say(next(warningName));
    else if (halfIsNow)
        say(next(halfName));
}

void Announcements::say(const Announcement &announcement) {
    if (!AppFunctions::isOn(QStringLiteral("announcements")))
        return;
    qDebug() << "Mobeatz says" << announcement.sentence << announcement.files;
    m_output->play(announcement, Loudness::of(volume()));
}

Announcement Announcements::next(const QString &name) {
    const QString key = QStringLiteral("mobeatz/announced/") + name;
    QSettings settings;
    int variant = settings.value(key).toInt() + 1;
    if (!recordings().contains(QStringLiteral("%1-%2").arg(name).arg(variant)))
        variant = 1;
    settings.setValue(key, variant);
    const QString file = QStringLiteral("%1-%2").arg(name).arg(variant);
    return {{file}, recordings().value(file)};
}

bool Announcements::hasService() {
    return QSettings().value(QZSettings::android_notification_v2, QZSettings::default_android_notification_v2).toBool();
}

void Announcements::playSample() {
    static const QString samples[] = {QString(), warningName, doneName};
    const QString name = samples[m_sample++ % 3];
    m_output->play(name.isEmpty() ? Announcement::of(PlanSection{180, PlanSection::Resistance, 12}) : next(name),
                   Loudness::of(volume()));
}
