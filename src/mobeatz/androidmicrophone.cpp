#include "androidmicrophone.h"
#include "jniexception.h"

#ifdef Q_OS_ANDROID
#include <QAndroidJniEnvironment>
#include <QAndroidJniObject>
#include <QStringList>
#include <QtAndroid>

namespace {

const char javaClass[] = "org/cagnulen/qdomyoszwift/MusicMicrophone";
const QString permission = QStringLiteral("android.permission.RECORD_AUDIO");

bool allowed() { return QtAndroid::checkPermission(permission) == QtAndroid::PermissionResult::Granted; }

bool ask(const char *method) {
    const bool answer = QAndroidJniObject::callStaticMethod<jboolean>(javaClass, method, "(Landroid/content/Context;)Z",
                                                                      QtAndroid::androidContext().object());
    clearException();
    return answer;
}

} // namespace

SoundInput *AndroidMicrophone::create() { return new AndroidMicrophone; }

AndroidMicrophone::~AndroidMicrophone() { stop(); }

QString AndroidMicrophone::obstacle() const {
    if (ask("headphonesConnected"))
        return QStringLiteral("Ein Kopfhörer oder Bluetooth-Lautsprecher ist verbunden. Tippe den Takt mit, oder trenne ihn.");
    if (!ask("hasMicrophone"))
        return QStringLiteral("Das eingebaute Mikrofon lässt sich auf diesem Handy nicht auswählen.");
    return QString();
}

void AndroidMicrophone::start(bool inTraining) {
    stop();
    m_problem.clear();
    m_inTraining = inTraining;
    if (allowed()) {
        open();
        return;
    }
    m_state = Asking;
    QSharedPointer<std::atomic<int>> answer(new std::atomic<int>(Open));
    m_answer = answer;
    QtAndroid::requestPermissions({permission}, [answer](const QtAndroid::PermissionResultMap &results) {
        *answer = results.value(permission) == QtAndroid::PermissionResult::Granted ? Granted : Denied;
    });
}

void AndroidMicrophone::open() {
    const bool open = QAndroidJniObject::callStaticMethod<jboolean>(javaClass, "start", "(Landroid/content/Context;Z)Z",
                                                                    QtAndroid::androidContext().object(),
                                                                    jboolean(m_inTraining));
    clearException();
    m_state = open ? On : Failed;
    if (!open)
        m_problem = QStringLiteral("Das eingebaute Mikrofon ließ sich nicht starten. Vielleicht benutzt es gerade eine andere App.");
}

void AndroidMicrophone::stop() {
    m_state = Off;
    m_answer.reset(); // an answer that still comes is not for the next start
    QAndroidJniObject::callStaticMethod<void>(javaClass, "stop", "(Landroid/content/Context;)V",
                                              QtAndroid::androidContext().object());
    clearException();
}

SoundInput::State AndroidMicrophone::state() {
    if (m_state == Asking && *m_answer == Granted) {
        open();
    } else if (m_state == Asking && *m_answer == Denied) {
        m_state = Failed;
        m_problem = QStringLiteral("Mobeatz darf das Mikrofon nicht benutzen. Das kannst du in den Einstellungen von "
                                   "Android unter „Apps“, „Mobeatz“, „Berechtigungen“ ändern.");
    } else if (m_state == On) {
        const bool running = QAndroidJniObject::callStaticMethod<jboolean>(javaClass, "running", "()Z");
        clearException();
        if (!running) {
            m_state = Failed;
            m_problem = QStringLiteral("Android hat das eingebaute Mikrofon abgeschaltet.");
        }
    }
    return m_state;
}

QVector<SoundPiece> AndroidMicrophone::read() {
    if (m_state != On)
        return {};
    const QAndroidJniObject sound = QAndroidJniObject::callStaticObjectMethod(javaClass, "read", "()[S");
    clearException();
    if (!sound.isValid())
        return {};
    QAndroidJniEnvironment environment;
    const jshortArray array = sound.object<jshortArray>();
    std::vector<jshort> values(size_t(environment->GetArrayLength(array)));
    environment->GetShortArrayRegion(array, 0, jsize(values.size()), values.data());
    SoundPiece piece;
    piece.samples.reserve(values.size());
    for (const jshort value : values)
        piece.samples.push_back(value / 32768.0f);
    piece.rate = QAndroidJniObject::getStaticField<jint>(javaClass, "RATE");
    piece.time = QAndroidJniObject::getStaticField<jlong>(javaClass, "firstSample") / 1e9;
    clearException();
    return {piece};
}
#else
SoundInput *AndroidMicrophone::create() { return new SoundInput; }
#endif
