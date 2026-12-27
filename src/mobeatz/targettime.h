#ifndef MOBEATZ_TARGETTIME_H
#define MOBEATZ_TARGETTIME_H

#include <QObject>

class LiveState;
class PlanState;

/**
 * The duration somebody has chosen for a training without a plan (Zielzeit), part of the live state. It counts the time
 * without pauses, also across a lost connection. The training goes on after it. It is for one training, the next one
 * only gets it suggested.
 *
 * It also says when something is to be said about the time: its marks and every ten minutes, what is done or what is
 * left. The latter also without a chosen time, but never in a training with a plan.
 */
class TargetTime : public QObject {
    Q_OBJECT
    /** One can be chosen: the training has no plan. */
    Q_PROPERTY(bool offered READ offered NOTIFY changed)
    /** 0 without one. */
    Q_PROPERTY(int minutes READ minutes NOTIFY changed)
    /** Seconds of the training. LiveState::seconds begins again after a lost connection, this does not. */
    Q_PROPERTY(int elapsed READ elapsed NOTIFY changed)
    /** Seconds left, 0 without one. */
    Q_PROPERTY(int remaining READ remaining NOTIFY changed)
    /** 0 to 1 */
    Q_PROPERTY(double progress READ progress NOTIFY changed)
    /** The last one that was chosen, in minutes. 0 if there was none yet. */
    Q_PROPERTY(int suggestion READ suggestion NOTIFY changed)

  public:
    static constexpr int longest = 600; // minutes

    explicit TargetTime(const PlanState &plan, QObject *parent = nullptr);

    /** Before the start or in the training. False if so much time is already over, or with a plan. */
    Q_INVOKABLE bool choose(int minutes);
    /** The training goes on without one. */
    Q_INVOKABLE void remove();

    bool offered() const;
    int minutes() const { return m_minutes; }
    int elapsed() const { return m_elapsed; }
    int remaining() const { return qMax(0, m_minutes * 60 - m_elapsed); }
    double progress() const { return m_minutes > 0 ? qMin(1.0, m_elapsed / (m_minutes * 60.0)) : 0; }
    int suggestion() const;

    void update(const LiveState &live); // from LiveState
    /** The last seconds became a pause. Its sentences may come again. */
    void goBack(int seconds);
    /** The training is over. What is chosen from now on is for the next one. */
    void trainingFinished();
    /** The training goes on at this second (Fortsetzen). minutes: as chosen then, 0 without. */
    void resume(int minutes, int second);

  signals:
    void changed();
    // Each comes at most once for a chosen time. What is already over when it is chosen does not come
    void half();
    /** Only from 15 minutes on. */
    void fiveMinutesLeft();
    void reached();
    /** Minutes of the training are done: every ten up to two hours, then every half hour up to five. */
    void praise(int minutes);
    /** Minutes are left, from the half of the chosen time on. */
    void remainingTime(int minutes);

  private:
    void announce(int before);
    /** praise and remainingTime */
    void announceBetween(int before);

    const PlanState &m_plan;
    int m_minutes = 0;
    int m_elapsed = 0;
    int m_seconds = 0; // of LiveState at the last update
    bool m_lost = false; // the connection, since the last second
};

#endif // MOBEATZ_TARGETTIME_H
