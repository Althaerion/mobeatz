#ifndef MOBEATZ_PULSECONTROL_H
#define MOBEATZ_PULSECONTROL_H

#include "powercontrol.h"
#include "pulseevent.h"
#include "pulsemodel.h"
#include "resistancecontrol.h"
#include "resistancemode.h"

#include <QPointer>
#include <QVector>

class LiveState;

/**
 * Holds the pulse at a target (Pulsregelung), part of the live state. Not tried on a real trainer yet.
 *
 * It learns how the pulse of the person answers to power and cadence (PulseModel), and goes straight to the W with which
 * the pulse settles at the target. As long as it does not know her well it asks for fewer. Then it waits for the effect:
 * what the pulse really does always counts more than what was expected.
 * PowerControl holds these W meanwhile: when the person pedals faster the level goes down at once, before the pulse
 * knows. This one alone has the permission in ResistanceControl.
 *
 * When the trainer takes no levels, or the person wants it so, it only says the level (ResistanceControl::guiding). It
 * calculates the same way, but a change counts from the moment the person has made it.
 *
 * In doubt it does not raise. It never goes above the highest level the person allows, and leaves the level as it is
 * when it ends or pauses. Only start() makes it active: nothing resumes it by itself, and nothing of that is stored.
 */
class PulseControl : public ResistanceMode {
    Q_OBJECT
    /** bpm. Stored, like the next two. */
    Q_PROPERTY(int target READ target WRITE setTarget NOTIFY changed)
    Q_PROPERTY(int maximumLevel READ maximumLevel WRITE setMaximumLevel NOTIFY changed)
    /** bpm the pulse may be off the target, stored like the next two. */
    Q_PROPERTY(int window READ window WRITE setWindow NOTIFY changed)
    /** Seconds after a change until it raises, or lowers because of the pulse. */
    Q_PROPERTY(int interval READ interval WRITE setInterval NOTIFY changed)
    /** Seconds the pulse follows later (Pulsverzögerung). */
    Q_PROPERTY(int delay READ delay WRITE setDelay NOTIFY changed)
    /** The last event of this training, empty without one, and its second. */
    Q_PROPERTY(QString lastText READ lastText NOTIFY changed)
    Q_PROPERTY(int lastSecond READ lastSecond NOTIFY changed)
    /** What it knows of the person: "Lernt noch: 40 Werte ...", for the page */
    Q_PROPERTY(QString knowledge READ knowledge NOTIFY changed)
    /** Paused because the connection to the trainer was lost, or there is another one. */
    Q_PROPERTY(bool interrupted READ interrupted NOTIFY changed)
    /** A plan sets the resistance. start() takes that from it. */
    Q_PROPERTY(bool replacesPlan READ replacesPlan NOTIFY changed)

  public:
    static constexpr int shortestInterval = 20, longestInterval = 30; // s
    static constexpr int lowestTarget = 80;                           // bpm
    static constexpr int smallestWindow = 3, largestWindow = 10;      // bpm
    static constexpr int shortestDelay = 20, longestDelay = 90;       // s

    // All in ms
    static constexpr qint64 silentTime = 10000;  ///< Without a pulse for this long it never raises
    static constexpr qint64 lostTime = 30000;    ///< and after this it pauses
    static constexpr qint64 frozenTime = 30000;  ///< The same for a pulse that never changes
    static constexpr qint64 brokenTime = 120000; ///< and pauses after this,
    static constexpr qint64 brokenTimeAtTarget = 300000; ///< or this: a steady person may stay on one number a while
    static constexpr qint64 answerTime = 20000;  ///< The trainer has to report the commanded level by then

    explicit PulseControl(QObject *parent = nullptr);
    /** power: sets the level for this one. */
    void connectTo(ResistanceControl *control, PowerControl *power);

    QString id() const override { return QStringLiteral("pulse"); }
    QString name() const override { return QStringLiteral("Puls"); }
    QString unit() const override { return QStringLiteral("bpm"); }
    bool offered() const override { return m_offered; }
    State state() const override { return m_state; }
    int target() const override;
    /** The end of zone 4: the control is not made for more. */
    Q_INVOKABLE int highestTarget() const;
    void setTarget(int target) override;
    /** Of this control, never above ResistanceControl::maximumLevel(). */
    int maximumLevel() const;
    void setMaximumLevel(int level);
    int interval() const;
    void setInterval(int seconds);
    int window() const;
    void setWindow(int beats);
    int delay() const;
    void setDelay(int seconds);
    /** W it wants now, 0 while it does not know. */
    int power() const { return qIsFinite(m_power) ? qRound(m_power) : 0; }
    QString status() const override { return m_status; }
    QString lastText() const { return m_events.isEmpty() ? QString() : m_events.constLast().text(); }
    int lastSecond() const { return m_events.isEmpty() ? 0 : m_events.constLast().second; }
    QString refusal() const override;
    bool replacesPlan() const { return m_control && m_control->owner() == ResistanceControl::Plan; }
    bool interrupted() const { return m_state == Paused && m_events.constLast().kind == PulseEvent::Disconnected; }
    QString knowledge() const;
    /** The pulse is too high, or will be: whoever says the level says it again. */
    bool urgent() const { return m_state == Active && m_tooHigh; }
    const PulseModel &model() const { return m_model; }
    /** While active: the status is more than where the pulse is and goes, for example that there is none. */
    bool notable() const { return m_state == Active && !isOrdinary(m_status); }
    /** From the stored trainings. For the next training, or at once when the running one has taught nothing yet. */
    void setLearned(const PulseModel &model);
    /** Of this training. */
    const QVector<PulseEvent> &events() const { return m_events; }

    /** Takes the resistance from a plan. */
    bool start() override;
    void stop() override;

    /** After ResistanceControl::update(), LiveState::update() and PowerControl::update(). now: the same clock. */
    void update(const LiveState &live, bluetoothdevice *device, qint64 now);
    /** From LiveState: off, and without the events of the training before. */
    void trainingStarted();

  signals:
    void noted(const PulseEvent &event);

  private:
    struct Sample {
        qint64 time;
        double value;
    };

    void end(State state, PulseEvent::Kind why);
    void note(PulseEvent::Kind kind, int level, const PowerControl::Answer &change = {});
    void readPulse(qint64 now);
    void regulate(qint64 now);
    /** What the pulse needs now. Returns the status. */
    QString judge(qint64 now, int level, PowerControl::Order &order) const;
    /** When the person has pedaled faster for long enough the pulse has answered. */
    void watchCadence(qint64 now);
    /** At the start, and after the person has chosen a level: what it gives is what she needs. */
    void measurePower(qint64 now, int level);
    /** W to hold now. While she is on her way to a higher level already those that she needs there. */
    double heldPower() const;
    /** So many W at the cadence of now that had been so many at the one then: for the same pulse it needs fewer when she
        pedals faster. */
    double atCadence(double power, double then) const;
    /** Mean of the samples from this long ago until that long ago, NaN with too few. */
    double mean(qint64 now, qint64 from, qint64 to) const;
    void setStatus(const QString &status);
    static bool isOrdinary(const QString &status);
    /** While guiding and until the pace has settled no level changes: that says more than an ordinary status. */
    QString orPace(const QString &status) const;

    ResistanceControl *m_control = nullptr;
    PowerControl *m_powerControl = nullptr;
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

    PulseModel m_learned, m_model; // from the stored trainings, and with the running one
    int m_modelSecond = -1;        // the last one it was given

    double m_power = qQNaN();      // W, so many the person needs. NaN while unknown
    double m_cadence = qQNaN();    // rpm, with these
    bool m_measures = false;       // m_power is only expected yet
    double m_expected = qQNaN();   // W, when it cannot be measured
    bool m_tooHigh = false;        // the pulse, or it is on its way there
    double m_wish = qQNaN(), m_wishCadence = 0; // W the pulse wanted last, at these rpm: she may take her time to set the level
    qint64 m_changedAt = 0;        // the last change of the level, or start()
    bool m_lastRaised = false;     // it went up
    qint64 m_steppedAt = 0;        // the last one because of the pulse, or start()
    bool m_stepped = false;        // there was one since start()
    qint64 m_loweredAt = -1;       // the last one down because of the pulse, -1 not since start()
    bool m_lastLowered = false;    // that was the last one because of the pulse
    double m_tooMuch = qInf();     // W, with them the pulse went over the target,
    double m_tooMuchCadence = 0;   // at these rpm. Slower the same power means a lower pulse
    double m_triedCadence = qQNaN(); // rpm, with them the pulse has had time to answer
    qint64 m_fasterSince = -1;       // clearly faster than that, -1 not
};

#endif // MOBEATZ_PULSECONTROL_H
