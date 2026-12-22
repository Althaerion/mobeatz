#include "trainingsummary.h"

#include "standardtest.h"
#include "trainingstore.h"
#include "workthread.h"

#include <QLocale>
#include <cmath>

using Progress::Entry;

namespace {

constexpr double smallestChange = 2; // percent, as in Progress
constexpr int smallestExtension = 60; // seconds, a longer training is no merit of one more second

QVariantMap valuesOf(const TrainingInfo &info) {
    return {{QStringLiteral("id"), info.id},
            {QStringLiteral("title"), info.title()},
            {QStringLiteral("start"), info.start},
            {QStringLiteral("seconds"), info.seconds},
            {QStringLiteral("averagePower"), info.averagePower},
            {QStringLiteral("averageHeart"), info.averageHeart},
            {QStringLiteral("efficiency"), info.efficiency()}};
}

void addFigures(QVariantMap &values, const TrainingFigures &figures) {
    values[QStringLiteral("efficiencyDrop")] = figures.efficiencyDrop;
    values[QStringLiteral("pulseAtPower")] = figures.pulseByPower.at(PulsePower::atWatts);
}

/** Appends the value of this training if it is above all others by at least a step, which is what the page shows. */
template <typename Value>
void addBest(QVariantList &bests, const char *id, const Entry &entry, const QVector<Entry> &earlier, double step,
             const Value &valueOf) {
    const Entry *before = nullptr;
    for (const Entry &other : earlier)
        if (!std::isnan(valueOf(other)) && (!before || valueOf(other) > valueOf(*before)))
            before = &other;
    const double value = valueOf(entry);
    if (!before || std::isnan(value) || std::round(value / step) <= std::round(valueOf(*before) / step))
        return;
    bests.append(QVariantMap{{QStringLiteral("id"), QLatin1String(id)},
                             {QStringLiteral("value"), value},
                             {QStringLiteral("before"), valueOf(*before)},
                             {QStringLiteral("date"), before->info.start}});
}

QString statement(double efficiency, double before, const QDateTime &start) {
    const double percent = (efficiency / before - 1) * 100;
    if (std::isnan(percent))
        return QString();
    const QString day =
        QLocale(QLocale::German).toString(start.toLocalTime().date(), QStringLiteral("d. MMMM yyyy"));
    if (std::abs(percent) < smallestChange)
        return QStringLiteral("Effizienz etwa gleich wie beim ähnlichen Training vom %1.").arg(day);
    return QStringLiteral("Effizienz %1%2 % gegenüber dem ähnlichen Training vom %3.")
        .arg(percent > 0 ? QStringLiteral("+") : QStringLiteral("−")).arg(qRound(std::abs(percent))).arg(day);
}

} // namespace

TrainingSummary::TrainingSummary(TrainingStore *store) : QObject(store), m_store(store) {
    connect(store, &TrainingStore::changed, this, &TrainingSummary::storeChanged);
    connect(store->comparison(), &TrainingComparison::progressed, this, [this] {
        if (judged())
            update();
    });
    connect(store->comparison(), &TrainingComparison::figured, this,
            [this](const QString &id, TrainingFigures figures) {
                if (!judged())
                    return;
                figures.scale(m_store->info(id).powerFactor);
                m_known.insert(id, figures);
            });
}

TrainingSummary::~TrainingSummary() {
    m_stopping = true;
    if (m_reading) {
        m_reading->wait();
        delete m_reading;
    }
}

bool TrainingSummary::judged() const {
    return !m_info.id.isEmpty() && Progress::counts(m_info) && m_info.seconds >= TrainingFigures::warmingUp;
}

void TrainingSummary::show(const QString &id) {
    if (id == m_info.id)
        return;
    m_request++;
    m_info = id.isEmpty() ? TrainingInfo() : m_store->info(id);
    m_read = false;
    m_all.clear();
    m_known.clear();
    if (judged())
        m_all = m_store->all();
    update();
    m_store->comparison()->setNeeded(judged());
    if (!m_info.id.isEmpty())
        read();
}

void TrainingSummary::storeChanged() {
    if (m_info.id.isEmpty())
        return;
    const TrainingInfo info = m_store->info(m_info.id);
    if (info.seconds != m_info.seconds) { // a longer export, or deleted
        m_info = TrainingInfo();
        show(info.id);
        return;
    }
    m_info = info;
    if (judged())
        m_all = m_store->all();
    update();
}

void TrainingSummary::read() {
    if (m_reading)
        return; // looks again when it is done
    const auto stored = judged() ? m_store->storedFigures() : QHash<QString, TrainingStore::StoredFigures>();
    m_reading = new WorkThread([this, stored, info = m_info, path = m_store->pathOf(m_info.id), request = m_request] {
        const Training training = TrainingStore::read(info, path);
        if (m_stopping)
            return;
        const bool valid = training.isValid();
        const TrainingFigures figures = valid ? TrainingFigures::of(training) : TrainingFigures();
        QHash<QString, TrainingFigures> known;
        for (auto one = stored.cbegin(); one != stored.cend() && !m_stopping; ++one)
            known.insert(one.key(), one->read());
        QMetaObject::invokeMethod(this, [this, valid, figures, known, request] {
            if (request != m_request)
                return;
            for (auto one = known.cbegin(); one != known.cend(); ++one)
                if (!m_known.contains(one.key())) // computed in the meantime
                    m_known.insert(one.key(), *one);
            m_valid = valid;
            m_figures = figures;
            m_read = true;
            update();
        }, Qt::QueuedConnection);
    });
    connect(m_reading, &QThread::finished, this, [this, request = m_request] {
        m_reading->deleteLater();
        m_reading = nullptr;
        if (request != m_request && !m_info.id.isEmpty())
            read();
    });
    m_reading->start();
}

void TrainingSummary::update() {
    QVariantMap result;
    if (!m_info.id.isEmpty()) {
        result = valuesOf(m_info);
        result[QStringLiteral("device")] = m_info.device;
        result[QStringLiteral("simulated")] = m_info.simulated;
        result[QStringLiteral("test")] = StandardTest::levelOf(m_info.plan) > 0;
        result[QStringLiteral("read")] = m_read;
        if (m_read) {
            result[QStringLiteral("valid")] = m_valid;
            QVariantList seconds, limits;
            for (const int zone : m_figures.zoneSeconds)
                seconds.append(zone);
            for (const int limit : m_info.zoneLimits)
                limits.append(limit);
            result[QStringLiteral("zoneSeconds")] = seconds;
            result[QStringLiteral("zoneLimits")] = limits;
            addFigures(result, m_figures);
        }
        compare(result);
    }
    if (result.isEmpty() && m_result.isEmpty())
        return;
    m_result = result;
    emit changed();
}

void TrainingSummary::compare(QVariantMap &result) const {
    const auto say = [&result](const QString &bests, const QString &comparison) {
        result[QStringLiteral("bestsNote")] = bests;
        result[QStringLiteral("comparison")] = comparison;
    };
    if (m_info.simulated)
        return say(QStringLiteral("Simuliertes Training. Es zählt nicht für Bestwerte und Vergleiche."), QString());
    if (!Progress::counts(m_info))
        return say(QStringLiteral("Vom Vergleich ausgeschlossen."), QString());
    if (!judged())
        return say(QStringLiteral("Unter 5 Minuten vergleicht die App nichts. Der Puls steigt am Anfang erst an."), QString());
    if (m_read && !m_valid)
        return say(QStringLiteral("Die Trainingsdatei ist nicht lesbar. Deshalb fehlen Zonen, Bestwerte und Vergleich."), QString());

    const TrainingComparison &comparison = *m_store->comparison();
    const Entry entry{m_info, m_figures};
    const bool test = StandardTest::levelOf(m_info.plan) > 0; // only its 20 minutes count, that is StandardTests
    QVector<Entry> earlier, similar; // newest first
    bool any = false, waiting = !m_read, similarIsSure = m_read;
    for (const TrainingInfo &info : m_all) {
        if (!Progress::counts(info) || info.device != m_info.device || info.start >= m_info.start)
            continue;
        any = true;
        const auto figures = m_known.constFind(info.id);
        if (figures == m_known.constEnd()) { // still to come, or its file is missing
            waiting = waiting || comparison.running();
            similarIsSure = similarIsSure && (!similar.isEmpty() || !comparison.running());
            continue;
        }
        earlier.append({info, *figures});
        if (m_read && !test && Progress::similar(entry, earlier.constLast()))
            similar.append(earlier.constLast());
    }

    const QString wait = comparison.running() && any
                             ? QStringLiteral("Frühere Trainings werden noch ausgewertet, %1 von %2.")
                                   .arg(comparison.done()).arg(comparison.total())
                             : QStringLiteral("Wird ausgewertet.");
    if (!any) {
        say(QStringLiteral("Dein erstes Training auf diesem Gerät. Ab dem nächsten stehen hier neue Bestwerte."),
            QStringLiteral("Noch gibt es kein früheres Training zum Vergleichen."));
    } else if (waiting) {
        say(wait, wait);
    } else {
        QVariantList bests;
        addBest(bests, "best5", entry, earlier, 1, [](const Entry &entry) { return entry.figures.best5; });
        addBest(bests, "best20", entry, earlier, 1, [](const Entry &entry) { return entry.figures.best20; });
        addBest(bests, "longest", entry, earlier, smallestExtension, [](const Entry &entry) { return double(entry.info.seconds); });
        addBest(bests, "efficiency", entry, similar, 0.01, [](const Entry &entry) { return entry.info.efficiency(); });
        result[QStringLiteral("bests")] = bests;
        say(bests.isEmpty() ? QStringLiteral("Diesmal kein neuer Bestwert.") : QString(),
            QStringLiteral("Bisher war kein Training ähnlich."));
    }

    if (test) {
        result[QStringLiteral("comparison")] = QStringLiteral(
            "Standardtest: Das Ergebnis und den Vergleich mit deinen anderen Tests siehst du gleich nach den Angaben.");
    } else if (similarIsSure && !similar.isEmpty()) {
        const Entry &last = similar.constFirst();
        QVariantMap values = valuesOf(last.info);
        addFigures(values, last.figures);
        result[QStringLiteral("similar")] = values;
        result[QStringLiteral("comparison")] = statement(m_info.efficiency(), last.info.efficiency(), last.info.start);
    }
}
