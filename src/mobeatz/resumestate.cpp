#include "resumestate.h"

#include <QJsonDocument>

QString ResumeState::toString() const {
    if (machine == UNKNOWN)
        return QStringLiteral("");
    QJsonObject object{{QStringLiteral("machine"), int(machine)}, {QStringLiteral("trainer"), trainer}};
    if (targetMinutes > 0)
        object[QStringLiteral("target")] = targetMinutes;
    if (!plan.isEmpty())
        object[QStringLiteral("plan")] = plan;
    return QString::fromUtf8(QJsonDocument(object).toJson(QJsonDocument::Compact));
}

ResumeState ResumeState::fromString(const QString &text) {
    const QJsonObject object = QJsonDocument::fromJson(text.toUtf8()).object();
    ResumeState state;
    const int machine = object[QStringLiteral("machine")].toInt();
    if (machine > UNKNOWN && machine <= STAIRCLIMBER)
        state.machine = BLUETOOTH_TYPE(machine);
    state.trainer = object[QStringLiteral("trainer")].toString();
    state.targetMinutes = object[QStringLiteral("target")].toInt();
    state.plan = object[QStringLiteral("plan")].toObject();
    return state;
}
