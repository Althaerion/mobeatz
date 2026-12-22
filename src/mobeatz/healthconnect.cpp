#include "healthconnect.h"

#include "appfunctions.h"
#include "trainingstore.h"

#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSettings>
#include <cmath>
#ifdef Q_OS_ANDROID
#include <QAndroidJniEnvironment>
#include <QMutex>
#include <QtAndroid>
#endif

namespace {

// Stored in TrainingInfo::transferState, never change them
const QString waiting = QStringLiteral("waiting");
const QString failed = QStringLiteral("failed");
const QString ready = QStringLiteral("ready");
const QString missingPermissions = QStringLiteral("missing");
// The app has asked for the permissions once by itself
const QString asked = QStringLiteral("mobeatz/health_connect_asked");

bool isOn() { return AppFunctions::isOn(QStringLiteral("healthConnect")); }

QJsonArray json(const QVector<double> &course) {
    QJsonArray values;
    for (const double value : course)
        values.append(std::isnan(value) ? QJsonValue() : QJsonValue(value));
    return values;
}

#ifdef Q_OS_ANDROID
constexpr const char *javaClass = "org/cagnulen/qdomyoszwift/MobeatzHealth";
QMutex instanceMutex;
HealthConnect *instance = nullptr;

void clearException() {
    QAndroidJniEnvironment environment;
    if (environment->ExceptionCheck())
        environment->ExceptionClear();
}
#endif

} // namespace

HealthConnect::HealthConnect(TrainingStore *trainings, QObject *parent) : QObject(parent), m_trainings(trainings) {
    const auto sendIfOn = [this](const QString &id) {
        if (isOn())
            send(id);
    };
    connect(trainings, &TrainingStore::finished, this, sendIfOn);
    connect(trainings, &TrainingStore::extended, this, sendIfOn);
    connect(trainings, &TrainingStore::changed, this, &HealthConnect::openCountChanged);
    // The person may come back from the settings
    connect(qGuiApp, &QGuiApplication::applicationStateChanged, this, [this](Qt::ApplicationState state) {
        if (state == Qt::ApplicationActive)
            refresh();
    });
#ifdef Q_OS_ANDROID
    QMutexLocker locker(&instanceMutex);
    instance = this;
#endif
}

HealthConnect::~HealthConnect() {
#ifdef Q_OS_ANDROID
    QMutexLocker locker(&instanceMutex);
    instance = nullptr;
#endif
}

void HealthConnect::start() {
    refresh();
    if (!isOn())
        return;
    for (const TrainingInfo &info : m_trainings->all())
        if (info.transferState == waiting)
            send(info.id);
}

void HealthConnect::refresh() { askAndroid("refresh"); }
void HealthConnect::requestPermissions() { askAndroid("requestByPerson"); }
void HealthConnect::openSettings() { askAndroid("openSettings"); }

bool HealthConnect::send(const QString &id) {
    const Training training = m_trainings->load(id);
    if (training.info.id.isEmpty() || training.info.simulated)
        return false;
    if (!training.isValid()) {
        onResult(id, failed, QStringLiteral("Die Trainingsdatei fehlt oder ist beschädigt."));
        return false;
    }
    onResult(id, waiting, QStringLiteral(""));
    transfer(id, toJson(training));
    return true;
}

QStringList HealthConnect::openTrainings() const {
    QStringList open;
    for (const TrainingInfo &info : m_trainings->all())
        if (!info.simulated && (info.transferState == waiting || info.transferState == failed))
            open.append(info.id);
    return open;
}

int HealthConnect::openCount() const { return openTrainings().size(); }

void HealthConnect::sendOpen() {
    for (const QString &id : openTrainings())
        send(id);
}

void HealthConnect::onStatus(const QString &status, const QStringList &missing) {
    const bool granted = m_status == missingPermissions && status == ready;
    if (status != m_status || missing != m_missing) {
        m_status = status;
        m_missing = missing;
        emit statusChanged();
    }
    if (!isOn())
        return;
    if (granted)
        sendOpen();
    QSettings settings;
    // Not over the wizard, there the function can still be switched off
    if (status == missingPermissions && !AppFunctions().firstStart() && !settings.value(asked).toBool()) {
        settings.setValue(asked, true);
        askAndroid("requestAtStart");
    }
}

void HealthConnect::onResult(const QString &id, const QString &state, const QString &message) {
    // Never null, the columns are NOT NULL
    m_trainings->set(id, {{QStringLiteral("transfer_state"), state},
                          {QStringLiteral("transfer_error"), QStringLiteral("") + message}});
}

// Read by HealthTransfer.kt. One value per second, null is missing
QByteArray HealthConnect::toJson(const Training &training) {
    const QJsonObject object{{QStringLiteral("id"), training.info.id},
                             {QStringLiteral("title"), training.info.name},
                             {QStringLiteral("device"), training.info.device},
                             {QStringLiteral("simulated"), training.info.simulated},
                             {QStringLiteral("start"), training.info.start.toSecsSinceEpoch()},
                             {QStringLiteral("power"), json(training.power)},
                             {QStringLiteral("heart"), json(training.heart)},
                             {QStringLiteral("cadence"), json(training.cadence)},
                             {QStringLiteral("distance"), training.distance},
                             {QStringLiteral("calories"), training.calories}};
    return QJsonDocument(object).toJson(QJsonDocument::Compact);
}

void HealthConnect::transfer(const QString &id, const QByteArray &training) {
#ifdef Q_OS_ANDROID
    const QAndroidJniObject javaId = QAndroidJniObject::fromString(id);
    const QAndroidJniObject javaTraining = QAndroidJniObject::fromString(QString::fromUtf8(training));
    QAndroidJniObject::callStaticMethod<void>(
        javaClass, "send", "(Landroid/content/Context;Ljava/lang/String;Ljava/lang/String;)V",
        QtAndroid::androidContext().object(), javaId.object<jstring>(), javaTraining.object<jstring>());
    clearException();
#else
    Q_UNUSED(id)
    Q_UNUSED(training)
#endif
}

void HealthConnect::askAndroid(const char *method) {
#ifdef Q_OS_ANDROID
    const QByteArray name(method);
    const QAndroidJniObject activity = QtAndroid::androidActivity();
    if (!activity.isValid())
        return;
    if (name == "refresh")
        QAndroidJniObject::callStaticMethod<void>(javaClass, "refresh", "(Landroid/content/Context;)V", activity.object());
    else if (name == "openSettings")
        QAndroidJniObject::callStaticMethod<void>(javaClass, "openSettings", "(Landroid/app/Activity;)V", activity.object());
    else
        QAndroidJniObject::callStaticMethod<void>(javaClass, "requestPermissions", "(Landroid/app/Activity;Z)V",
                                                  activity.object(), jboolean(name == "requestByPerson"));
    clearException();
#else
    Q_UNUSED(method)
#endif
}

#ifdef Q_OS_ANDROID
// From a thread of Kotlin. Queued: the store lives in the thread of Qt
extern "C" JNIEXPORT void JNICALL Java_org_cagnulen_qdomyoszwift_MobeatzHealth_nativeStatus(JNIEnv *, jclass, jstring status,
                                                                                            jstring missing) {
    QMutexLocker locker(&instanceMutex);
    if (instance)
        QMetaObject::invokeMethod(
            instance, "onStatus", Qt::QueuedConnection, Q_ARG(QString, QAndroidJniObject(status).toString()),
            Q_ARG(QStringList, QAndroidJniObject(missing).toString().split(QLatin1Char(','), Qt::SkipEmptyParts)));
}

extern "C" JNIEXPORT void JNICALL Java_org_cagnulen_qdomyoszwift_MobeatzHealth_nativeResult(JNIEnv *, jclass, jstring id,
                                                                                            jstring state, jstring message) {
    QMutexLocker locker(&instanceMutex);
    if (instance)
        QMetaObject::invokeMethod(instance, "onResult", Qt::QueuedConnection,
                                  Q_ARG(QString, QAndroidJniObject(id).toString()),
                                  Q_ARG(QString, QAndroidJniObject(state).toString()),
                                  Q_ARG(QString, QAndroidJniObject(message).toString()));
}
#endif
