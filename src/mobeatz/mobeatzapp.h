#ifndef MOBEATZ_MOBEATZAPP_H
#define MOBEATZ_MOBEATZAPP_H

#include "appfunctions.h"
#include "backgrounddisplay.h"
#include "evaluationstate.h"
#include "heartzoneeditor.h"
#include "livestate.h"
#include "settingsdirectory.h"
#include "trainingstore.h"

#include <QObject>
#include <QTimer>

class bluetooth;

/** What the pages of Mobeatz get from the app, in QML the context property "mobeatz". */
class MobeatzApp : public QObject {
    Q_OBJECT
    Q_PROPERTY(LiveState *live READ live CONSTANT)
    Q_PROPERTY(EvaluationState *evaluation READ evaluation CONSTANT)
    Q_PROPERTY(HeartZoneEditor *zones READ zones CONSTANT)
    /** Notification and floating window while another app is in front. */
    Q_PROPERTY(BackgroundDisplay *background READ background CONSTANT)
    Q_PROPERTY(AppFunctions *functions READ functions CONSTANT)
    Q_PROPERTY(SettingsDirectory *settings READ settings CONSTANT)
    /** Null in tests without stored trainings. */
    Q_PROPERTY(TrainingStore *trainings READ trainings CONSTANT)
    /** Animations are switched off in the settings of the phone. */
    Q_PROPERTY(bool reducedMotion READ reducedMotion NOTIFY reducedMotionChanged)

  public:
    explicit MobeatzApp(bluetooth *manager, QObject *parent = nullptr);

    LiveState *live() { return &m_live; }
    EvaluationState *evaluation() { return &m_evaluation; }
    HeartZoneEditor *zones() { return &m_zones; }
    BackgroundDisplay *background() { return &m_background; }
    AppFunctions *functions() { return &m_functions; }
    SettingsDirectory *settings() { return &m_settings; }
    TrainingStore *trainings() { return m_trainings; }
    /** Before the pages are loaded. */
    void setTrainings(TrainingStore *trainings);
    bool reducedMotion() const { return m_reducedMotion; }

    /** Replaces the trainer by the simulated one. Lasts until stopSimulation() or the end of the app. */
    Q_INVOKABLE void startSimulation();
    Q_INVOKABLE void stopSimulation();

  signals:
    void reducedMotionChanged();

  private:
    void readReducedMotion();
    void keepScreenOn();

    bluetooth *m_manager;
    LiveState m_live;
    EvaluationState m_evaluation;
    HeartZoneEditor m_zones;
    BackgroundDisplay m_background;
    AppFunctions m_functions;
    SettingsDirectory m_settings;
    TrainingStore *m_trainings = nullptr;
    QTimer m_timer;
    bool m_reducedMotion = false;
};

#endif // MOBEATZ_MOBEATZAPP_H
