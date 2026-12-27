#include "healthconnect.h"
#include "jniexception.h"

#include "appfunctions.h"
#include "metric.h"
#include "qzsettings.h"
#include "trainingstore.h"

#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSettings>
#include <QTimer>
#include <cmath>
#ifdef Q_OS_ANDROID
#include <QMutex>
#include <QtAndroid>
#endif

namespace {

// Stored in TrainingInfo::transferState, never change them
const QString waiting = QStringLiteral("waiting");
const QString failed = QStringLiteral("failed");
const QString sent = QStringLiteral("sent");
const QString ready = QStringLiteral("ready");
const QString missingPermissions = QStringLiteral("missing");
// Part of the message of HealthTransfer.kt for a kind of data that did not go over
const QString withoutPermission = QStringLiteral(" (keine Berechtigung)");
// The kinds without permission when Android was asked last, with commas. It can change while the app is closed
const QString lastMissing = QStringLiteral("mobeatz/health_connect_missing");
// The app has asked for the permissions once by itself
const QString asked = QStringLiteral("mobeatz/health_connect_asked");
// The same for weight and height, which came later
const QString bodyAsked = QStringLiteral("mobeatz/health_connect_body_asked");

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

#endif

} // namespace

HealthConnect::HealthConnect(TrainingStore *trainings, QObject *parent) : QObject(parent), m_trainings(trainings) {
    const auto sendIfOn = [this](const QString &id) {
        if (isOn())
            send(id);
    };
    connect(trainings, &TrainingStore::finished, this, sendIfOn);
    connect(trainings, &TrainingStore::recovered, this, sendIfOn);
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
    QStringList ids;
    for (const TrainingInfo &info : m_trainings->all())
        if (info.transferState == waiting)
            ids.append(info.id);
    sendLater(ids);
}

void HealthConnect::refresh() { askAndroid("refresh"); }
void HealthConnect::requestPermissions() { askAndroid("requestByPerson"); }
void HealthConnect::requestBodyPermissions() { askAndroid("requestBodyByPerson"); }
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
        if (!info.simulated && (info.transferState == waiting || info.transferState == failed ||
                                (info.transferState == sent && info.transferError.contains(withoutPermission))))
            open.append(info.id);
    return open;
}

int HealthConnect::openCount() const { return openTrainings().size(); }

void HealthConnect::sendOpen() { sendLater(openTrainings()); }

void HealthConnect::sendLater(const QStringList &ids) {
    const bool idle = m_queue.isEmpty();
    for (const QString &id : ids)
        if (!m_queue.contains(id))
            m_queue.append(id);
    if (idle && !m_queue.isEmpty())
        QTimer::singleShot(0, this, &HealthConnect::sendNext);
}

void HealthConnect::sendNext() {
    if (m_queue.isEmpty())
        return;
    send(m_queue.takeFirst());
    if (!m_queue.isEmpty())
        QTimer::singleShot(0, this, &HealthConnect::sendNext);
}

void HealthConnect::onStatus(const QString &status, const QStringList &missing, const QStringList &bodyMissing) {
    QSettings settings;
    bool granted = false; // less is missing than before
    if (status == ready || status == missingPermissions) {
        for (const QString &kind : settings.value(lastMissing).toString().split(QLatin1Char(','), Qt::SkipEmptyParts))
            granted = granted || !missing.contains(kind);
    }
    bool bodyMore = false;
    if (status == ready || status == missingPermissions)
        for (const QString &permission : m_bodyMissing)
            bodyMore = bodyMore || !bodyMissing.contains(permission);
    if (status != m_status || missing != m_missing || bodyMissing != m_bodyMissing) {
        m_status = status;
        m_missing = missing;
        m_bodyMissing = bodyMissing;
        emit statusChanged();
    }
    if (!isOn())
        return;
    if (status == ready || status == missingPermissions)
        settings.setValue(lastMissing, missing.join(QLatin1Char(',')));
    if (granted)
        sendOpen();
    if (bodyMore)
        emit bodyGranted();
    // Not over the wizard, there the function can still be switched off
    if (status == missingPermissions && !AppFunctions().firstStart() && !settings.value(asked).toBool()) {
        settings.setValue(asked, true);
        settings.setValue(bodyAsked, true); // in the same question
        askAndroid("requestAtStart");
    } else if (!bodyMissing.isEmpty() && !AppFunctions().firstStart() && !settings.value(bodyAsked).toBool()) {
        settings.setValue(bodyAsked, true);
        askAndroid("requestBodyAtStart");
    }
}

void HealthConnect::onResult(const QString &id, const QString &state, const QString &message) {
    // Never null, the columns are NOT NULL
    m_trainings->set(id, {{QStringLiteral("transfer_state"), state},
                          {QStringLiteral("transfer_error"), QStringLiteral("") + message}});
}

// What the training burned on top of the rest. An estimate, from the body data in the settings
static double activeCalories(const Training &training) {
    if (QSettings().value(QZSettings::calories_active_only, QZSettings::default_calories_active_only).toBool())
        return training.calories; // the trainer counted only these
    int seconds = 0; // a Verbindungslücke has no values, and the trainer counted nothing in it
    for (int i = 0; i < training.speed.size(); i++)
        seconds += !std::isnan(training.speed.at(i)) || !std::isnan(training.cadence.at(i)) || !std::isnan(training.power.at(i));
    return qMax(0.0, training.calories - metric::calculateBMR() / (24 * 60 * 60) * seconds);
}

// Read by HealthTransfer.kt. One value per second, null is missing
QByteArray HealthConnect::toJson(const Training &training) {
    QJsonArray pauses; // second, duration, second, duration ...
    for (const TrainingInfo::Pause &pause : training.info.pauses) {
        pauses.append(pause.second);
        pauses.append(pause.duration);
    }
    const QJsonObject object{{QStringLiteral("id"), training.info.id},
                             {QStringLiteral("title"), training.info.name},
                             {QStringLiteral("device"), training.info.device},
                             {QStringLiteral("simulated"), training.info.simulated},
                             {QStringLiteral("start"), training.info.start.toSecsSinceEpoch()},
                             {QStringLiteral("pauses"), pauses},
                             {QStringLiteral("power"), json(training.power)},
                             {QStringLiteral("heart"), json(training.heart)},
                             {QStringLiteral("cadence"), json(training.cadence)},
                             {QStringLiteral("speed"), json(training.speed)},
                             {QStringLiteral("distance"), training.distance},
                             {QStringLiteral("calories"), training.calories},
                             {QStringLiteral("activeCalories"), activeCalories(training)}};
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

void HealthConnect::readBody() {
#ifdef Q_OS_ANDROID
    QAndroidJniObject::callStaticMethod<void>(javaClass, "readBody", "(Landroid/content/Context;)V",
                                              QtAndroid::androidContext().object());
    clearException();
#else
    emit bodyRead(QJsonObject());
#endif
}

void HealthConnect::writeBody(const QJsonObject &entry) {
#ifdef Q_OS_ANDROID
    const QAndroidJniObject json =
        QAndroidJniObject::fromString(QString::fromUtf8(QJsonDocument(entry).toJson(QJsonDocument::Compact)));
    QAndroidJniObject::callStaticMethod<void>(javaClass, "writeBody", "(Landroid/content/Context;Ljava/lang/String;)V",
                                              QtAndroid::androidContext().object(), json.object<jstring>());
    clearException();
#else
    Q_UNUSED(entry)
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
    else if (name == "requestBodyAtStart" || name == "requestBodyByPerson")
        QAndroidJniObject::callStaticMethod<void>(javaClass, "requestBodyPermissions", "(Landroid/app/Activity;Z)V",
                                                  activity.object(), jboolean(name == "requestBodyByPerson"));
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
                                                                                            jstring missing, jstring bodyMissing) {
    QMutexLocker locker(&instanceMutex);
    if (instance)
        QMetaObject::invokeMethod(
            instance, "onStatus", Qt::QueuedConnection, Q_ARG(QString, QAndroidJniObject(status).toString()),
            Q_ARG(QStringList, QAndroidJniObject(missing).toString().split(QLatin1Char(','), Qt::SkipEmptyParts)),
            Q_ARG(QStringList, QAndroidJniObject(bodyMissing).toString().split(QLatin1Char(','), Qt::SkipEmptyParts)));
}

extern "C" JNIEXPORT void JNICALL Java_org_cagnulen_qdomyoszwift_MobeatzHealth_nativeBody(JNIEnv *, jclass, jstring body) {
    QMutexLocker locker(&instanceMutex);
    if (instance)
        QMetaObject::invokeMethod(
            instance, "bodyRead", Qt::QueuedConnection,
            Q_ARG(QJsonObject, QJsonDocument::fromJson(QAndroidJniObject(body).toString().toUtf8()).object()));
}

extern "C" JNIEXPORT void JNICALL Java_org_cagnulen_qdomyoszwift_MobeatzHealth_nativeBodyWritten(JNIEnv *, jclass, jstring kind,
                                                                                                 jlong changed) {
    QMutexLocker locker(&instanceMutex);
    if (instance)
        QMetaObject::invokeMethod(instance, "bodyWritten", Qt::QueuedConnection,
                                  Q_ARG(QString, QAndroidJniObject(kind).toString()), Q_ARG(qint64, qint64(changed)));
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
