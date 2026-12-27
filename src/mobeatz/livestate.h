#ifndef MOBEATZ_LIVESTATE_H
#define MOBEATZ_LIVESTATE_H

#include "cycling.h"
#include "earliertrainings.h"
#include "heartzones.h"
#include "levelsuggestion.h"
#include "livehistory.h"
#include "livemetric.h"
#include "musicbeat.h"
#include "planstate.h"
#include "powercontrol.h"
#include "pulsecontrol.h"
#include "targettime.h"
#include "templatestate.h"

#include <QObject>
#include <QPointer>
#include <QVariantList>

/**
 * The live state: all that the views, and later the notification and the floating window, know about the running
 * training. Trainer, simulator and replay are all a bluetoothdevice and fill it through update().
 */
class LiveState : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool connected READ connected NOTIFY statusChanged)
    /** The training runs: connected and not paused. */
    Q_PROPERTY(bool running READ running NOTIFY statusChanged)
    /** Paused, or no device at all. False while the connection is broken: the training goes on. */
    Q_PROPERTY(bool paused READ paused NOTIFY statusChanged)
    Q_PROPERTY(bool simulated READ simulated NOTIFY statusChanged)
    /** The connected trainer, or the last one while the connection is broken. */
    Q_PROPERTY(QString trainerName READ trainerName NOTIFY statusChanged)
    /** Where the pulse comes from, see pulsesource.h. Empty without a pulse. */
    Q_PROPERTY(QString pulseSource READ pulseSource NOTIFY statusChanged)
    /** Seconds of the training without pauses, as in its file: 0 is the first movement. Changes about once a second, the
        series have new points then. */
    Q_PROPERTY(int seconds READ seconds NOTIFY secondsChanged)
    /** Heart rate zone 1 to 5, 0 without a pulse. */
    Q_PROPERTY(int zone READ zone NOTIFY zoneChanged)
    Q_PROPERTY(QString zoneName READ zoneName NOTIFY zoneChanged)
    /** Six numbers in bpm: the lower limits of the zones 1 to 5 and the maximum heart rate. */
    Q_PROPERTY(QVariantList zoneLimits READ zoneLimits NOTIFY zoneLimitsChanged)
    /** The plan with its sections, see PlanState. Always there, look at plan.active. */
    Q_PROPERTY(PlanState *plan READ plan CONSTANT)
    /** The chosen duration of a training without a plan. Always there, look at targetTime.minutes. */
    Q_PROPERTY(TargetTime *targetTime READ targetTime CONSTANT)
    /** The earlier training that runs along, see TemplateState. Always there, look at active. */
    Q_PROPERTY(TemplateState *templateTraining READ templateTraining CONSTANT)
    /** The last trainings behind the current one, see EarlierTrainings. Always there, call open() to have them read. */
    Q_PROPERTY(EarlierTrainings *earlier READ earlier CONSTANT)
    /** The control of the resistance by the pulse. Always there, look at pulseControl.offered. */
    Q_PROPERTY(PulseControl *pulseControl READ pulseControl CONSTANT)
    /** The same by the power. */
    Q_PROPERTY(PowerControl *powerControl READ powerControl CONSTANT)
    /** The colors of the power and the target among them. Always there, look at cycling.ftp. */
    Q_PROPERTY(Cycling *cycling READ cycling CONSTANT)
    /** The beat of the music. Always there, look at musicBeat.offered. */
    Q_PROPERTY(MusicBeat *musicBeat READ musicBeat CONSTANT)
    /** The level for the chosen color. Always there, look at levelSuggestion.state. */
    Q_PROPERTY(LevelSuggestion *levelSuggestion READ levelSuggestion CONSTANT)
    /** All metrics (LiveMetric) in the order of the list. */
    Q_PROPERTY(QList<QObject *> metrics READ metrics CONSTANT)

  public:
    /** A device with this property set to true is no real training: simulator or replay. */
    static constexpr const char *simulatedProperty = "mobeatzSimulated";

    explicit LiveState(QObject *parent = nullptr);

    bool connected() const { return m_connected; }
    bool running() const { return m_running; }
    /** No second of the training goes by: paused, or without a device at all. A lost connection is no pause. */
    bool paused() const { return m_paused; }
    bool simulated() const { return m_simulated; }
    QString trainerName() const { return m_trainerName; }
    QString pulseSource() const { return m_pulseSource; }
    int seconds() const { return m_seconds; }
    /** Somebody has moved since the clock of the trainer began. Until then seconds is 0. */
    bool begun() const { return m_begin >= 0; }
    /** The second of the training for one of the clock of the trainer. */
    int secondOf(int clock) const { return qMax(0, clock - qMax(0, m_begin)); }
    int zone() const { return m_zone; }
    QString zoneName() const { return HeartZones::name(m_zone); }
    QVariantList zoneLimits() const;
    /** Zone of a pulse of the course, 0 without one (NaN). */
    Q_INVOKABLE int zoneOf(double heart) const { return m_zones.zoneOf(heart); }
    Q_INVOKABLE QString nameOfZone(int zone) const { return HeartZones::name(zone); }
    /** Seconds of the training with a pulse in zone 1 to 5, without pauses. */
    Q_INVOKABLE int zoneSeconds(int zone) const { return zone >= 1 && zone <= 5 ? m_zoneSeconds[zone - 1] : 0; }
    QList<QObject *> metrics() const { return m_metrics; }
    PlanState *plan() { return &m_plan; }
    const PlanState &plan() const { return m_plan; }
    TargetTime *targetTime() { return &m_targetTime; }
    TemplateState *templateTraining() { return &m_template; }
    const TemplateState &templateTraining() const { return m_template; }
    EarlierTrainings *earlier() { return &m_earlier; }
    PulseControl *pulseControl() { return &m_pulseControl; }
    const PulseControl &pulseControl() const { return m_pulseControl; }
    PowerControl *powerControl() { return &m_powerControl; }
    Cycling *cycling() { return &m_cycling; }
    const Cycling &cycling() const { return m_cycling; }
    MusicBeat *musicBeat() { return &m_musicBeat; }
    const MusicBeat &musicBeat() const { return m_musicBeat; }
    LevelSuggestion *levelSuggestion() { return &m_levelSuggestion; }
    const LiveHistory &history() const { return m_history; }

    /** The metric with this id, null for an unknown one. */
    Q_INVOKABLE LiveMetric *metric(const QString &id) const;
    /** Course of power, heart, cadence or resistance, see LiveHistory::series(). */
    Q_INVOKABLE QVariantList series(const QString &metric, double from, double to, int maximumPoints) const;
    Q_INVOKABLE double highest(const QString &metric) const { return m_history.highest(metric); }
    /** The course is not one piece between these seconds: a pause or a gap in power or heart rate. */
    Q_INVOKABLE bool interrupted(double from, double to) const;

    /** Average efficiency in W per bpm since the start, NaN without values. */
    Q_INVOKABLE double averageEfficiency() const { return m_history.averageEfficiency(m_history.seconds()); }

    /** Reads the device, null without one. Called some times a second by MobeatzApp. belt: the one that is connected
     * besides the trainer, or null. */
    void update(bluetoothdevice *device, bluetoothdevice *belt = nullptr);
    /** The clock of the trainer was set back in the training: what came after this second of it was a pause. */
    void goBackTo(int clock);
    /** A stored training goes on (Fortsetzen), as Training::read() gives it, with its pauses. The device has its totals,
        see TrainingHandover::resume(). Plan and Zielzeit follow, each control is off. */
    void resume(const Training &training, bluetoothdevice *device);
    /** Began before this run of the app or before an end, the device has not seen all of it. */
    bool resumed() const { return m_resumed; }
    /** Forgets the training. A new one on the same device does that by itself. */
    void clear();

  signals:
    void statusChanged();
    void secondsChanged();
    void zoneChanged();
    void zoneLimitsChanged();

  private:
    void readClock(bluetoothdevice &device);

    HeartZones m_zones = HeartZones::current();
    LiveHistory m_history;
    QVector<int> m_pauses; // the last second before each
    PlanState m_plan;
    TargetTime m_targetTime{m_plan};
    TemplateState m_template;
    EarlierTrainings m_earlier{*this};
    PulseControl m_pulseControl;
    PowerControl m_powerControl;
    Cycling m_cycling;
    MusicBeat m_musicBeat;
    LevelSuggestion m_levelSuggestion;
    QList<QObject *> m_metrics;
    bool m_connected = false;
    bool m_running = false;
    bool m_paused = true;
    bool m_simulated = false;
    bool m_resumed = false;
    QString m_trainerName;
    QString m_pulseSource;
    int m_seconds = 0;
    QPointer<bluetoothdevice> m_device;
    int m_clock = -1; // of the device in s, -1 without one so far
    int m_begin = -1; // the clock at the first movement, -1 before it
    int m_zone = 0;
    int m_zoneSeconds[5] = {};
};

#endif // MOBEATZ_LIVESTATE_H
