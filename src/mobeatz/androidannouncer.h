#ifndef MOBEATZ_ANDROIDANNOUNCER_H
#define MOBEATZ_ANDROIDANNOUNCER_H

#include "announcements.h"

/** The announcements over the music of another app, see Announcer.java. */
class AndroidAnnouncer : public AnnouncementOutput {
  public:
    /** The output of this system: silent without Android. */
    static AnnouncementOutput *create();
#ifdef Q_OS_ANDROID
    ~AndroidAnnouncer() override;
    void play(const Announcement &announcement, const Loudness &loudness) override;
    void stop() override;
#endif
};

#endif // MOBEATZ_ANDROIDANNOUNCER_H
