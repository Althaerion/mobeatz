#include "androidsoundinput.h"
#include "jniexception.h"

#ifdef Q_OS_ANDROID
#include <QAndroidJniEnvironment>
#include <QAndroidJniObject>
#include <QStringList>
#include <QtAndroid>

namespace {

const QString permission = QStringLiteral("android.permission.RECORD_AUDIO");
const QString whereToAllow = QStringLiteral(" Das kannst du in den Einstellungen von Android unter „Apps“, „Mobeatz“, "
                                            "„Berechtigungen“, „Mikrofon“ ändern.");

bool allowed() { return QtAndroid::checkPermission(permission) == QtAndroid::PermissionResult::Granted; }

bool ask(const char *javaClass, const char *method) {
    const bool answer = QAndroidJniObject::callStaticMethod<jboolean>(javaClass, method, "(Landroid/content/Context;)Z",
                                                                      QtAndroid::androidContext().object());
    clearException();
    return answer;
}

class Microphone : public AndroidSoundInput {
  public:
    Microphone()
        : AndroidSoundInput("org/cagnulen/qdomyoszwift/MusicMicrophone",
                            {QStringLiteral("Mobeatz darf das Mikrofon nicht benutzen.") + whereToAllow,
                             QStringLiteral("Das eingebaute Mikrofon ließ sich nicht starten. Vielleicht benutzt es "
                                            "gerade eine andere App."),
                             QStringLiteral("Android hat das eingebaute Mikrofon abgeschaltet.")}) {}
    QString obstacle() const override {
        if (ask(javaClass(), "headphonesConnected"))
            return QStringLiteral("Mit Kopfhörer oder Bluetooth-Lautsprecher gibt es das Mikrofon nicht. Nimm „Ton des "
                                  "Handys“, oder tippe den Takt mit.");
        if (!ask(javaClass(), "hasMicrophone"))
            return QStringLiteral("Das eingebaute Mikrofon lässt sich auf diesem Handy nicht auswählen.");
        return QString();
    }
};

class PhoneSound : public AndroidSoundInput {
  public:
    PhoneSound()
        : AndroidSoundInput("org/cagnulen/qdomyoszwift/PhoneSound",
                            {QStringLiteral("Mobeatz darf den Ton des Handys nicht mitlesen. Tippe den Takt mit.") + whereToAllow,
                             QStringLiteral("Android gibt den Ton des Handys nicht frei. Tippe den Takt mit."),
                             QStringLiteral("Android gibt den Ton des Handys nicht mehr frei. Tippe den Takt mit, oder "
                                            "schalte es noch einmal ein.")}) {}
    QString obstacle() const override { return QString(); }
    QString problem() const override {
        const QString problem = AndroidSoundInput::problem();
        if (!problem.isEmpty())
            return problem;
        const int trouble = QAndroidJniObject::callStaticMethod<jint>(javaClass(), "trouble", "(Landroid/content/Context;)I",
                                                                      QtAndroid::androidContext().object());
        clearException();
        // NOTHING_PLAYS and ONLY_SILENCE in PhoneSound.java
        return trouble == 1   ? QStringLiteral("Auf diesem Handy läuft gerade keine Musik.")
               : trouble == 2 ? QStringLiteral("Es läuft Musik, aber hier kommt nur Stille an. Ist das Handy laut "
                                               "gestellt? Sonst gibt Android den Ton dieser App nicht frei, dann tippe "
                                               "den Takt mit.")
                              : QString();
    }
};

} // namespace

SoundInput *AndroidSoundInput::microphone() { return new Microphone; }

SoundInput *AndroidSoundInput::phoneSound() { return new PhoneSound; }

AndroidSoundInput::~AndroidSoundInput() { stop(); }

void AndroidSoundInput::start(bool inTraining) {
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

void AndroidSoundInput::open() {
    const bool open = QAndroidJniObject::callStaticMethod<jboolean>(m_class, "start", "(Landroid/content/Context;Z)Z",
                                                                    QtAndroid::androidContext().object(),
                                                                    jboolean(m_inTraining));
    clearException();
    m_state = open ? On : Failed;
    if (!open)
        m_problem = m_problems.notStarted;
}

void AndroidSoundInput::stop() {
    m_state = Off;
    m_answer.reset(); // an answer that still comes is not for the next start
    QAndroidJniObject::callStaticMethod<void>(m_class, "stop", "(Landroid/content/Context;)V",
                                              QtAndroid::androidContext().object());
    clearException();
}

SoundInput::State AndroidSoundInput::state() {
    if (m_state == Asking && *m_answer == Granted) {
        open();
    } else if (m_state == Asking && *m_answer == Denied) {
        m_state = Failed;
        m_problem = m_problems.denied;
    } else if (m_state == On) {
        const bool running = QAndroidJniObject::callStaticMethod<jboolean>(m_class, "running", "()Z");
        clearException();
        if (!running) {
            m_state = Failed;
            m_problem = m_problems.ended;
        }
    }
    return m_state;
}

/** Each call of read() in Java gives one piece. */
QVector<SoundPiece> AndroidSoundInput::read() {
    QVector<SoundPiece> pieces;
    while (m_state == On) {
        const QAndroidJniObject sound = QAndroidJniObject::callStaticObjectMethod(m_class, "read", "()[S");
        clearException();
        if (!sound.isValid())
            break;
        QAndroidJniEnvironment environment;
        const jshortArray array = sound.object<jshortArray>();
        std::vector<jshort> values(size_t(environment->GetArrayLength(array)));
        environment->GetShortArrayRegion(array, 0, jsize(values.size()), values.data());
        SoundPiece piece;
        piece.samples.reserve(values.size());
        for (const jshort value : values)
            piece.samples.push_back(value / 32768.0f);
        piece.rate = QAndroidJniObject::callStaticMethod<jint>(m_class, "rate", "()I");
        piece.time = QAndroidJniObject::getStaticField<jlong>(m_class, "firstSample") / 1e9;
        clearException();
        pieces.append(piece);
    }
    return pieces;
}
#else
SoundInput *AndroidSoundInput::microphone() { return new SoundInput; }
SoundInput *AndroidSoundInput::phoneSound() { return new SoundInput; }
#endif
