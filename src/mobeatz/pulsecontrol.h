#ifndef MOBEATZ_PULSECONTROL_H
#define MOBEATZ_PULSECONTROL_H

#include "pulseevent.h"
#include "resistancecontrol.h"

#include <QObject>
#include <QPointer>
#include <QVector>

class LiveState;

/**
 * Holds the pulse at a target by the resistance of the trainer (Pulsregelung), part of the live state. Not tried on a
 * real trainer yet.
 *
 * In doubt it does not raise. It goes one level at a time, never above the highest level the person allows, and leaves
 * the level as it is when it ends or pauses. Only start() makes it active: nothing resumes it by itself, and nothing
 * of that is stored.
 */
class PulseControl : public QObject {
    Q_OBJECT
    /** The function is switched on in the wizard. Without it nothing of this is to be seen. */
    Q_PROPERTY(bool offered READ offered NOTIFY changed)
    Q_PROPERTY(State state READ state NOTIFY changed)
    /** bpm. Stored, like the next two. */
    Q_PROPERTY(int target READ target WRITE setTarget NOTIFY changed)
    Q_PROPERTY(int maximumLevel READ maximumLevel WRITE setMaximumLevel NOTIFY changed)
    /** Seconds between two changes. */
    Q_PROPERTY(int interval READ interval WRITE setInterval NOTIFY changed)
    /** What it does now, or why it does nothing. */
    Q_PROPERTY(QString status READ status NOTIFY changed)
    /** The last event of this training, empty without one, and its second. */
    Q_PROPERTY(QString lastText READ lastText NOTIFY changed)
    Q_PROPERTY(int lastSecond READ lastSecond NOTIFY changed)
    /** Why start() is not possible now, empty if it is. */
    Q_PROPERTY(QString refusal READ refusal NOTIFY changed)
    /** Paused because the connection to the trainer was lost, or there is another one. */
    Q_PROPERTY(bool interrupted READ interrupted NOTIFY changed)
    /** A plan sets the resistance. start() takes that from it. */
    Q_PROPERTY(bool replacesPlan READ replacesPlan NOTIFY changed)

  public:
    enum State { Off, Active, Paused };
    Q_ENUM(State)

    static constexpr int shortestInterval = 20, longestInterval = 30; // s
    static constexpr int lowestTarget = 80;                           // bpm

    // All in ms
    static constexpr qint64 silentTime = 10000;  ///< Without a pulse for this long it never raises
    static constexpr qint64 lostTime = 30000;    ///< and after this it pauses
    static constexpr qint64 frozenTime = 30000;  ///< The same for a pulse that never changes
    static constexpr qint64 brokenTime = 120000; ///< and pauses after this,
    static constexpr qint64 brokenTimeAtTarget = 300000; ///< or this: a steady person may stay on one number a while
    static constexpr qint64 answerTime = 20000;  ///< The trainer has to report the commanded level by then

    explicit PulseControl(QObject *parent = nullptr);
    void connectTo(ResistanceControl *control);

    bool offered() const { return m_offered; }
    State state() const { return m_state; }
    int target() const;
    /** The end of zone 4: the control is not made for more. */
    Q_INVOKABLE int highestTarget() const;
    void setTarget(int target);
    int maximumLevel() const;
    void setMaximumLevel(int level);
    int interval() const;
    void setInterval(int seconds);
    QString status() const { return m_status; }
    QString lastText() const { return m_events.isEmpty() ? QString() : m_events.constLast().text(); }
    int lastSecond() const { return m_events.isEmpty() ? 0 : m_events.constLast().second; }
    QString refusal() const;
    bool replacesPlan() const { return m_control && m_control->owner() == ResistanceControl::Plan; }
    bool interrupted() const { return m_state == Paused && m_events.constLast().kind == PulseEvent::Disconnected; }
    /** Of this training. */
    const QVector<PulseEvent> &events() const { return m_events; }

    /** The person switches it on, also after a pause. Takes the resistance from a plan. */
    Q_INVOKABLE bool start();
    Q_INVOKABLE void stop();

    /** After ResistanceControl::update() and LiveState::update(). now: the same clock. */
    void update(const LiveState &live, bluetoothdevice *device, qint64 now);
    /** From LiveState: off, and without the events of the training before. */
    void trainingStarted();

  signals:
    void changed();
    void noted(const PulseEvent &event);

  private:
    struct Sample {
        qint64 time;
        double value;
    };

    void end(State state, PulseEvent::Kind why);
    void note(PulseEvent::Kind kind, int level);
    void readPulse(qint64 now);
    void regulate(qint64 now);
    /** Mean of the samples from this long ago until that long ago, NaN with too few. */
    double mean(qint64 now, qint64 from, qint64 to) const;
    void setStatus(const QString &status);

    ResistanceControl *m_control = nullptr;
    QPointer<bluetoothdevice> m_device;
    bool m_offered = false;
    bool m_testing = false; // a Standardtest runs, its level has to stay
    State m_state = Off;
    QString m_status;
    QString m_refusal;
    QVector<PulseEvent> m_events;

    // Read with every update
    bool m_running = false;
    int m_second = 0;
    int m_maximumPulse = 0;
    qint64 m_now = 0;

    quint64 m_sequence = 0; // of the pulse of the device
    double m_heart = 0;     // the last plausible one
    qint64 m_heartAt = -1;  // -1 without one
    qint64 m_sameSince = 0; // the pulse has this value
    bool m_odd = false;     // the last value was implausible
    qint64 m_pedalingSince = -1;
    QVector<Sample> m_samples; // since start(), at most the last 30 seconds

    qint64 m_changedAt = 0;     // the last change, or start()
    qint64 m_loweredAt = -1;    // -1 not since start()
    bool m_lastLowered = false; // the last change went down
    int m_tooHigh = 0;          // the pulse went over the target on this level, 0 without one
};

#endif // MOBEATZ_PULSECONTROL_H
