#include "replay.h"

#include "mobeatzapp.h"

#include <QMap>
#include <algorithm>
#include <cmath>

namespace {

/** Seconds in a row that become one section. */
struct Stretch {
    int seconds = 0;
    QMap<int, int> levels; // seconds at each level

    /** The one in the middle of all seconds: a short peak does not move it, and it was really trained. */
    int level() const {
        int passed = 0;
        for (auto one = levels.cbegin(); one != levels.cend(); ++one) {
            passed += one.value();
            if (passed * 2 >= seconds)
                return one.key();
        }
        return 0;
    }
    void add(int level, int duration) {
        levels[level] += duration;
        seconds += duration;
    }
    void add(const Stretch &other) {
        for (auto one = other.levels.cbegin(); one != other.levels.cend(); ++one)
            add(one.key(), one.value());
    }
};

// The new training refers to it. No own Vorgabe has such an id, their files are named by a UUID
QString planId(const QString &trainingId) { return QStringLiteral("nachfahren-") + trainingId; }

QVector<Stretch> stretches(const QVector<double> &resistance) {
    QVector<Stretch> all;
    int level = 0, missing = 0;
    for (const double value : resistance) {
        if (std::isnan(value) && level == 0) {
            missing++; // belongs to the first level
            continue;
        }
        const int now = std::isnan(value) ? level : qRound(value);
        if (now != level)
            all.append(Stretch());
        level = now;
        all.last().add(level, 1 + missing);
        missing = 0;
    }
    return all;
}

} // namespace

QVector<PlanSection> Replay::sections(const QVector<double> &resistance) {
    QVector<Stretch> all = stretches(resistance);
    // The shortest ones first go to the neighbour with the nearest level
    for (int shortest = 1; shortest < shortestSection; shortest++) {
        for (int i = 0; i < all.size() && all.size() > 1;) {
            if (all.at(i).seconds > shortest) {
                i++;
                continue;
            }
            const int level = all.at(i).level();
            const bool left = i > 0 && (i + 1 == all.size() ||
                                        qAbs(all.at(i - 1).level() - level) <= qAbs(all.at(i + 1).level() - level));
            i = left ? i - 1 : i;
            all[i].add(all.at(i + 1));
            all.remove(i + 1);
            // Its level may now be the one of a neighbour
            while (i + 1 < all.size() && all.at(i + 1).level() == all.at(i).level()) {
                all[i].add(all.at(i + 1));
                all.remove(i + 1);
            }
            while (i > 0 && all.at(i - 1).level() == all.at(i).level()) {
                all[i - 1].add(all.at(i));
                all.remove(i--);
            }
        }
    }
    QVector<PlanSection> sections;
    for (const Stretch &stretch : qAsConst(all))
        sections.append(PlanSection{stretch.seconds, PlanSection::Resistance, stretch.level()});
    return sections;
}

Replay::Replay(MobeatzApp *app) : m_app(app) {
    PlanState *plan = app->live()->plan();
    TemplateState *shown = app->live()->templateTraining();
    connect(plan, &PlanState::aborted, this, &Replay::stop);
    connect(plan, &PlanState::loaded, this, [this, plan] {
        if (plan->id() != planId(m_id))
            stop();
    });
    connect(shown, &TemplateState::changed, this, [this, shown] {
        if (shown->id() != m_id)
            stop();
    });
    connect(plan, &PlanState::changed, this, [this, plan, shown] {
        // Stopped before anything was trained: no training will be stored that would take the Vorlage with it
        if (!plan->active() && !shown->used())
            stop();
    });
}

QString Replay::refusal(const Training &training) {
    if (!training.isValid())
        return QStringLiteral("Die Trainingsdatei fehlt oder ist beschädigt.");
    if (training.info.device == QLatin1String("laufband"))
        return QStringLiteral("Das Training ist vom Laufband. Seine Widerstände passen nicht zu einem Crosstrainer.");
    if (training.info.excluded)
        return QStringLiteral("Das Training ist vom Vergleich ausgeschlossen.");
    const int known = std::count_if(training.resistance.cbegin(), training.resistance.cend(),
                                    [](double level) { return !std::isnan(level); });
    if (known == 0)
        return QStringLiteral("In diesem Training hat der Trainer keinen Widerstand gemeldet. Ohne die Stufen lässt es "
                              "sich nur als Vorlage mitlaufen lassen.");
    if (known * 2 < training.resistance.size())
        return QStringLiteral("Der Widerstand ist in weniger als der Hälfte dieses Trainings bekannt. Das reicht nicht, "
                              "um es nachzufahren.");
    return plan(training).error();
}

TrainingPlan Replay::plan(const Training &training) {
    TrainingPlan plan;
    plan.id = planId(training.info.id);
    plan.name = QStringLiteral("Nachfahren: ") + training.info.title();
    plan.groups = {PlanGroup{1, sections(training.resistance)}};
    return plan;
}

QVariantMap Replay::offer(const QString &id, bool begun) const {
    // Both are compared at the same second of the training, so the levels have to begin with it as well
    if (begun || m_app->live()->running())
        return {{QStringLiteral("refusal"), QStringLiteral("Nachfahren beginnt mit dem Training. Beende zuerst das "
                                                           "laufende und starte es dann von hier aus.")}};
    const Training training = m_app->trainings()->load(id);
    const QString refused = refusal(training);
    if (!refused.isEmpty())
        return {{QStringLiteral("refusal"), refused}};

    const QVector<PlanSection> levels = sections(training.resistance);
    const auto byLevel = [](const PlanSection &a, const PlanSection &b) { return a.value < b.value; };
    const int lowest = std::min_element(levels.cbegin(), levels.cend(), byLevel)->value;
    const int highest = std::max_element(levels.cbegin(), levels.cend(), byLevel)->value;
    QStringList text;
    text << (lowest == highest
                 ? QStringLiteral("Durchgehend Stufe %1.").arg(lowest)
                 : QStringLiteral("%1 Abschnitte, Stufe %2 bis %3. Es beginnt mit Stufe %4.")
                       .arg(levels.size()).arg(lowest).arg(highest).arg(levels.constFirst().value));

    const LiveState &live = *m_app->live();
    const ResistanceControl &control = *m_app->resistance();
    if (live.connected() && live.simulated() != training.info.simulated)
        text << (live.simulated()
                     ? QStringLiteral("Achtung: Verbunden ist der simulierte Trainer, gefahren wurde auf einem echten. "
                                      "Der Vergleich sagt nichts aus.")
                     : QStringLiteral("Achtung: Das Training stammt vom Simulator. Dieselbe Stufe kann am echten Trainer "
                                      "viel schwerer sein."));
    if (control.controllable() && highest > control.highest())
        text << QStringLiteral("Achtung: Der verbundene Trainer geht nur bis Stufe %1. Höhere Stufen werden darauf "
                               "begrenzt.").arg(control.highest());
    text << QStringLiteral("Das alte Training läuft als Vorlage mit. Fair ist der Vergleich nur am selben Trainer, an "
                           "einem anderen fühlt sich dieselbe Stufe anders an.");
    if (!live.connected())
        text << QStringLiteral("Mobeatz zeigt die Stufen an. Dass die App sie stellt, kannst du unter „Vorgaben“ "
                               "erlauben, sobald ein Trainer verbunden ist.");
    else if (!control.controllable())
        text << control.refusal() + QStringLiteral(" Mobeatz zeigt nur an, welche Stufe dran ist.");
    return {{QStringLiteral("refusal"), QString()},
            {QStringLiteral("text"), text.join(QLatin1Char('\n'))},
            {QStringLiteral("canAllow"), control.controllable()}};
}

bool Replay::start(const QString &id, bool allowed) {
    if (!m_app->trainings() || m_app->live()->running() || !AppFunctions::isOn(QStringLiteral("targets")) ||
        !AppFunctions::isOn(QStringLiteral("history")))
        return false;
    const Training training = m_app->trainings()->load(id);
    if (!refusal(training).isEmpty())
        return false;
    stop();
    if (!m_app->chooseTemplate(id))
        return false;
    if (!m_app->loadPlan(plan(training))) {
        m_app->chooseTemplate(QString());
        return false;
    }
    if (allowed)
        m_app->resistance()->allow(ResistanceControl::Plan);
    setId(id);
    return true;
}

void Replay::resume() {
    const QString shown = m_app->live()->templateTraining()->id();
    if (!shown.isEmpty() && m_app->live()->plan()->active() && m_app->live()->plan()->id() == planId(shown))
        setId(shown);
}

void Replay::stop() {
    if (m_id.isEmpty())
        return;
    const QString id = m_id;
    setId(QString()); // what follows calls this again
    PlanState *plan = m_app->live()->plan();
    if (plan->active() && plan->id() == planId(id))
        plan->abort();
    if (m_app->live()->templateTraining()->id() == id)
        m_app->chooseTemplate(QString());
}

void Replay::setId(const QString &id) {
    if (id == m_id)
        return;
    m_id = id;
    emit changed();
}
