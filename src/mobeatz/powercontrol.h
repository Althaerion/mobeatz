#ifndef MOBEATZ_POWERCONTROL_H
#define MOBEATZ_POWERCONTROL_H

#include "resistancecontrol.h"

#include <QObject>
#include <QPointer>
#include <QVector>
#include <QtNumeric>

class LiveState;

/**
 * Holds the power at a target by the resistance of the trainer (Watt halten), part of the live state. Not tried on a
 * real trainer yet.
 *
 * It knows nothing about the trainer: every change is one level, and it looks at the effect before the next one. Only
 * when the person suddenly pedals faster it lowers without waiting, up to largestRelief levels at once. In doubt it
 * does not raise. It never goes above the highest level the person allows, and leaves the level as it is when it ends
 * or pauses. Only start() makes it active: nothing resumes it by itself, and nothing of that is stored.
 */
class PowerControl : public QObject {
    Q_OBJECT
    /** The function is switched on in the wizard. Without it nothing of this is to be seen. */
    Q_PROPERTY(bool offered READ offered NOTIFY changed)
    Q_PROPERTY(State state READ state NOTIFY changed)
    /** W, stored. */
    Q_PROPERTY(int target READ target WRITE setTarget NOTIFY changed)
    Q_PROPERTY(int maximumLevel READ maximumLevel WRITE setMaximumLevel NOTIFY changed)
    /** What it does now, or why it does nothing. */
    Q_PROPERTY(QString status READ status NOTIFY changed)
    /** The last thing it did in this training and why, empty without one, and its second. */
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

    static constexpr int lowestTarget = 30, highestTarget = 500; // W

    // All in ms
    static constexpr qint64 interval = 10000;   ///< Between two changes, except to relieve
    static constexpr qint64 meanTime = 5000;    ///< The power is a mean over this
    static constexpr qint64 silentTime = 3000;  ///< Without values for this long it changes nothing
    static constexpr qint64 lostTime = 30000;   ///< and after this it pauses
    static constexpr qint64 answerTime = 20000; ///< The trainer has to report the commanded level by then
    /** Levels. A relief is guessed from two seconds. With 3 one that was too much is raised again within half a minute,
        and the next one follows as soon as the trainer shows the effect of the one before. */
    static constexpr int largestRelief = 3;

    explicit PowerControl(QObject *parent = nullptr);
    void connectTo(ResistanceControl *control);

    bool offered() const { return m_offered; }
    State state() const { return m_state; }
    int target() const;
    void setTarget(int target);
    /** The power may be this far from the target, W. */
    double tolerance() const { return qMax(8.0, target() * 0.05); }
    int maximumLevel() const;
    void setMaximumLevel(int level);
    QString status() const { return m_status; }
    QString lastText() const { return m_lastText; }
    int lastSecond() const { return m_lastSecond; }
    QString refusal() const;
    bool replacesPlan() const { return m_control && m_control->owner() == ResistanceControl::Plan; }
    bool interrupted() const { return m_state == Paused && m_interrupted; }

    /** The person switches it on, also after a pause. Takes the resistance from the one before. */
    Q_INVOKABLE bool start();
    Q_INVOKABLE void stop();

    /** After ResistanceControl::update() and LiveState::update(). now: the same clock. */
    void update(const LiveState &live, bluetoothdevice *device, qint64 now);
    /** From LiveState: off, and without the last event. */
    void trainingStarted();

  signals:
    void changed();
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
    static constexpr qint64 keptTime = 22000; // ms

    void end(State state, const QString &why);
    void disconnected();
    void note(const QString &what, int before, int after, const Values &values);
    void readValues(qint64 now);
    void regulate(qint64 now);
    /** The person suddenly pedals faster and that is too much: lowers without waiting. False if not. */
    bool relieve(qint64 now, int level);
    /** what: with the places level before, after, power and target. */
    void lower(int level, int levels, const Values &values, const QString &what);
    /** Of the samples younger than from and at least to ms old. level: only of those on it. */
    Values mean(qint64 now, qint64 from, qint64 to, int level = 0) const;
    /** The cadence is the same for some seconds. */
    bool steady(qint64 now) const;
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

    qint64 m_changedAt = 0; // the last change, or start()
    int m_direction = 0;    // of the last change: 1 up, -1 down, 0 not since start()
    double m_spurtFrom = qQNaN(); // the cadence before it rose, while the relief goes on. NaN without
    // It was too much on this level, with these values. 0 without one
    int m_tooMuchLevel = 0;
    double m_tooMuchPower = 0, m_tooMuchCadence = 0;
    qint64 m_tooMuchAt = 0;
};

#endif // MOBEATZ_POWERCONTROL_H
