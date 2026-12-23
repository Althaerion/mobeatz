#include "trainingcomparison.h"

#include "trainingstore.h"
#include "workthread.h"

#include <cmath>

using Progress::Entry;

namespace {

constexpr int coursePoints = 300;
constexpr int smoothing = 30; // seconds, as the live efficiency

/** The usual pulse of these trainings, to the next 5 bpm. 0 without one. */
int usualPulse(const QVector<TrainingInfo> &infos) {
    QVector<double> hearts;
    for (const TrainingInfo &info : infos)
        hearts.append(info.averageHeart);
    const double average = Training::average(hearts);
    return std::isnan(average) ? 0 : qRound(average / 5) * 5;
}

QVariantList list(const QVector<int> &numbers) {
    QVariantList list;
    for (const int number : numbers)
        list.append(number);
    return list;
}

QVariantMap valuesOf(const Training &training, const TrainingFigures &figures, int pulse, int step) {
    const TrainingInfo &info = training.info;
    const QVector<double> power = TrainingFigures::smoothed(training.power, smoothing);
    QVector<double> efficiency = TrainingFigures::smoothed(training.heart, smoothing);
    for (int i = 0; i < efficiency.size(); i++)
        efficiency[i] = i < TrainingFigures::warmingUp ? qQNaN() : power.at(i) / efficiency.at(i);
    return {{QStringLiteral("id"), info.id},
            {QStringLiteral("title"), info.title()},
            {QStringLiteral("name"), info.name},
            {QStringLiteral("start"), info.start},
            {QStringLiteral("valid"), training.isValid()},
            {QStringLiteral("seconds"), info.seconds},
            {QStringLiteral("averagePower"), info.averagePower},
            {QStringLiteral("highestPower"), Training::highest(training.power)},
            {QStringLiteral("best20"), figures.best20},
            {QStringLiteral("averageHeart"), info.averageHeart},
            {QStringLiteral("highestHeart"), Training::highest(training.heart)},
            {QStringLiteral("efficiency"), info.efficiency()},
            {QStringLiteral("powerAtPulse"), figures.powerAt(pulse)},
            {QStringLiteral("averageResistance"), Training::average(training.resistance)},
            {QStringLiteral("averageCadence"), Training::average(training.cadence)},
            {QStringLiteral("zoneSeconds"), list(figures.zoneSeconds)},
            {QStringLiteral("curve"), PulsePower(training).toVariant()},
            {QStringLiteral("power"), Training::condensed(power, step, true)},
            {QStringLiteral("heart"), Training::condensed(training.heart, step, true)},
            {QStringLiteral("resistance"), Training::condensed(training.resistance, step, false)},
            {QStringLiteral("efficiencyCourse"), Training::condensed(efficiency, step, true)}};
}

QVariantMap compared(const QVector<Training> &trainings) {
    QVector<TrainingInfo> infos;
    QVector<Entry> entries;
    int seconds = 0;
    bool comparable = true;
    for (const Training &training : trainings) {
        infos.append(training.info);
        entries.append({training.info, TrainingFigures::of(training)});
        seconds = qMax(seconds, qMax(training.info.seconds, training.power.size()));
        comparable = comparable && (entries.size() == 1 || Progress::comparable(entries.constFirst(), entries.constLast()));
    }
    const int step = qMax(1, (seconds + coursePoints - 1) / coursePoints);
    const int pulse = usualPulse(infos);
    QVariantList values;
    for (int i = 0; i < trainings.size(); i++)
        values.append(valuesOf(trainings.at(i), entries.at(i).figures, pulse, step));
    return {{QStringLiteral("trainings"), values},
            {QStringLiteral("seconds"), seconds},
            {QStringLiteral("step"), step},
            {QStringLiteral("pulse"), pulse},
            {QStringLiteral("comparable"), comparable}};
}

/** The highest value of all entries, invalid without one. */
template <typename Value>
QVariantMap best(const char *id, const QVector<Entry> &entries, const Value &valueOf) {
    const Entry *best = nullptr;
    for (const Entry &entry : entries)
        if (!std::isnan(valueOf(entry)) && (!best || valueOf(entry) > valueOf(*best)))
            best = &entry;
    if (!best)
        return {};
    return {{QStringLiteral("id"), QLatin1String(id)},
            {QStringLiteral("value"), valueOf(*best)},
            {QStringLiteral("date"), best->info.start},
            {QStringLiteral("training"), best->info.id}};
}

/** One trend: statement, points and line. x runs from 0 to 1 over the period. */
template <typename Value>
QVariantMap trendOf(const QString &name, const QVector<Entry> &entries, const QDateTime &from, const QDateTime &now,
                    const Value &valueOf, const Progress::Scale &scale = Progress::Scale()) {
    QVector<Progress::Point> points;
    QVariantList shown;
    double first = 1, last = 0;
    for (const Entry &entry : entries) {
        const double value = valueOf(entry);
        if (std::isnan(value))
            continue;
        const double x = double(from.secsTo(entry.info.start)) / from.secsTo(now);
        first = qMin(first, x);
        last = qMax(last, x);
        points.append({entry.info.start, value});
        shown.append(QVariantMap{{QStringLiteral("x"), x}, {QStringLiteral("value"), value}});
    }
    const Progress::Trend trend = Progress::trend(points, scale);
    return {{QStringLiteral("text"), Progress::statement(name, trend)},
            {QStringLiteral("change"), trend.state == Progress::Trend::Better  ? 1
                                       : trend.state == Progress::Trend::Worse ? -1
                                                                               : 0},
            {QStringLiteral("hasLine"), trend.state >= Progress::Trend::Same},
            {QStringLiteral("before"), trend.before},
            {QStringLiteral("after"), trend.after},
            {QStringLiteral("first"), first},
            {QStringLiteral("last"), last},
            {QStringLiteral("points"), shown}};
}

QVariantList weeksOf(const QVector<Entry> &entries, const QDate &from, const QDate &today) {
    const auto mondayOf = [](const QDate &day) { return day.addDays(1 - day.dayOfWeek()); };
    const QDate start = mondayOf(from);
    QVector<QVector<int>> seconds(int(start.daysTo(mondayOf(today)) / 7) + 1, QVector<int>(5));
    for (const Entry &entry : entries) {
        const int week = int(start.daysTo(entry.info.start.date()) / 7);
        for (int i = 0; week >= 0 && week < seconds.size() && i < 5; i++)
            seconds[week][i] += entry.figures.zoneSeconds.at(i);
    }
    QVariantList weeks;
    for (int week = 0; week < seconds.size(); week++)
        weeks.append(QVariantMap{{QStringLiteral("start"), start.addDays(7 * week)},
                                 {QStringLiteral("seconds"), list(seconds.at(week))}});
    return weeks;
}

} // namespace

TrainingComparison::TrainingComparison(TrainingStore *store) : QObject(store), m_store(store) {
    connect(store, &TrainingStore::changed, this, &TrainingComparison::storeChanged);
}

TrainingComparison::~TrainingComparison() {
    m_stopping = true;
    for (QThread *thread : {m_figuring, m_reading}) {
        if (thread) {
            thread->wait();
            delete thread;
        }
    }
}

void TrainingComparison::open() {
    m_open = true;
    m_unreadable.clear();
    update();
}

void TrainingComparison::close() {
    m_open = false;
    compare({});
}

void TrainingComparison::setNeeded(bool needed) {
    m_needed = needed;
    if (needed)
        update();
}

void TrainingComparison::storeChanged() {
    emit changed();
    if (m_open || m_needed)
        update();
    if (!m_ids.isEmpty())
        compare(m_ids);
}

void TrainingComparison::update() {
    if (m_figuring)
        return; // looks again when it is done
    struct Job {
        TrainingInfo info;
        QString path;
    };
    QVector<Job> jobs;
    const auto known = m_store->storedFigures();
    for (TrainingInfo &info : m_store->all()) {
        if (!Progress::counts(info) || known.contains(info.id) || m_unreadable.contains(info.id))
            continue;
        info.powerFactor = info.cadenceFactor = 1; // stored as in the file
        jobs.append({info, m_store->pathOf(info.id)});
    }
    if (jobs.isEmpty())
        return;
    m_done = 0;
    m_total = jobs.size();
    emit progressed();
    m_figuring = new WorkThread([this, jobs] {
        for (const Job &job : jobs) {
            if (m_stopping)
                return;
            const Training training = TrainingStore::read(job.info, job.path);
            const bool valid = training.isValid();
            const TrainingFigures figures = valid ? TrainingFigures::of(training) : TrainingFigures();
            QMetaObject::invokeMethod(this, [this, valid, figures, id = job.info.id, seconds = job.info.seconds] {
                if (valid) {
                    m_store->setFigures(id, seconds, figures);
                    emit figured(id, figures);
                } else {
                    m_unreadable.insert(id);
                }
                m_done++;
                emit progressed();
            }, Qt::QueuedConnection);
        }
    });
    connect(m_figuring, &QThread::finished, this, [this] {
        m_figuring->deleteLater();
        m_figuring = nullptr;
        m_done = m_total = 0;
        if (m_open || m_needed)
            update(); // what has come in the meantime
        emit progressed();
        emit changed();
    });
    m_figuring->start(QThread::LowPriority);
}

QVector<Entry> TrainingComparison::entries() const {
    QVector<Entry> entries;
    const QHash<QString, TrainingFigures> figures = m_store->figures();
    for (const TrainingInfo &info : m_store->all())
        if (Progress::counts(info) && figures.contains(info.id))
            entries.append({info, figures[info.id]});
    return entries;
}

QVariantMap TrainingComparison::trends(const QString &first, int weeks) const {
    const QDateTime now = QDateTime::currentDateTime(), from = now.addDays(-7 * weeks);
    const QVector<Entry> all = entries();
    QVector<Entry> recent;
    int withoutKind = 0;
    for (const Entry &entry : all) {
        if (entry.info.start < from || entry.info.start > now)
            continue;
        recent.append(entry);
        withoutKind += entry.info.kind.isEmpty();
    }

    // Groups of one only if there is no other
    QVector<Progress::Group> groups = Progress::groups(recent);
    int largest = 0;
    for (const Progress::Group &group : qAsConst(groups))
        largest = qMax(largest, group.size());
    Progress::Group chosen;
    QVariantList names;
    for (const Progress::Group &group : qAsConst(groups)) {
        if (largest > 1 && group.size() == 1)
            continue;
        const Entry &entry = recent.at(group.constFirst());
        if (chosen.isEmpty() && group.size() >= qMin(largest, Progress::neededTrainings))
            chosen = group;
        const double zone = entry.figures.averageZone();
        names.append(QVariantMap{{QStringLiteral("id"), entry.info.id},
                                 {QStringLiteral("kind"), entry.info.kind},
                                 {QStringLiteral("seconds"), entry.info.seconds},
                                 {QStringLiteral("zone"), std::isnan(zone) ? 0 : qRound(zone)},
                                 {QStringLiteral("count"), group.size()}});
    }
    for (const Progress::Group &group : qAsConst(groups))
        if (recent.at(group.constFirst()).info.id == first)
            chosen = group;

    QVector<Entry> members, similar, sameDevice;
    QVector<TrainingInfo> infos;
    for (const int index : qAsConst(chosen)) {
        members.append(recent.at(index));
        infos.append(recent.at(index).info);
    }
    for (const Entry &entry : all) {
        if (!members.isEmpty() &&
            (entry.info.id == infos.constFirst().id || Progress::comparable(members.constFirst(), entry)))
            similar.append(entry);
        if (entry.info.device == (infos.isEmpty() ? all : members).constFirst().info.device)
            sameDevice.append(entry);
    }
    const int pulse = usualPulse(infos);
    const auto efficiency = [](const Entry &entry) { return entry.info.efficiency(); };
    const auto powerAtPulse = [pulse](const Entry &entry) { return entry.figures.powerAt(pulse); };

    QVariantList bests;
    for (const QVariantMap &one :
         {best("best5", sameDevice, [](const Entry &entry) { return entry.figures.best5; }),
          best("best20", sameDevice, [](const Entry &entry) { return entry.figures.best20; }),
          best("longest", sameDevice, [](const Entry &entry) { return double(entry.info.seconds); }),
          best("efficiency", similar, efficiency), best("powerAtPulse", similar, powerAtPulse)})
        if (!one.isEmpty())
            bests.append(one);

    return {{QStringLiteral("groups"), names},
            {QStringLiteral("group"), infos.isEmpty() ? QString() : infos.constFirst().id},
            {QStringLiteral("withoutKind"), withoutKind},
            {QStringLiteral("pulse"), pulse},
            {QStringLiteral("efficiency"), trendOf(QStringLiteral("Effizienz"), members, from, now, efficiency)},
            {QStringLiteral("powerAtPulse"), trendOf(pulse ? QStringLiteral("Leistung bei Puls %1").arg(pulse)
                                                           : QStringLiteral("Leistung bei gleichem Puls"),
                                                     members, from, now, powerAtPulse)},
            {QStringLiteral("pulseAtPower"),
             trendOf(QStringLiteral("Puls bei %1 Watt").arg(PulsePower::atWatts), members, from, now,
                     [](const Entry &entry) { return entry.figures.pulseByPower.at(PulsePower::atWatts); }, {true, QString()})},
            {QStringLiteral("efficiencyDrop"),
             trendOf(QStringLiteral("Effizienzabfall"), members, from, now,
                     [](const Entry &entry) { return entry.figures.efficiencyDrop; },
                     {true, QStringLiteral("Prozentpunkte")})},
            {QStringLiteral("heartRecovery"),
             trendOf(QStringLiteral("Pulserholung"), members, from, now,
                     [](const Entry &entry) { return entry.info.heartRecovery; }, {false, QStringLiteral("Schläge")})},
            {QStringLiteral("weeks"), weeksOf(recent, from.date(), now.date())},
            {QStringLiteral("bests"), bests}};
}

QVariantList TrainingComparison::candidates(const QStringList &chosen) const {
    const QVector<Entry> entries = this->entries();
    QSet<QString> comparable;
    for (const Entry &first : entries)
        for (const Entry &entry : entries)
            if (!chosen.isEmpty() && first.info.id == chosen.constFirst() && Progress::comparable(first, entry))
                comparable.insert(entry.info.id);
    QVariantList candidates;
    for (const QVariant &found : m_store->find({})) {
        QVariantMap candidate = found.toMap();
        if (candidate[QStringLiteral("excluded")].toBool())
            continue;
        const QString id = candidate[QStringLiteral("id")].toString();
        candidate[QStringLiteral("comparable")] = comparable.contains(id) && id != chosen.value(0);
        candidates.append(candidate);
    }
    return candidates;
}

void TrainingComparison::compare(const QStringList &ids) {
    struct Job {
        TrainingInfo info;
        QString path;
    };
    QVector<Job> jobs;
    const QStringList asked = ids.mid(0, 4); // ids may be m_ids
    m_ids.clear();
    for (const QString &id : asked) {
        const TrainingInfo info = m_store->info(id);
        if (!Progress::counts(info) || info.id.isEmpty())
            continue;
        m_ids.append(id);
        jobs.append({info, m_store->pathOf(id)});
    }
    m_request++;
    if (jobs.size() < 2) {
        m_ids.clear();
        m_compared.clear();
        emit comparedChanged();
        return;
    }
    if (m_reading)
        return; // asks again when it is done
    m_reading = new WorkThread([this, jobs, request = m_request] {
        QVector<Training> trainings;
        for (const Job &job : jobs) {
            if (m_stopping)
                return;
            trainings.append(TrainingStore::read(job.info, job.path));
        }
        const QVariantMap result = ::compared(trainings);
        QMetaObject::invokeMethod(this, [this, result, request] {
            if (request != m_request)
                return;
            m_compared = result;
            emit comparedChanged();
        }, Qt::QueuedConnection);
    });
    connect(m_reading, &QThread::finished, this, [this, request = m_request] {
        m_reading->deleteLater();
        m_reading = nullptr;
        if (request != m_request && !m_ids.isEmpty())
            compare(m_ids);
    });
    m_reading->start();
}
