#ifndef MOBEATZ_PLANSTATE_H
#define MOBEATZ_PLANSTATE_H

#include "resistancecontrol.h"
#include "trainingplan.h"

#include <QJsonObject>
#include <QObject>
#include <QPointer>
#include <functional>

class LiveState;

/**
 * The plan of the running training, part of the live state. The sections run in a training program of QZ (trainprogram),
 * which stands still in a pause. That program gets only the durations: the pulse zone and the power of a row would let
 * QZ change the speed of a treadmill, and the resistance needs the permission. So the level goes from here through the
 * ResistanceControl.
 */
class PlanState : public QObject {
    Q_OBJECT
    /** A plan is loaded and not over. */
    Q_PROPERTY(bool active READ active NOTIFY changed)
    /** Its first section has begun. */
    Q_PROPERTY(bool started READ started NOTIFY changed)
    /** The last section is over, the training goes on without targets. */
    Q_PROPERTY(bool finished READ finished NOTIFY changed)
    /** The plan of the current training, for the reference in the saved one. Empty without or after abort(). */
    Q_PROPERTY(QString trainingId READ trainingId NOTIFY changed)
    Q_PROPERTY(QString trainingName READ trainingName NOTIFY changed)

    // Of the loaded plan
    Q_PROPERTY(QString id READ id NOTIFY loaded)
    Q_PROPERTY(QString name READ name NOTIFY loaded)
    /** All sections, repetitions one by one: seconds, kind, value, text. */
    Q_PROPERTY(QVariantList sections READ sections NOTIFY loaded)

    /** Of the current section, from 0. */
    Q_PROPERTY(int index READ index NOTIFY changed)
    Q_PROPERTY(int count READ count NOTIFY loaded)
    /** Seconds left in the section. */
    Q_PROPERTY(int remaining READ remaining NOTIFY changed)
    /** 0 to 1 */
    Q_PROPERTY(double progress READ progress NOTIFY changed)
    Q_PROPERTY(int totalRemaining READ totalRemaining NOTIFY changed)
    Q_PROPERTY(QString target READ target NOTIFY changed)
    /** "Ende" in the last section. */
    Q_PROPERTY(QString nextTarget READ nextTarget NOTIFY changed)
    /** For a target level: who sets it, or why it is not set. Empty for the other targets. */
    Q_PROPERTY(QString resistanceText READ resistanceText NOTIFY changed)

  public:
    /** Hands the rows over to QZ, which replaces its program by them. Returns the new program, null if impossible. */
    using Loader = std::function<trainprogram *(const QList<trainrow> &rows, const QString &name)>;

    explicit PlanState(QObject *parent = nullptr) : QObject(parent) {}
    void connectTo(ResistanceControl *control, const Loader &loader);

    /** Begins with the training, in a running one with the next second. Takes back the permission. */
    bool load(const TrainingPlan &plan);
    /** Drops the plan, the training goes on. */
    Q_INVOKABLE void abort();
    /** Ends the current section. */
    Q_INVOKABLE void skip();

    bool active() const { return m_active; }
    bool started() const { return m_active && m_started; }
    bool finished() const { return m_finished; }
    QString trainingId() const { return m_trainingId; }
    QString trainingName() const { return m_trainingName; }
    QString id() const { return m_plan.id; }
    QString name() const { return m_plan.name; }
    QVariantList sections() const;
    int index() const { return m_index; }
    int count() const { return m_sections.size(); }
    int remaining() const { return m_remaining; }
    double progress() const;
    int totalRemaining() const;
    QString target() const;
    QString nextTarget() const;
    QString resistanceText() const;
    /** The current target, null without a plan. */
    const PlanSection *section() const { return m_active ? &m_sections.at(m_index) : nullptr; }
    /** How far the value of the trainer or the pulse is above the target, 0 in the zone, NaN without a value. */
    double deviation(const LiveState &live) const;

    // From LiveState
    void update(const LiveState &live);
    void trainingStarted();
    /** The last seconds became a pause, the training is at this second again. A plan that has ended meanwhile comes back
        without the permission. */
    void goBack(int seconds, int second);

    /** What resume() needs. Empty without a plan in this training. */
    QJsonObject toJson() const;
    /** The training goes on at this second (Fortsetzen), its plan too, without the permission. */
    void resume(const QJsonObject &noted, int second);

  signals:
    void loaded();
    void changed();
    /** By abort(), not by the end of the training. */
    void aborted();

  private:
    void over();
    /** Loads it with this second of the training behind it, see m_ahead. False if it was over by then. */
    bool goOn(const TrainingPlan &plan, int second, int ahead);
    /** Section and remaining time from the program. */
    void readPlace();
    /** Seconds of the plan that are over. */
    int elapsed() const;
    /** True if a section has another level now. */
    bool limitLevels();
    void ask();

    ResistanceControl *m_control = nullptr;
    Loader m_loader;
    QPointer<trainprogram> m_program;
    TrainingPlan m_plan;
    QVector<PlanSection> m_sections; // of m_plan, no level above m_highest
    int m_highest = 0; // level of the trainer, 0 while unknown
    bool m_active = false;
    bool m_started = false;
    bool m_finished = false;
    bool m_running = false; // the training
    bool m_allowed = false;
    int m_index = 0;
    int m_remaining = 0;
    int m_ahead = 0; // the plan of the training, s. It has begun later, or a section was skipped
    QString m_trainingId;
    QString m_trainingName;
};

#endif // MOBEATZ_PLANSTATE_H
