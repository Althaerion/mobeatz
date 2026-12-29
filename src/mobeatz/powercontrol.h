#ifndef MOBEATZ_POWERCONTROL_H
#define MOBEATZ_POWERCONTROL_H

#include "powermodel.h"
#include "resistancecontrol.h"
#include "resistancemode.h"

#include <QPointer>
#include <QVector>
#include <QtNumeric>

class LiveState;

/**
 * Holds the power at a target by the resistance of the trainer (Watt halten), part of the live state. Not tried on a
 * real trainer yet.
 *
 * It learns which level gives which power (PowerModel), also while it is off. As long as it does not know that, every
 * change is one level. When it does, it goes straight to the level for the target. It looks at the effect before the next
 * change. Only when the person suddenly pedals faster it lowers without waiting, see largestRelief. In doubt it does not
 * raise. It never goes above the highest level the person allows, and leaves the level as it is when it ends or pauses.
 * Only start() makes it active: nothing resumes it by itself, and nothing of that is stored.
 *
 * When the trainer takes no levels, or the person wants it so, it only says the level (ResistanceControl::guiding). It
 * calculates the same way, but a change counts from the moment the person has made it, whatever level she took.
 *
 * While PulseControl is active this one is off, but sets the level for it, see hold().
 */
class PowerControl : public ResistanceMode {
    Q_OBJECT
    /** W, stored. */
    Q_PROPERTY(int target READ target WRITE setTarget NOTIFY changed)
    Q_PROPERTY(int targetStep READ targetStep CONSTANT)
    /** Percent the power may be off the target, at least 8 W. Stored. */
    Q_PROPERTY(int window READ window WRITE setWindow NOTIFY changed)
    Q_PROPERTY(int maximumLevel READ maximumLevel WRITE setMaximumLevel NOTIFY changed)
    /** The last thing it did in this training and why, empty without one, and its second. */
    Q_PROPERTY(QString lastText READ lastText NOTIFY changed)
    Q_PROPERTY(int lastSecond READ lastSecond NOTIFY changed)
    /** Paused because the connection to the trainer was lost, or there is another one. */
    Q_PROPERTY(bool interrupted READ interrupted NOTIFY changed)
    /** A plan sets the resistance. start() takes that from it. */
    Q_PROPERTY(bool replacesPlan READ replacesPlan NOTIFY changed)

  public:
    static constexpr int lowestTarget = 30, highestTarget = 500; // W
    static constexpr int smallestWindow = 3, largestWindow = 10;  // %

    // All in ms
    static constexpr qint64 interval = 10000;   ///< Between two changes, except to relieve
    static constexpr qint64 meanTime = 5000;    ///< The power is a mean over this
    static constexpr qint64 silentTime = 3000;  ///< Without values for this long it changes nothing
    static constexpr qint64 lostTime = 30000;   ///< and after this it pauses
    static constexpr qint64 answerTime = 20000; ///< The trainer has to report the commanded level by then, or be on its way
    static constexpr int largestChange = 3;     ///< Levels, when it knows the trainer but not the level for the target
    /** Levels of a relief. In the simulation (55 to 85 rpm) 4 means up to 4 s more with too many watts, 8 is no better
        than 6. When it is not enough, the next one follows as soon as the trainer shows the effect of the one before. */
    static constexpr int largestRelief = 6;
    /** As long as it does not know the trainer a relief is only guessed: too much is raised again within half a minute. */
    static constexpr int largestGuess = 3;
    static constexpr qint64 spurtEffect = 20000; ///< See afterSpurt()

    explicit PowerControl(QObject *parent = nullptr);
    void connectTo(ResistanceControl *control);

    QString id() const override { return QStringLiteral("power"); }
    QString name() const override { return QStringLiteral("Watt"); }
    QString unit() const override { return QStringLiteral("W"); }
    bool offered() const override { return m_offered; }
    State state() const override { return m_state; }
    int target() const override;
    void setTarget(int target) override;
    int targetStep() const override { return 5; }
    /** The power may be this far from the target, W. */
    double tolerance() const { return qMax(8.0, target() * window() / 100.0); }
    int window() const;
    void setWindow(int percent);
    /** Of this control, never above ResistanceControl::maximumLevel(). */
    int maximumLevel() const;
    void setMaximumLevel(int level);
    QString status() const override { return m_status; }
    QString lastText() const { return m_lastText; }
    int lastSecond() const { return m_lastSecond; }
    QString refusal() const override;
    bool replacesPlan() const { return m_control && m_control->owner() == ResistanceControl::Plan; }
    bool interrupted() const { return m_state == Paused && m_interrupted; }

    /** What PulseControl wants now. It has the permission, and decides about pauses and limits. */
    struct Order {
        double power = qQNaN();   ///< W to hold, NaN while unknown: then only step counts
        double tooMuch = qInf();  ///< W, no raise to a level that gives so many
        int maximumLevel = 1;
        bool mayRaise = false;    ///< When the power is too low
        int step = 0;             ///< The pulse wants more (1) or less (-1), at least one level, whatever the power is
        double stepPower = qQNaN(); ///< W it needs then, NaN while unknown: one level
        int still = 0;            ///< While guiding: a step this way that the person was told is still right
        bool urgent = false;      ///< While guiding: the pulse is much too high, that waits for no even pace
    };
    struct Answer {
        int before = 0, after = 0; ///< Levels, the same when it changed nothing
        double power = qQNaN();    ///< W before
        double expected = qQNaN(); ///< W on the level after a step
        // Only while guiding
        int step = 0;              ///< The Order::step this change comes from
        bool own = false;          ///< The person did it without being told so
    };
    /** PulseControl has started. */
    void beginToHold();
    /** Sets the level for PulseControl by the rules of this control. After update(). */
    Answer hold(const Order &order);
    /** The trainer sends W that say something about the level. */
    bool measures() const;
    /** W this level gives, NaN right after a change. */
    double powerOn(int level) const { return mean(m_now, meanTime, 0, level).power; }
    /** W this level gives at the cadence of now, for a forecast. NaN when the trainer is not known well enough. */
    PowerModel::Prediction powerOf(int level) const;
    /** Mean W and rpm of the samples that are at least to and less than from ms old, NaN without. */
    double powerBetween(qint64 from, qint64 to) const { return mean(m_now, from, to).power; }
    /** The same on this level for the last seconds, while the cadence is steady. */
    double steadyPower(int level) const { return steady(m_now) ? mean(m_now, 8000, 0, level).power : qQNaN(); }
    double cadence() const { return mean(m_now, meanTime, 0).cadence; }
    double cadenceBetween(qint64 from, qint64 to) const { return mean(m_now, from, to).cadence; }
    double steadyCadence() const { return steady(m_now) ? cadence() : qQNaN(); }

    /** While guiding: how the person pedals. Every change of the wanted level waits while the pace is Changing: a few fast
        or slow strokes mean nothing. New: the wanted level is the one for a pace she has just settled into. */
    enum Pace { Even, Changing, New };
    Pace pace() const;
    /** She has settled into another pace and nobody has looked yet whether the level fits it: no other wait counts. */
    bool paceIsNew() const { return m_newPace != 0; }
    /** She has just been faster or slower for some seconds: the pulse still shows it. */
    bool afterSpurt() const { return m_control && m_control->guiding() && m_spurtAt >= 0 && m_now - m_spurtAt < spurtEffect; }

    /** Takes the resistance from the one before. */
    bool start() override;
    void stop() override;

    /** After ResistanceControl::update() and LiveState::update(). now: the same clock. */
    void update(const LiveState &live, bluetoothdevice *device, qint64 now);
    /** From LiveState: off, and without the last event. */
    void trainingStarted();

  signals:
    /** For the raw recording: "312 14 11 246 85 160 Schnell entlastet": second, level before and after, power,
        cadence, target, what. */
    void noted(const QString &event);

  private:
    struct Sample { // one a second
        qint64 time;
        double power, cadence;
        int level; // that the trainer reported with it
    };

    struct Values { // means, NaN without samples
        double power = qQNaN(), cadence = qQNaN();
        int count = 0;
    };
    static constexpr qint64 keptTime = 130000; // ms, PulseControl asks for what was some time ago
    struct Task { // what adjust() has to do, for itself or for PulseControl
        ResistanceControl::Owner owner;
        double target, tolerance, tolerableLack, tooMuch; // W, over and under the target
        int maximumLevel, largestRaise;
        bool mayRaise;
        bool direct; // straight to the level for the target, however far, when the model is sure of it
        bool guesses; // without the model: up to largestGuess levels up, and largestRelief down in a relief
        int step;    // Order::step, while it is that what changes the level
    };

    void end(State state, const QString &why);
    void disconnected();
    void note(const QString &what, int before, int after, const Values &values);
    void readValues(qint64 now);
    void regulate(qint64 now);
    /** While guiding: the person has set this level. Her change counts like one of this control. */
    void followed(int level);
    /** While guiding: this level is wanted now. False when that is not new. */
    bool want(int next);
    /** While guiding: the person is above the highest level. True then, and at least that is wanted. */
    bool limit(int level);
    /** What is wanted no longer fits. direction: only that way, 0 for both. Nothing happens without guiding. */
    void withdraw(int direction = 0);
    /** Changes the level if the power needs it. What it does or waits for, for the status. */
    QString adjust(qint64 now, int level);
    /** The person suddenly pedals faster and that is too much: lowers without waiting. False if not. */
    bool relieve(qint64 now, int level);
    /** The level that comes nearest to the target at this cadence, going from the present one up (1) or down (-1), at
        most so many levels. The present one when none is better, 0 when the model does not know enough.
        direct: so many levels when the model is sure which one is the nearest of all. */
    int fitting(int level, const Values &values, double cadence, int direction, int most, int direct = 0) const;
    /** The level for what the pulse wants, at least one up (1) or down (-1). */
    int stepTo(int level, const Values &values, int direction, double power, int highest);
    /** The last level that by a guess does not go beyond the target, at least one up or down, at most largestGuess. */
    int guessed(int level, const Values &values, int direction, int most) const;
    /** W on the next level at the same cadence, without the model a guess. */
    double expected(int level, int next, const Values &values) const;
    /** what: with the places level before, after, power and target. */
    bool change(int level, int next, const Values &values, const QString &what);
    /** What the next changes depend on. */
    void remember(int level, int next, const Values &values);
    /** Of the samples younger than from and at least to ms old. level: only of those on it. */
    Values mean(qint64 now, qint64 from, qint64 to, int level = 0) const;
    /** The cadence is the same for some seconds. */
    bool steady(qint64 now) const;
    bool settled(qint64 now) const { return m_newPace != 0 || steady(now); }
    /** While guiding: notices when the person settles into another pace. */
    void watchPace(qint64 now);
    /** Until the pace has settled, except when the pulse is much too high. */
    bool waitsForPace() const { return m_changing && !m_urgent; }
    void setStatus(const QString &status);

    ResistanceControl *m_control = nullptr;
    QPointer<bluetoothdevice> m_device;
    bool m_offered = false;
    State m_state = Off;
    bool m_interrupted = false;
    QString m_status, m_refusal, m_lastText;
    int m_lastSecond = 0;

    // Read with every update
    bool m_running = false;
    bool m_testing = false; // a Standardtest runs, its level has to stay
    int m_second = 0;
    qint64 m_now = 0;

    quint64 m_sequence = 0;  // of the power of the device
    qint64 m_valuesAt = -1;  // the last usable ones, -1 without
    QVector<Sample> m_samples; // as long as keptTime
    PowerModel m_model;
    bool m_learns = false;
    Task m_task{};
    Answer m_answer;
    // While guiding
    int m_stood = 0;      // the last level the person set
    int m_wanted = 0;     // the level she was told since then, 0 without one,
    int m_wantedStep = 0; // and its step
    bool m_stopped = false; // she has gone that way, and stands before it
    double m_wantedCadence = 0; // it was meant for these rpm
    bool m_wantedForPace = false; // and told because of a new pace
    double m_pace = qQNaN(); // rpm, the last one she had settled into
    bool m_changing = false; // she has left it, for less than longestChange
    qint64 m_leftAt = 0;     // or was last in it
    qint64 m_evenSince = 0;  // the first sample after a change
    qint64 m_spurtAt = -1;   // she came back to it, -1 not since start()
    int m_newPace = 0;       // see paceIsNew(): 1 faster, -1 slower
    qint64 m_newPaceAt = 0;
    bool m_relieves = false; // faster, and since then it has been too much
    bool m_urgent = false;   // Order::urgent
    qint64 m_storedAt = 0; // the model

    qint64 m_changedAt = 0; // the last change, or start()
    int m_direction = 0;    // of the last change: 1 up, -1 down, 0 not since start()
    double m_spurtFrom = qQNaN(); // the cadence before it rose, while the relief goes on. NaN without
    // It was too much on this level, with these values. 0 without one
    int m_tooMuchLevel = 0;
    double m_tooMuchPower = 0, m_tooMuchCadence = 0;
    qint64 m_tooMuchAt = 0;
};

#endif // MOBEATZ_POWERCONTROL_H
