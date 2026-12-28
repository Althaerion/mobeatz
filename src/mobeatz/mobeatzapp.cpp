#include "mobeatzapp.h"
#include "jniexception.h"
#include "pulsesource.h"
#include "resumestate.h"
#include "traininghandover.h"

#include "devices/bluetooth.h"
#include "homeform.h"
#include "qfit.h"
#include "qzsettings.h"

#include <QDateTime>
#include <QGuiApplication>
#include <QQmlEngine>
#include <QSettings>
#ifdef Q_OS_ANDROID
#include <QtAndroid>
#endif

namespace {
// Set while the simulator was switched on here and not in the settings of QZ
const QString simulating = QStringLiteral("mobeatz/simulating");
} // namespace

MobeatzApp::MobeatzApp(bluetooth *manager, QObject *parent)
    : QObject(parent), m_manager(manager), m_devices(manager) {
    QQmlEngine::setObjectOwnership(&m_live, QQmlEngine::CppOwnership);
    QQmlEngine::setObjectOwnership(&m_devices, QQmlEngine::CppOwnership);
    QQmlEngine::setObjectOwnership(&m_evaluation, QQmlEngine::CppOwnership);
    QQmlEngine::setObjectOwnership(&m_zones, QQmlEngine::CppOwnership);
    QQmlEngine::setObjectOwnership(&m_body, QQmlEngine::CppOwnership);
    QQmlEngine::setObjectOwnership(&m_ftpSuggestion, QQmlEngine::CppOwnership);
    QQmlEngine::setObjectOwnership(&m_ftpTransfer, QQmlEngine::CppOwnership);
    QQmlEngine::setObjectOwnership(&m_bodySync, QQmlEngine::CppOwnership);
    QQmlEngine::setObjectOwnership(&m_background, QQmlEngine::CppOwnership);
    QQmlEngine::setObjectOwnership(&m_announcements, QQmlEngine::CppOwnership);
    QQmlEngine::setObjectOwnership(&m_functions, QQmlEngine::CppOwnership);
    QQmlEngine::setObjectOwnership(&m_settings, QQmlEngine::CppOwnership);
    QQmlEngine::setObjectOwnership(&m_plans, QQmlEngine::CppOwnership);
    QQmlEngine::setObjectOwnership(&m_replay, QQmlEngine::CppOwnership);
    QQmlEngine::setObjectOwnership(&m_standardTests, QQmlEngine::CppOwnership);
    QQmlEngine::setObjectOwnership(&m_recovery, QQmlEngine::CppOwnership);
    QQmlEngine::setObjectOwnership(&m_resume, QQmlEngine::CppOwnership);
    QQmlEngine::setObjectOwnership(&m_resistanceBar, QQmlEngine::CppOwnership);
    QQmlEngine::setObjectOwnership(&m_pulseForecast, QQmlEngine::CppOwnership);

    m_live.plan()->connectTo(resistance(), [](const QList<trainrow> &rows, const QString &name) {
        homeform *home = homeform::singleton();
        return home ? home->setTrainingProgram(rows, name) : nullptr;
    });
    m_live.pulseControl()->connectTo(resistance(), m_live.powerControl());
    connect(m_live.pulseControl(), &PulseControl::noted, this, [this](const PulseEvent &event) {
        if (m_manager->device())
            m_manager->device()->rawRecorder.pulseControl(event.toString().toUtf8());
    });
    m_live.powerControl()->connectTo(resistance());
    connect(m_live.powerControl(), &PowerControl::noted, this, [this](const QString &event) {
        if (m_manager->device())
            m_manager->device()->rawRecorder.pulseControl("power " + event.toUtf8());
    });
    connect(&m_ftpTransfer, &FtpTransfer::connectionWanted, this, [this] {
        if (auto *bike = qobject_cast<SimulatedBike *>(m_manager->device()))
            bike->connectAgain();
        else
            m_devices.reconnect();
    });
    connect(&m_levelGuide, &LevelGuide::due, &m_announcements, &Announcements::sayLevel);
    connect(&m_announcements, &Announcements::otherSaid, &m_levelGuide, &LevelGuide::otherSpeaks);
    // For the next look at a recording: what she was told and when she did it
    connect(resistance(), &ResistanceControl::wantedChanged, this, [this](int level, int wanted) {
        if (m_manager->device())
            m_manager->device()->rawRecorder.pulseControl(QStringLiteral("guide %1 %2").arg(level).arg(wanted).toUtf8());
    });
    m_clock.start();

    // The app was closed during a simulation: the next start searches for a real trainer
    QSettings settings;
    if (settings.value(simulating).toBool()) {
        settings.remove(simulating);
        settings.setValue(QZSettings::fakedevice_elliptical, false);
    }

    // More than once a second: no second is lost by jitter, and a pause or a break shows at once
    connect(&m_timer, &QTimer::timeout, this, [this] {
        bluetoothdevice *device = m_manager->device();
        const qint64 now = skip(0);
        resistance()->update(device, now);
        followProgram();
        m_resume.update(device);
        m_gap.update(device);
        m_live.update(device, m_manager->heartRateDevice());
        m_live.powerControl()->update(m_live, device, now);
        m_live.pulseControl()->update(m_live, device, now);
        m_resistanceBar.update(device);
        m_pulseForecast.update(m_live, *m_live.pulseControl(), *m_live.powerControl(), *resistance(), now);
        m_levelGuide.update(*resistance(), now, m_live.pulseControl()->urgent(), m_live.powerControl()->pace());
        m_ftpTransfer.update(device, now);
        const Qt::ApplicationState state = qGuiApp->applicationState(); // inactive is still visible
        m_live.musicBeat()->update(m_live, device, state == Qt::ApplicationActive || state == Qt::ApplicationInactive);
        m_live.levelSuggestion()->update(m_live, device, now);
        m_announcements.update();
        m_standardTests.update(m_live, device, now);
        m_recovery.update(device, antHeartRate(), m_live.paused(), PulseRecovery::clock());
        if (m_trainings)
            m_trainings->track(m_live, device ? device->rawRecorder.file() : QString(),
                               device ? device->evaluation.changes() : QVector<Evaluation::Change>(),
                               m_standardTests.run().level > 0 ? m_standardTests.run().toString()
                                                               : m_live.plan()->trainingId(),
                               QDateTime::currentMSecsSinceEpoch(), m_resume.state(device));
        readStorage();
        readSimulatedLevel();
        m_evaluation.update(device);
        m_background.update(m_live, QDateTime::currentMSecsSinceEpoch());
        HeartZones::current().applyToQz(); // the settings of QZ may change them
        m_body.update();
        m_functions.enforce();
    });
    connect(&m_gap, &ConnectionGap::becamePause, this, [this](int clock) {
        if (homeform *home = homeform::singleton())
            home->pauseSince(clock);
        m_live.goBackTo(clock);
        if (m_trainings)
            m_trainings->goBackTo(m_live.seconds());
    });
    connect(m_manager, &bluetooth::bluetoothDeviceConnected, &m_gap, [this](bluetoothdevice *device) {
        connect(device, &bluetoothdevice::pausedAtTrainer, &m_gap, &ConnectionGap::setPausedAtTrainer, Qt::UniqueConnection);
    });
    connect(&m_gap, &ConnectionGap::movingAgain, this, [] {
        if (homeform *home = homeform::singleton())
            home->continueAfterGap();
    });
    connect(&m_functions, &AppFunctions::changed, this, [this] {
        for (QObject *metric : m_live.metrics())
            emit static_cast<LiveMetric *>(metric)->changed(); // offered
        if (!AppFunctions::isOn(QStringLiteral("history")))
            m_live.templateTraining()->clear();
        m_live.earlier()->update();
        m_pulseLearner.update();
    });
    HeartZones::current().applyToQz();
    m_body.update();
    m_functions.enforce(); // before homeform starts the services
    m_timer.start(200);

    connect(&m_devicesTimer, &QTimer::timeout, this, [this] {
        m_devices.update(m_manager->device(), QDateTime::currentMSecsSinceEpoch());
    });
    m_devicesTimer.start(1000);
    connect(&m_devices, &DeviceSelection::trainerWanted, this, [this] {
        if (QSettings().value(simulating).toBool())
            stopSimulation();
    });

    connect(&m_live, &LiveState::statusChanged, this, &MobeatzApp::keepScreenOn);
    connect(&m_recovery, &PulseRecovery::changed, this, &MobeatzApp::keepScreenOn);

    readReducedMotion();
    connect(qGuiApp, &QGuiApplication::applicationStateChanged, this, [this](Qt::ApplicationState state) {
        if (state == Qt::ApplicationActive)
            readReducedMotion();
        // Inactive is still visible, e.g. below the notifications
        if (state != Qt::ApplicationInactive)
            m_background.setAppActive(state == Qt::ApplicationActive);
        if (state == Qt::ApplicationActive && m_away)
            emit returned();
        if (state != Qt::ApplicationInactive)
            m_away = state != Qt::ApplicationActive;
    });
}

void MobeatzApp::setTrainings(TrainingStore *trainings) {
    m_trainings = trainings;
    m_live.earlier()->setStore(trainings);
    m_ftpSuggestion.setStore(trainings);
    m_backup = new Backup(trainings, &m_plans, this);
    QQmlEngine::setObjectOwnership(m_backup, QQmlEngine::CppOwnership);
    QQmlEngine::setObjectOwnership(trainings, QQmlEngine::CppOwnership);
    connect(trainings, &TrainingStore::finished, this, [this](const QString &id) {
        const QString plan = m_live.plan()->trainingId();
        if (!plan.isEmpty())
            m_trainings->set(id, {{QStringLiteral("plan"), plan}});
        // For one training: the next one has none until it is chosen again
        if (m_live.templateTraining()->used()) {
            const QString templateId = m_live.templateTraining()->id();
            m_replay.finish(); // its plan ends with the training, homeform is just stopping it
            m_live.templateTraining()->clear();
            m_trainings->set(id, {{QStringLiteral("template"), templateId}});
        }
        m_live.targetTime()->trainingFinished();
        m_gap.trainingFinished();
        m_live.cycling()->trainingFinished();
        m_live.musicBeat()->trainingFinished();
    });
    m_recovery.setStore(trainings);
    m_pulseLearner.setStore(trainings);
    connect(trainings, &TrainingStore::extended, m_live.targetTime(), &TargetTime::trainingFinished);
    connect(trainings, &TrainingStore::extended, m_live.cycling(), &Cycling::trainingFinished);
    connect(trainings, &TrainingStore::extended, m_live.musicBeat(), &MusicBeat::trainingFinished);
    connect(trainings, &TrainingStore::extended, &m_gap, &ConnectionGap::trainingFinished);
    m_standardTests.setStore(trainings); // after the plan was noted, it adds to that
    connect(trainings, &TrainingStore::changed, this, [this] {
        TemplateState *current = m_live.templateTraining();
        if (!current->active())
            return;
        // Only what matters here is worth reading the file again: deleted, excluded, corrected or renamed
        const TrainingInfo info = m_trainings->info(current->id()), &before = current->info();
        if (info.id == before.id && info.excluded == before.excluded && info.name == before.name &&
            info.powerFactor == before.powerFactor && info.cadenceFactor == before.cadenceFactor)
            return;
        if (!chooseTemplate(before.id))
            current->clear();
    });
}

bool MobeatzApp::chooseTemplate(const QString &id) {
    if (id.isEmpty()) {
        m_live.templateTraining()->clear();
        return true;
    }
    return m_trainings && !m_trainings->info(id).excluded && m_live.templateTraining()->load(m_trainings->load(id));
}

bool MobeatzApp::resumeTraining(const QString &id) {
    bluetoothdevice *device = m_manager->device();
    homeform *home = homeform::singleton();
    if (!device || !home || !m_trainings)
        return false;
    const TrainingInfo info = m_trainings->info(id);
    const QString file = m_trainings->pathOf(id);
    const QList<SessionLine> lines = Training::lines(file);
    Training training = Training::read(file); // without corrections, they stay with the stored one
    // homeform writes the whole training again. Its file has to replace this one
    if (info.id.isEmpty() || training.info.id != id || lines.size() != info.seconds ||
        training.info.seconds != info.seconds || !qfit::isMoving(device->deviceType(), lines.constFirst()))
        return false;
    training.info.pauses = info.pauses;
    const ResumeState state = ResumeState::fromString(info.resume);

    home->resumeTraining(lines);
    TrainingHandover::resume(*device, lines, info.modes);
    m_live.resume(training, device);
    m_trainings->resume(id);
    resistance()->allow(ResistanceControl::Nobody);
    if (AppFunctions::isOn(QStringLiteral("targets")))
        m_live.plan()->resume(state.plan, m_live.seconds());
    if (AppFunctions::isOn(QStringLiteral("history")) && !info.templateId.isEmpty())
        chooseTemplate(info.templateId);
    m_replay.resume();
    m_live.targetTime()->resume(state.targetMinutes, m_live.seconds());
    m_standardTests.resume(info.plan, m_live);
    if (m_live.simulated())
        home->continueAfterGap(); // it stands still as long as the training is paused
    else
        m_gap.waitForMovement(device);
    return true;
}

void MobeatzApp::setHealth(HealthConnect *health) {
    m_health = health;
    QQmlEngine::setObjectOwnership(health, QQmlEngine::CppOwnership);
    connect(&m_functions, &AppFunctions::changed, health, &HealthConnect::refresh);
    m_bodySync.setHealth(health);
}

// Simulated and real seconds never belong to one training
void MobeatzApp::endTraining() {
    if (homeform *home = homeform::singleton())
        home->endTrainingBeforeSwitch();
    m_recovery.cancel(); // trainer and belt are let go now
}

void MobeatzApp::startSimulation(bool bike) {
    endTraining();
    m_devices.releaseTrainer(); // else it would be connected besides the simulator
    QSettings settings;
    settings.setValue(simulating, true);
    settings.setValue(QZSettings::fakedevice_elliptical, true);
    settings.setValue(SimulatedBike::key, bike);
    m_manager->restart();
    m_live.clear();
    // QZ creates its simulated devices for any found device, an empty one is enough
    m_manager->deviceDiscovered(QBluetoothDeviceInfo());
}

void MobeatzApp::turnSimulatedLevel(int change) {
    if (auto *bike = qobject_cast<SimulatedBike *>(m_manager->device()))
        bike->pressResistance(bike->pressedResistance() + change);
    readSimulatedLevel();
}

void MobeatzApp::readSimulatedLevel() {
    const auto *bike = qobject_cast<SimulatedBike *>(m_manager->device());
    const int level = bike ? qRound(bike->pressedResistance()) : -1;
    if (level == m_simulatedLevel)
        return;
    m_simulatedLevel = level;
    emit simulatedLevelChanged();
}

void MobeatzApp::stopSimulation() {
    endTraining();
    QSettings settings;
    settings.remove(simulating);
    settings.setValue(QZSettings::fakedevice_elliptical, false);
    m_manager->restart();
    m_live.clear();
}

bool MobeatzApp::loadPlan(const QString &id) { return loadPlan(m_plans.plan(id)); }

bool MobeatzApp::loadPlan(const TrainingPlan &plan) {
    const bool loaded = m_live.plan()->load(plan);
    followProgram();
    return loaded;
}

// The permission to set the resistance belongs to one program. Without it or with another one it has to be given again
void MobeatzApp::followProgram() {
    if (m_live.plan()->active() && !AppFunctions::isOn(QStringLiteral("targets")))
        m_live.plan()->abort();
    homeform *home = homeform::singleton();
    trainprogram *program = home ? home->trainingProgram() : nullptr;
    const bool loaded = program && !program->rows.isEmpty();
    if (!loaded || program != m_program)
        resistance()->release(ResistanceControl::Plan);
    m_program = program;
    if (loaded != m_programLoaded) {
        m_programLoaded = loaded;
        emit programLoadedChanged();
    }
}

void MobeatzApp::readStorage() {
    if (m_storageFull == RawRecorder::failing())
        return;
    m_storageFull = !m_storageFull;
    emit storageFullChanged();
}

void MobeatzApp::readReducedMotion() {
#ifdef Q_OS_ANDROID
    // "Remove animations" in the accessibility settings of Android sets this scale to 0
    const QAndroidJniObject resolver =
        QtAndroid::androidContext().callObjectMethod("getContentResolver", "()Landroid/content/ContentResolver;");
    const QAndroidJniObject name = QAndroidJniObject::fromString(QStringLiteral("animator_duration_scale"));
    const float scale = QAndroidJniObject::callStaticMethod<jfloat>(
        "android/provider/Settings$Global", "getFloat", "(Landroid/content/ContentResolver;Ljava/lang/String;F)F",
        resolver.object(), name.object<jstring>(), 1.0f);
    clearException();
    if (m_reducedMotion != (scale == 0)) {
        m_reducedMotion = scale == 0;
        emit reducedMotionChanged();
    }
#endif
}

// QZ keeps the screen on all the time, unless that is switched off (android_wakelock). Mobeatz then still does it
// during a training, also without a connection, and while the countdown of the Pulserholung runs.
void MobeatzApp::keepScreenOn() {
#ifdef Q_OS_ANDROID
    if (QSettings().value(QZSettings::android_wakelock, QZSettings::default_android_wakelock).toBool())
        return;
    const bool on = m_live.running() || (!m_live.paused() && m_live.seconds() > 0) || m_recovery.state() == QStringLiteral("measuring");
    QtAndroid::runOnAndroidThread([on] {
        const QAndroidJniObject window =
            QtAndroid::androidActivity().callObjectMethod("getWindow", "()Landroid/view/Window;");
        constexpr jint flagKeepScreenOn = 128;
        if (window.isValid())
            window.callMethod<void>(on ? "addFlags" : "clearFlags", "(I)V", flagKeepScreenOn);
        clearException();
    });
#endif
}
