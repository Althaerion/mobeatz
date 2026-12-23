#include "androidannouncer.h"
#include "jniexception.h"

#ifdef Q_OS_ANDROID
#include <QAndroidJniObject>
#include <QtAndroid>

namespace {
const char javaClass[] = "org/cagnulen/qdomyoszwift/Announcer";
} // namespace

AnnouncementOutput *AndroidAnnouncer::create() { return new AndroidAnnouncer; }

AndroidAnnouncer::~AndroidAnnouncer() { stop(); }

void AndroidAnnouncer::play(const Announcement &announcement, const Loudness &loudness) {
    const QAndroidJniObject files = QAndroidJniObject::fromString(announcement.files.join(QLatin1Char('\n')));
    const QAndroidJniObject sentence = QAndroidJniObject::fromString(announcement.sentence);
    QAndroidJniObject::callStaticMethod<void>(javaClass, "play",
                                              "(Landroid/content/Context;Ljava/lang/String;Ljava/lang/String;FZ)V",
                                              QtAndroid::androidContext().object(), files.object<jstring>(),
                                              sentence.object<jstring>(), jfloat(loudness.voice), jboolean(loudness.lowMusic));
    clearException();
}

void AndroidAnnouncer::stop() {
    QAndroidJniObject::callStaticMethod<void>(javaClass, "stop", "()V");
    clearException();
}
#else
AnnouncementOutput *AndroidAnnouncer::create() { return new AnnouncementOutput; }
#endif
