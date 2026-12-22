#include "standardtest.h"

#include "evaluationstate.h"

#include <QLocale>
#include <cmath>

namespace {

const QString idStart = QStringLiteral("standardtest-");
constexpr int highestLevel = 100;

// How much may go wrong in a test that still counts, in seconds
constexpr int longestLead = 30;         // trained before the test
constexpr int longestWarmUpPause = 120;
constexpr int longestPause = 30;        // the same without pedaling
constexpr int longestOtherLevel = 60;   // setting it by hand takes a moment
constexpr int longestGap = 60;          // without a pulse or power
constexpr int longestSamePulse = 300;   // even an even heart changes, see PulseControl::brokenTimeAtTarget

QString minutes(int seconds) {
    return QStringLiteral("%1:%2").arg(seconds / 60).arg(seconds % 60, 2, 10, QLatin1Char('0'));
}

/** The mode at this second, -1 if it is unknown. */
int modeAt(const TrainingInfo &info, int second) {
    int mode = -1;
    for (const Evaluation::Change &change : info.modes)
        if (mode < 0 || change.second <= second)
            mode = change.mode;
    return mode;
}

QString nameOfMode(int mode) {
    return mode < 0 ? QStringLiteral("unbekannt") : EvaluationState::name(Evaluation::Mode(mode));
}

QString correction(double factor) {
    return factor == 1 ? QStringLiteral("unkorrigiert")
                       : QStringLiteral("Watt × %1 korrigiert").arg(QLocale(QLocale::German).toString(factor, 'g', 3));
}

/** The scored part of a course. What is behind its end is missing. */
QVector<double> part(const QVector<double> &course, int from, int to) {
    QVector<double> part = course.mid(from, to - from);
    while (part.size() < to - from)
        part.append(qQNaN());
    return part;
}

int missing(const QVector<double> &course) {
    int seconds = 0;
    for (const double value : course)
        seconds += std::isnan(value);
    return seconds;
}

int longestSame(const QVector<double> &course) {
    int longest = 0, same = 0;
    for (int i = 0; i < course.size(); i++) {
        same = std::isnan(course.at(i)) ? 0 : i > 0 && course.at(i) == course.at(i - 1) ? same + 1 : 1;
        longest = qMax(longest, same);
    }
    return longest;
}

} // namespace

TrainingPlan StandardTest::plan(int level) {
    const int easy = qMax(1, qRound(level * 0.6)); // always the same for the level, else the start is another one
    TrainingPlan plan;
    plan.id = idStart + QString::number(level);
    plan.name = QStringLiteral("Standardtest, Stufe %1").arg(level);
    plan.groups = {PlanGroup{1,
                             {PlanSection{warmingUp, PlanSection::Resistance, easy},
                              PlanSection{scored, PlanSection::Resistance, level},
                              PlanSection{coolingDown, PlanSection::Resistance, easy}}}};
    plan.builtin = true;
    return plan;
}

int StandardTest::levelOf(const QString &plan) {
    const QString id = plan.section(QLatin1Char(' '), 0, 0);
    const int level = id.startsWith(idStart) ? id.mid(idStart.size()).toInt() : 0;
    return level >= 1 && level <= highestLevel ? level : 0;
}

QString StandardTest::Run::toString() const {
    if (level == 0)
        return QString();
    QString text = QStringLiteral("%1%2 begin=%3 from=%4 to=%5 warmUpPause=%6 pause=%7")
                       .arg(idStart).arg(level).arg(begin).arg(from).arg(to).arg(warmUpPause).arg(pause);
    if (interrupted)
        text += QStringLiteral(" interrupted=1");
    if (!levelReported)
        text += QStringLiteral(" levelReported=0");
    return driver.isEmpty() ? text : text + QStringLiteral(" driver=") + driver;
}

StandardTest::Run StandardTest::Run::fromString(const QString &plan) {
    Run run;
    run.level = levelOf(plan);
    if (run.level == 0)
        return run;
    const QStringList parts = plan.split(QLatin1Char(' '));
    for (const QString &part : parts) {
        const QString key = part.section(QLatin1Char('='), 0, 0), value = part.section(QLatin1Char('='), 1);
        if (key == QLatin1String("begin"))
            run.begin = value.toInt();
        else if (key == QLatin1String("from"))
            run.from = value.toInt();
        else if (key == QLatin1String("to"))
            run.to = value.toInt();
        else if (key == QLatin1String("warmUpPause"))
            run.warmUpPause = value.toInt();
        else if (key == QLatin1String("pause"))
            run.pause = value.toInt();
        else if (key == QLatin1String("interrupted"))
            run.interrupted = value.toInt();
        else if (key == QLatin1String("levelReported"))
            run.levelReported = value.toInt();
        else if (key == QLatin1String("driver"))
            run.driver = value;
    }
    return run;
}

StandardTest::Result StandardTest::Result::of(const Training &training) {
    const Run run = Run::fromString(training.info.plan);
    Result result;
    result.level = run.level;
    if (run.level == 0)
        return result;
    QStringList &reasons = result.reasons;
    if (training.info.excluded)
        reasons << QStringLiteral("Du hast dieses Training vom Vergleich ausgeschlossen.");
    // After these there is nothing to look at
    if (!training.isValid())
        reasons << QStringLiteral("Die Trainingsdatei fehlt oder ist beschädigt.");
    else if (run.interrupted)
        reasons << QStringLiteral("Die Verbindung zum Trainer war unterbrochen.");
    else if (run.from < 0)
        reasons << QStringLiteral("Der Test endete schon im Aufwärmen.");
    else if (!run.complete())
        reasons << QStringLiteral("Die Wertung endete nach %1 von %2 Minuten.")
                       .arg(minutes(run.to - run.from), minutes(scored));
    if (!training.isValid() || !run.complete())
        return result;

    if (run.begin > longestLead)
        reasons << QStringLiteral("Vor dem Test hast du schon %1 Minuten trainiert.").arg(minutes(run.begin));
    if (run.from - run.begin < warmingUp - 20)
        reasons << QStringLiteral("Das Aufwärmen dauerte nur %1 statt %2 Minuten.")
                       .arg(minutes(run.from - run.begin), minutes(warmingUp));
    if (run.warmUpPause > longestWarmUpPause)
        reasons << QStringLiteral("Du hast im Aufwärmen %1 Minuten Pause gemacht.").arg(minutes(run.warmUpPause));
    if (run.pause > longestPause)
        reasons << QStringLiteral("Du hast während der Wertung %1 Minuten Pause gemacht.").arg(minutes(run.pause));

    const QVector<double> power = part(training.power, run.from, run.to), heart = part(training.heart, run.from, run.to),
                          cadence = part(training.cadence, run.from, run.to),
                          resistance = part(training.resistance, run.from, run.to);
    int standing = 0, otherLevel = 0;
    for (int i = 0; i < power.size(); i++) {
        standing += cadence.at(i) == 0 || (std::isnan(cadence.at(i)) && power.at(i) == 0);
        otherLevel += !std::isnan(resistance.at(i)) && qRound(resistance.at(i)) != run.level;
    }
    if (standing > longestPause)
        reasons << QStringLiteral("Du hast während der Wertung %1 Minuten nicht getreten.").arg(minutes(standing));
    result.levelReported = run.levelReported && missing(resistance) * 2 < resistance.size();
    if (result.levelReported && otherLevel > longestOtherLevel)
        reasons << QStringLiteral("Der Trainer stand %1 Minuten nicht auf Stufe %2.").arg(minutes(otherLevel)).arg(run.level);

    const int withoutPulse = missing(heart), withoutPower = missing(power), samePulse = longestSame(heart);
    if (withoutPulse == heart.size())
        reasons << QStringLiteral("Es wurde kein Puls gemessen.");
    else if (withoutPulse > longestGap)
        reasons << QStringLiteral("Der Puls fehlte %1 Minuten.").arg(minutes(withoutPulse));
    if (samePulse > longestSamePulse)
        reasons << QStringLiteral("Der Puls stand %1 Minuten auf demselben Wert, vermutlich kam vom Pulsgurt nichts mehr.")
                       .arg(minutes(samePulse));
    if (withoutPower == power.size())
        reasons << QStringLiteral("Der Trainer hat keine Leistung gemeldet.");
    else if (withoutPower > longestGap)
        reasons << QStringLiteral("Die Leistung fehlte %1 Minuten.").arg(minutes(withoutPower));

    for (const Evaluation::Change &change : training.info.modes) {
        if (change.second > run.from && change.second < run.to) {
            reasons << QStringLiteral("Der Auswertungsmodus wurde während der Wertung geändert.");
            break;
        }
    }

    result.power = Training::average(power);
    result.heart = Training::average(heart);
    result.firstHeart = Training::average(heart.mid(0, heart.size() / 2));
    result.secondHeart = Training::average(heart.mid(heart.size() / 2));
    return result;
}

QString StandardTest::difference(const TrainingInfo &test, const TrainingInfo &reference) {
    const Run run = Run::fromString(test.plan), other = Run::fromString(reference.plan);
    if (run.level == 0 || other.level == 0)
        return QStringLiteral("kein Standardtest");
    QStringList parts;
    if (test.simulated != reference.simulated)
        parts << (test.simulated ? QStringLiteral("simuliert") : QStringLiteral("nicht simuliert"));
    if (run.level != other.level)
        parts << QStringLiteral("Stufe %1 statt %2").arg(run.level).arg(other.level);
    if (test.device != reference.device)
        parts << QStringLiteral("anderes Gerät");
    if (run.driver != other.driver)
        parts << QStringLiteral("anderer Trainer oder Treiber");
    const int mode = modeAt(test, run.from), otherMode = modeAt(reference, other.from);
    if (mode != otherMode)
        parts << QStringLiteral("Auswertung %1 statt %2").arg(nameOfMode(mode), nameOfMode(otherMode));
    if (test.powerFactor != reference.powerFactor)
        parts << QStringLiteral("%1 statt %2").arg(correction(test.powerFactor), correction(reference.powerFactor));
    return parts.join(QStringLiteral(", "));
}
