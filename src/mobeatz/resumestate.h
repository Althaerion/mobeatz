#ifndef MOBEATZ_RESUMESTATE_H
#define MOBEATZ_RESUMESTATE_H

#include "bluetoothdevicetype.h"

#include <QJsonObject>
#include <QString>

/** What resuming a training (Fortsetzen) needs besides its file and the other columns of the database. */
struct ResumeState {
    BLUETOOTH_TYPE machine = UNKNOWN; // UNKNOWN: a training from before this was noted, it cannot be resumed
    QString trainer;                  // the name for the person
    int targetMinutes = 0;            // the Zielzeit, 0 without one
    QJsonObject plan;                 // PlanState::toJson()

    /** Stored in the column resume. Empty for UNKNOWN. */
    QString toString() const;
    static ResumeState fromString(const QString &text);
};

#endif // MOBEATZ_RESUMESTATE_H
