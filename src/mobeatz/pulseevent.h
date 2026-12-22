#ifndef MOBEATZ_PULSEEVENT_H
#define MOBEATZ_PULSEEVENT_H

#include <QString>

/** Something the control by the pulse (PulseControl) did, with the reason. Kept with the training. */
struct PulseEvent {
    enum Kind {
        Unknown, ///< Written by another version of the app
        Started,
        Raised,
        Lowered,
        // Paused, until the person switches it on again
        Intervened,     ///< The person changed the level at the trainer
        NoAnswer,       ///< The trainer does not report the commanded level
        NoPulse,        ///< For 30 seconds
        Implausible,    ///< For 30 seconds values no heart has
        Frozen,         ///< The same value for minutes
        TrainingPaused,
        Asleep,         ///< The app did not run for a while
        AboveMaximum,   ///< The person set the highest level below the current one
        // Off
        Stopped,        ///< By the person
        Disconnected,
        Replaced,       ///< A plan sets the resistance now
        SwitchedOff,    ///< The function, in the settings
    };

    int second = 0; ///< Of the training, without pauses
    Kind kind = Unknown;
    int level = 0; ///< After it
    int heart = 0; ///< 0 without a pulse
    int target = 0;
    int maximumLevel = 0;

    /** What happened and why, for the person. */
    QString text() const;
    /** For the database and the raw recording: "312 raised 8 118 130 10". No commas. */
    QString toString() const;
    static PulseEvent fromString(const QString &text);

    bool operator==(const PulseEvent &other) const { return toString() == other.toString(); }
};

#endif // MOBEATZ_PULSEEVENT_H
