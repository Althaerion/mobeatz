#include "androidbackground.h"

#ifdef Q_OS_ANDROID
#include <QAndroidJniEnvironment>
#include <QAndroidJniObject>
#include <QtAndroid>

namespace {

const char javaClass[] = "org/cagnulen/qdomyoszwift/TrainingInBackground";

void clearException() {
    QAndroidJniEnvironment environment;
    if (environment->ExceptionCheck()) {
        environment->ExceptionDescribe();
        environment->ExceptionClear();
    }
}

void callWithContext(const char *method) {
    QAndroidJniObject::callStaticMethod<void>(javaClass, method, "(Landroid/content/Context;)V",
                                              QtAndroid::androidContext().object());
    clearException();
}

} // namespace

void AndroidBackground::showNotification(const QString &title, const QString &text, const QString &chip) {
    const QAndroidJniObject javaTitle = QAndroidJniObject::fromString(title);
    const QAndroidJniObject javaText = QAndroidJniObject::fromString(text);
    const QAndroidJniObject javaChip = QAndroidJniObject::fromString(chip);
    // Not running for Java: the time is part of the text, no stopwatch of the system
    QAndroidJniObject::callStaticMethod<void>(
        "org/cagnulen/qdomyoszwift/NotificationClient", "update",
        "(Landroid/content/Context;Ljava/lang/String;Ljava/lang/String;JZLjava/lang/String;)V",
        QtAndroid::androidContext().object(), javaTitle.object<jstring>(), javaText.object<jstring>(), jlong(0),
        jboolean(false), chip.isEmpty() ? static_cast<jstring>(nullptr) : javaChip.object<jstring>());
    clearException();
}

void AndroidBackground::keepAwake() { callWithContext("keepAwake"); }

bool AndroidBackground::mayShowWindow() {
    const bool allowed = QAndroidJniObject::callStaticMethod<jboolean>(
        javaClass, "mayShowWindow", "(Landroid/content/Context;)Z", QtAndroid::androidContext().object());
    clearException();
    return allowed;
}

void AndroidBackground::askForWindow() { callWithContext("askForWindow"); }

void AndroidBackground::showWindow(bool shown) { callWithContext(shown ? "showWindow" : "hideWindow"); }

void AndroidBackground::setWindowValues(const QString &json) {
    QAndroidJniObject::setStaticField<jstring>(javaClass, "windowValues",
                                               QAndroidJniObject::fromString(json).object<jstring>());
    clearException();
}
#endif
