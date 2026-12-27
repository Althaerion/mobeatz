#include "pulseevent.h"

#include <QStringList>

namespace {
// In the order of PulseEvent::Kind. Stored, never change one
const char *const ids[] = {"unknown",    "started", "raised",         "lowered", "intervened",   "noanswer",
                           "nopulse",    "implausible", "frozen",     "trainingpaused", "asleep", "abovemaximum",
                           "stopped",    "disconnected", "replaced",  "switchedoff", "relieved",      "loaded",
                           "setbyperson"};
constexpr int kinds = sizeof(ids) / sizeof(ids[0]);
} // namespace

QString PulseEvent::toString() const {
    const QString text = QStringLiteral("%1 %2 %3 %4 %5 %6")
                             .arg(second)
                             .arg(QLatin1String(ids[kind]))
                             .arg(level)
                             .arg(heart)
                             .arg(target)
                             .arg(maximumLevel);
    return before == 0 ? text : text + QStringLiteral(" %1 %2 %3").arg(before).arg(power).arg(neededPower);
}

PulseEvent PulseEvent::fromString(const QString &text) {
    const QStringList parts = text.split(QLatin1Char(' '));
    PulseEvent event;
    event.second = parts.value(0).toInt();
    for (int i = 0; i < kinds; i++)
        if (parts.value(1) == QLatin1String(ids[i]))
            event.kind = Kind(i);
    event.level = parts.value(2).toInt();
    event.heart = parts.value(3).toInt();
    event.target = parts.value(4).toInt();
    event.maximumLevel = parts.value(5).toInt();
    event.before = parts.value(6).toInt();
    event.power = parts.value(7).toInt();
    event.neededPower = parts.value(8).toInt();
    return event;
}

QString PulseEvent::text() const {
    switch (kind) {
    case Started:
        return QStringLiteral("Eingeschaltet bei Stufe %1, Ziel %2 bpm, höchstens Stufe %3").arg(level).arg(target).arg(maximumLevel);
    case Raised:
        return QStringLiteral("Stufe %1 auf %2: Puls %3 unter dem Ziel %4").arg(before > 0 ? before : level - 1).arg(level).arg(heart).arg(target);
    case Lowered:
        return QStringLiteral("Stufe %1 auf %2: Puls %3 über dem Ziel %4").arg(before > 0 ? before : level + 1).arg(level).arg(heart).arg(target);
    case Relieved:
    case Loaded:
        return QStringLiteral("Stufe %1 auf %2: %3 W statt %4 W, die der Puls braucht")
            .arg(before)
            .arg(level)
            .arg(power)
            .arg(neededPower);
    case Intervened:
        return QStringLiteral("Pausiert: Stufe %1 von Hand gewählt").arg(level);
    case NoAnswer:
        return QStringLiteral("Pausiert: Der Trainer bestätigt die Stufe nicht");
    case NoPulse:
        return QStringLiteral("Pausiert: kein Puls");
    case Implausible:
        return QStringLiteral("Pausiert: Puls unplausibel");
    case Frozen:
        return QStringLiteral("Pausiert: Puls steht still bei %1").arg(heart);
    case TrainingPaused:
        return QStringLiteral("Pausiert: Training angehalten");
    case Asleep:
        return QStringLiteral("Pausiert: Die App war angehalten");
    case AboveMaximum:
        return QStringLiteral("Pausiert: Stufe %1 liegt über der Höchststufe %2").arg(level).arg(maximumLevel);
    case Stopped:
        return QStringLiteral("Von dir gestoppt");
    case Disconnected:
        return QStringLiteral("Pausiert: Verbindung zum Trainer verloren");
    case Replaced:
        return QStringLiteral("Beendet: Die Vorgabe oder „Watt halten“ stellt den Widerstand");
    case SwitchedOff:
        return QStringLiteral("Beendet: Funktion abgeschaltet");
    case SetByPerson:
        return QStringLiteral("Stufe %1 auf %2 von dir gestellt").arg(before).arg(level);
    case Unknown:
        break;
    }
    return QStringLiteral("Unbekanntes Ereignis");
}
