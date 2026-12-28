#ifndef MOBEATZ_MOBEATZAPP_H
#define MOBEATZ_MOBEATZAPP_H

#include "announcements.h"
#include "appfunctions.h"
#include "backgrounddisplay.h"
#include "backup.h"
#include "bodydata.h"
#include "bodysync.h"
#include "connectiongap.h"
#include "deviceselection.h"
#include "evaluationstate.h"
#include "ftpsuggestion.h"
#include "ftptransfer.h"
#include "healthconnect.h"
#include "heartzoneeditor.h"
#include "levelguide.h"
#include "livestate.h"
#include "planstore.h"
#include "pulseforecast.h"
#include "pulselearner.h"
#include "pulserecovery.h"
#include "replay.h"
#include "resistancebar.h"
#include "resistancecontrol.h"
#include "settingsdirectory.h"
#include "standardtests.h"
#include "trainingresume.h"
#include "trainingstore.h"

#include <QElapsedTimer>
#include <QObject>
#include <QTimer>

class bluetooth;

/** What the pages of Mobeatz get from the app, in QML the context property "mobeatz". */
class MobeatzApp : public QObject {
    Q_OBJECT
    Q_PROPERTY(LiveState *live READ live CONSTANT)
    Q_PROPERTY(DeviceSelection *devices READ devices CONSTANT)
    Q_PROPERTY(EvaluationState *evaluation READ evaluation CONSTANT)
    Q_PROPERTY(HeartZoneEditor *zones READ zones CONSTANT)
    /** Weight, height and sex. */
    Q_PROPERTY(BodyData *body READ body CONSTANT)
    /** A higher FTP after a good ride. */
    Q_PROPERTY(FtpSuggestion *ftpSuggestion READ ftpSuggestion CONSTANT)
    /** The way of the FTP to a bike of ICG. */
    Q_PROPERTY(FtpTransfer *ftpTransfer READ ftpTransfer CONSTANT)
    /** Keeps weight and height the same in Health Connect. */
    Q_PROPERTY(BodySync *bodySync READ bodySync CONSTANT)
    /** Notification and floating window while another app is in front. */
    Q_PROPERTY(BackgroundDisplay *background READ background CONSTANT)
    Q_PROPERTY(Announcements *announcements READ announcements CONSTANT)
    Q_PROPERTY(PlanStore *plans READ plans CONSTANT)
    Q_PROPERTY(Replay *replay READ replay CONSTANT)
    Q_PROPERTY(ResistanceControl *resistance READ resistance CONSTANT)
    /** The Widerstandsleiste beside the views. */
    Q_PROPERTY(ResistanceBar *resistanceBar READ resistanceBar CONSTANT)
    /** Where the pulse goes, while it is held. */
    Q_PROPERTY(PulseForecast *pulseForecast READ pulseForecast CONSTANT)
    Q_PROPERTY(StandardTests *standardTests READ standardTests CONSTANT)
    /** A program runs or waits for the start: a plan of Mobeatz or a program opened in QZ. */
    Q_PROPERTY(bool programLoaded READ programLoaded NOTIFY programLoadedChanged)
    Q_PROPERTY(AppFunctions *functions READ functions CONSTANT)
    Q_PROPERTY(SettingsDirectory *settings READ settings CONSTANT)
    /** The measurement after a training. */
    Q_PROPERTY(PulseRecovery *recovery READ recovery CONSTANT)
    /** Null in tests without stored trainings. */
    Q_PROPERTY(TrainingStore *trainings READ trainings CONSTANT)
    /** Fortsetzen: the question whether the last training goes on. */
    Q_PROPERTY(TrainingResume *resume READ resume CONSTANT)
    /** The Datensicherung. Null without stored trainings. */
    Q_PROPERTY(Backup *backup READ backup CONSTANT)
    /** Null in tests without it. */
    Q_PROPERTY(HealthConnect *health READ health CONSTANT)
    /** The raw recording of the training cannot be written: the storage is full. */
    Q_PROPERTY(bool storageFull READ storageFull NOTIFY storageFullChanged)
    /** The level at the knob of the simulated bike, -1 without one. */
    Q_PROPERTY(int simulatedLevel READ simulatedLevel NOTIFY simulatedLevelChanged)
    /** Animations are switched off in the settings of the phone. */
    Q_PROPERTY(bool reducedMotion READ reducedMotion NOTIFY reducedMotionChanged)

  public:
    explicit MobeatzApp(bluetooth *manager, QObject *parent = nullptr);

    LiveState *live() { return &m_live; }
    DeviceSelection *devices() { return &m_devices; }
    EvaluationState *evaluation() { return &m_evaluation; }
    HeartZoneEditor *zones() { return &m_zones; }
    BodyData *body() { return &m_body; }
    FtpSuggestion *ftpSuggestion() { return &m_ftpSuggestion; }
    FtpTransfer *ftpTransfer() { return &m_ftpTransfer; }
    BodySync *bodySync() { return &m_bodySync; }
    BackgroundDisplay *background() { return &m_background; }
    Announcements *announcements() { return &m_announcements; }
    PlanStore *plans() { return &m_plans; }
    Replay *replay() { return &m_replay; }
    ResistanceControl *resistance() { return ResistanceControl::instance(); }
    ResistanceBar *resistanceBar() { return &m_resistanceBar; }
    PulseForecast *pulseForecast() { return &m_pulseForecast; }
    StandardTests *standardTests() { return &m_standardTests; }
    PulseRecovery *recovery() { return &m_recovery; }
    bool programLoaded() const { return m_programLoaded; }
    AppFunctions *functions() { return &m_functions; }
    SettingsDirectory *settings() { return &m_settings; }
    TrainingStore *trainings() { return m_trainings; }
    TrainingResume *resume() { return &m_resume; }
    /** Before the pages are loaded. */
    void setTrainings(TrainingStore *trainings);
    Backup *backup() { return m_backup; }
    HealthConnect *health() { return m_health; }
    /** Before the pages are loaded. */
    void setHealth(HealthConnect *health);
    bool reducedMotion() const { return m_reducedMotion; }
    bool storageFull() const { return m_storageFull; }
    /** For the tests: so many ms pass without waiting. The clock of all controls after that. */
    qint64 skip(qint64 time) { return m_clock.elapsed() + (m_skipped += time); }

    /** Replaces the trainer by the simulated one, an elliptical or a spinning bike. Lasts until stopSimulation() or the
        end of the app. */
    Q_INVOKABLE void startSimulation(bool bike = false);
    Q_INVOKABLE void stopSimulation();
    int simulatedLevel() const { return m_simulatedLevel; }
    /** Turns the knob of the simulated bike, as the person does on a real one. */
    Q_INVOKABLE void turnSimulatedLevel(int change);
    /** The plan with this id for the next training, or for the rest of the current one. */
    Q_INVOKABLE bool loadPlan(const QString &id);
    bool loadPlan(const TrainingPlan &plan);
    /** The stored training with this id runs along with the next or current training, none with an empty id. False if
        it has no values or is excluded from comparisons, then the one before stays. */
    Q_INVOKABLE bool chooseTemplate(const QString &id);
    /** The stored training with this id goes on with the connected trainer, paused until somebody moves. Each control of
        the resistance is off. What has been trained since then is dropped, that was the time until the answer. False if
        its file cannot give it back, then nothing has changed. */
    bool resumeTraining(const QString &id);

  signals:
    /** The app was in the background and is in front again. */
    void returned();
    void reducedMotionChanged();
    void storageFullChanged();
    void simulatedLevelChanged();
    void programLoadedChanged();

  private:
    void readReducedMotion();
    void readStorage();
    void readSimulatedLevel();
    void followProgram();
    void endTraining();
    void keepScreenOn();

    bluetooth *m_manager;
    LiveState m_live;
    ResistanceBar m_resistanceBar{ResistanceControl::instance(), {m_live.powerControl(), m_live.pulseControl()}};
    PulseForecast m_pulseForecast;
    ConnectionGap m_gap{this};
    DeviceSelection m_devices;
    EvaluationState m_evaluation;
    HeartZoneEditor m_zones;
    BodyData m_body;
    FtpSuggestion m_ftpSuggestion{&m_body};
    FtpTransfer m_ftpTransfer;
    BodySync m_bodySync{&m_body};
    BackgroundDisplay m_background;
    Announcements m_announcements{m_live};
    LevelGuide m_levelGuide;
    PlanStore m_plans;
    Replay m_replay{this};
    StandardTests m_standardTests;
    PulseRecovery m_recovery;
    PulseLearner m_pulseLearner{*m_live.pulseControl()};
    TrainingResume m_resume{this};
    QPointer<trainprogram> m_program;
    bool m_programLoaded = false;
    AppFunctions m_functions;
    SettingsDirectory m_settings;
    QPointer<TrainingStore> m_trainings;
    Backup *m_backup = nullptr;
    HealthConnect *m_health = nullptr;
    QTimer m_timer;
    QTimer m_devicesTimer;
    QElapsedTimer m_clock;
    qint64 m_skipped = 0; // ms
    bool m_reducedMotion = false;
    bool m_away = false;
    bool m_storageFull = false;
    int m_simulatedLevel = -1;
};

#endif // MOBEATZ_MOBEATZAPP_H
