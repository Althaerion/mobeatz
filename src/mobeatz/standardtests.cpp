#include "standardtests.h"

#include "devices/bluetoothdevice.h"
#include "livestate.h"
#include "progress.h"
#include "resistancecontrol.h"
#include "trainerdriver.h"
#include "trainingstore.h"

#include <QLocale>
#include <cmath>

using StandardTest::Result;
using StandardTest::Run;

namespace {

const QString testKind = QStringLiteral("test");
constexpr int shownTests = 12;        // each is a file to read
constexpr double smallestChange = 2;  // percent, as in Progress

/** Each decodes the values in its own way, the chosen one other than the same by the name of the trainer. */
QString driverOf(const bluetoothdevice &device) {
    const QString name = QString::fromLatin1(device.metaObject()->className());
    return device.property(TrainerDriver::chosenProperty).toBool() ? name + QStringLiteral("-ftms") : name;
}

QString day(const TrainingInfo &info) {
    return QLocale(QLocale::German).toString(info.start.toLocalTime().date(), QStringLiteral("d. MMMM yyyy"));
}

} // namespace

void StandardTests::setStore(TrainingStore *store) {
    m_store = store;
    connect(store, &TrainingStore::finished, this, [this](const QString &id) { this->store(id, true); });
    connect(store, &TrainingStore::extended, this, [this](const QString &id) { this->store(id, false); });
    connect(store, &TrainingStore::recovered, this, [this](const QString &id) {
        if (isTest(id))
            m_store->set(id, {{QStringLiteral("kind"), testKind}});
    });
    connect(store, &TrainingStore::changed, this, &StandardTests::changed);
}

void StandardTests::store(const QString &id, bool isNew) {
    if (isNew && m_trainingBegun) {
        m_trainingBegun = false;
        emit changed();
    }
    if (m_run.level == 0 || (isNew ? !m_storedId.isEmpty() : id != m_storedId))
        return;
    m_storedId = id;
    QVariantMap columns{{QStringLiteral("plan"), m_run.toString()}};
    if (isNew)
        columns[QStringLiteral("kind")] = testKind; // later it is up to the person
    m_store->set(id, columns);
}

void StandardTests::resume(const QString &plan, const LiveState &live) {
    m_run = Run::fromString(plan);
    if (m_run.level > 0 && !m_run.complete())
        m_run.interrupted = true;
    m_storedId.clear();
    m_started = live.plan().started() && StandardTest::levelOf(live.plan().id()) > 0;
    m_lost = false;
    m_seconds = live.seconds();
    m_trainingBegun = true;
    emit changed();
}

void StandardTests::update(const LiveState &live, bluetoothdevice *device, qint64 now) {
    const PlanState &plan = live.plan();
    const qint64 passed = now - m_now;
    m_now = now;
    m_device = device;
    const int highest = ResistanceControl::controllable(device) ? qBound(1, int(device->maxResistance()), ResistanceControl::maximumLevel()) : 100;
    const bool fresh = live.seconds() < m_seconds;
    const bool begun = live.seconds() > 0 && (m_trainingBegun || fresh || m_seconds == 0);
    if (fresh && (!m_lost || !m_storedId.isEmpty())) {
        m_run = Run(); // a new training, not the same one after a break of the connection
        m_storedId.clear();
        m_started = false;
    } else if (fresh && m_run.level > 0 && plan.active()) {
        if (m_run.to < 0 || plan.index() < 2)
            m_run.interrupted = true;
        // The plan is back that ended in the break: still the same test
        m_started = m_started || (plan.started() && StandardTest::levelOf(plan.id()) == m_run.level);
    }
    if (fresh)
        m_lost = false;
    if (!live.connected())
        m_lost = true;
    m_seconds = live.seconds();

    const int level = plan.started() ? StandardTest::levelOf(plan.id()) : 0;
    if (level > 0 && !m_started) {
        m_run = Run();
        m_run.level = level;
        m_run.begin = m_seconds;
        m_run.driver = device ? driverOf(*device) : QString();
        m_storedId.clear();
        m_pause[0] = m_pause[1] = 0;
    }
    m_started = level > 0;
    if (m_started && plan.index() < 2) {
        const bool scored = plan.index() == 1;
        if (!live.running())
            m_pause[scored] += passed;
        m_run.warmUpPause = int(m_pause[0] / 1000);
        m_run.pause = int(m_pause[1] / 1000);
        if (scored) {
            if (m_run.from < 0)
                m_run.from = m_seconds;
            m_run.to = m_seconds;
            // Some drivers take the commanded level for the reported one, or compute it from the power
            if (!device || (device->evaluation.enabled() && device->evaluation.resistance().source != Evaluation::Sent))
                m_run.levelReported = false;
        }
    }

    if (highest != m_highestLevel || begun != m_trainingBegun) {
        m_highestLevel = highest;
        m_trainingBegun = begun;
        emit changed();
    }
}

QList<TrainingInfo> StandardTests::tests(int level, bool simulated) const {
    QList<TrainingInfo> tests;
    if (!m_store)
        return tests;
    for (const TrainingInfo &info : m_store->all())
        if (info.simulated == simulated && level > 0 && StandardTest::levelOf(info.plan) == level)
            tests.append(info);
    return tests;
}

Result StandardTests::resultOf(const TrainingInfo &info) const {
    const QString key = QStringLiteral("%1 %2 %3 %4 %5").arg(info.id).arg(info.seconds).arg(info.powerFactor)
                            .arg(info.excluded).arg(info.plan);
    if (!m_results.contains(key))
        m_results.insert(key, Result::of(m_store->load(info.id)));
    return m_results.value(key);
}

int StandardTests::lastLevel(bool simulated) const {
    if (m_store)
        for (const TrainingInfo &info : m_store->all())
            if (info.simulated == simulated && StandardTest::levelOf(info.plan) > 0)
                return StandardTest::levelOf(info.plan);
    return 0;
}

QString StandardTests::latest(int level, bool simulated) const {
    const QList<TrainingInfo> tests = this->tests(level, simulated);
    for (const TrainingInfo &info : tests.mid(0, shownTests))
        if (resultOf(info).reasons.isEmpty())
            return info.id;
    return tests.isEmpty() ? QString() : tests.constFirst().id;
}

QString StandardTests::outlook(int level, bool simulated) const {
    const TrainingInfo last = m_store ? m_store->info(latest(level, simulated)) : TrainingInfo();
    if (last.id.isEmpty() || !resultOf(last).reasons.isEmpty())
        return QStringLiteral("Auf dieser Stufe gibt es noch keinen gewerteten Test. Damit beginnt eine neue "
                              "Vergleichsreihe.");
    if (m_device && m_device->connected()) { // as the next test would be stored
        TrainingInfo next;
        Run run = Run::fromString(last.plan);
        run.driver = driverOf(*m_device);
        next.plan = run.toString();
        next.simulated = simulated;
        next.modes = {{0, m_device->evaluation.mode()}};
        const QString difference = StandardTest::difference(last, next);
        if (!difference.isEmpty())
            return QStringLiteral("So wie jetzt beginnt eine neue Vergleichsreihe. Beim letzten Test auf dieser Stufe: %1.")
                .arg(difference);
    }
    return QStringLiteral("Wird mit deinem Test vom %1 verglichen.").arg(day(last));
}

bool StandardTests::isTest(const QString &id) const {
    return m_store && StandardTest::levelOf(m_store->info(id).plan) > 0;
}

QVariantMap StandardTests::result(const QString &id) const {
    const TrainingInfo info = m_store ? m_store->info(id) : TrainingInfo();
    if (StandardTest::levelOf(info.plan) == 0)
        return {};
    const auto values = [](const TrainingInfo &info, const Result &result) {
        return QVariantMap{{QStringLiteral("id"), info.id},
                           {QStringLiteral("start"), info.start},
                           {QStringLiteral("level"), result.level},
                           {QStringLiteral("counts"), result.reasons.isEmpty()},
                           {QStringLiteral("reasons"), result.reasons},
                           {QStringLiteral("levelReported"), result.levelReported},
                           {QStringLiteral("power"), result.power},
                           {QStringLiteral("heart"), result.heart},
                           {QStringLiteral("efficiency"), result.efficiency()},
                           {QStringLiteral("firstHeart"), result.firstHeart},
                           {QStringLiteral("secondHeart"), result.secondHeart},
                           {QStringLiteral("heartRise"), result.heartRise()}};
    };
    const Result result = resultOf(info);
    QVariantMap map = values(info, result);

    QVariantList others;
    QVector<Progress::Point> points{{info.start, result.efficiency()}};
    TrainingInfo before; // the last one it may be compared with
    for (const TrainingInfo &other : tests(result.level, info.simulated)) {
        if (other.id == info.id || others.size() == shownTests)
            continue;
        const Result otherResult = resultOf(other);
        const QString difference = StandardTest::difference(other, info);
        QVariantMap one = values(other, otherResult);
        one[QStringLiteral("difference")] = difference;
        others.append(one);
        if (!otherResult.reasons.isEmpty() || !difference.isEmpty() || other.start > info.start)
            continue;
        points.append({other.start, otherResult.efficiency()});
        if (before.id.isEmpty())
            before = other;
    }
    map[QStringLiteral("others")] = others;

    int change = 0;
    QString comparison, trendText;
    if (!result.reasons.isEmpty()) {
        // nothing to compare
    } else if (before.id.isEmpty()) {
        comparison = QStringLiteral("Der erste gewertete Test unter diesen Bedingungen. Ab dem nächsten steht hier der "
                                    "Vergleich.");
    } else {
        const double percent = (result.efficiency() / resultOf(before).efficiency() - 1) * 100;
        if (std::abs(percent) < smallestChange) {
            comparison = QStringLiteral("Effizienz etwa gleich wie beim Test vom %1.").arg(day(before));
        } else {
            change = percent > 0 ? 1 : -1;
            comparison = QStringLiteral("Effizienz %1%2 % gegenüber dem Test vom %3.")
                             .arg(change > 0 ? QStringLiteral("+") : QStringLiteral("−"))
                             .arg(qRound(std::abs(percent))).arg(day(before));
        }
        const Progress::Trend trend = Progress::trend(points);
        if (trend.state >= Progress::Trend::Same)
            trendText = QStringLiteral("Alle %1 gewerteten Tests: %2.")
                            .arg(points.size()).arg(Progress::statement(QStringLiteral("Effizienz"), trend));
        else
            trendText = QStringLiteral("Einzelne Tests schwanken mit Schlaf, Hitze und Tagesform. Einen Trend nennt die "
                                       "App ab %1 gewerteten Tests über mindestens %2 Tage, das war Nummer %3.")
                            .arg(Progress::neededTrainings).arg(Progress::neededDays).arg(points.size());
    }
    map[QStringLiteral("comparison")] = comparison;
    map[QStringLiteral("trend")] = trendText;
    map[QStringLiteral("change")] = change;
    return map;
}
