#ifndef MOBEATZ_JNIEXCEPTION_H
#define MOBEATZ_JNIEXCEPTION_H

#include <QtGlobal>
#ifdef Q_OS_ANDROID
#include <QAndroidJniEnvironment>

/** After calls into Java: an exception that stays pending crashes the next call. It goes to the log. */
inline void clearException() {
    QAndroidJniEnvironment environment;
    if (environment->ExceptionCheck()) {
        environment->ExceptionDescribe();
        environment->ExceptionClear();
    }
}
#endif

#endif // MOBEATZ_JNIEXCEPTION_H
