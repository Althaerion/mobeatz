#ifndef MOBEATZ_ANNOUNCEMENTS_H
#define MOBEATZ_ANNOUNCEMENTS_H

#include "trainingplan.h"

#include <QObject>
#include <QScopedPointer>
#include <QStringList>
#include <QVariantList>

class LiveState;

/** Something to be said: recordings one after the other, or the whole sentence by the voice of the phone. */
struct Announcement {
    QStringList files; ///< Names of tools/mobeatz/ansagen/saetze.csv. Empty if one of them does not exist
    QString sentence;

    /** Target and duration of a section. */
    static Announcement of(const PlanSection &section, bool withDuration = true);
    /** From this level to that one, by hand. */
    static Announcement ofLevel(int from, int to);
    /** Followed by another one. Without a recording for one of them there is none for both. */
    Announcement operator+(const Announcement &next) const;
};

/** How loud an announcement is. */
struct Loudness {
    double voice = 1;      ///< Amplitude, up to 1
    bool lowMusic = false; ///< The music becomes much quieter than it usually does: a quiet voice drowns in it

    /** For 10 to 100 %, see Announcements::volume. */
    static Loudness of(int volume);
};

/** Where the announcements are heard. This base is silent (no Android). */
class AnnouncementOutput {
  public:
    virtual ~AnnouncementOutput() = default;
    /** Replaces what is still being said. */
    virtual void play(const Announcement &announcement, const Loudness &loudness) { Q_UNUSED(announcement) Q_UNUSED(loudness) }
    virtual void stop() {}
};

/**
 * What is said in the training and when (Ansagen). With a plan: ten seconds before a section ends, the next one with
 * target and duration, the half and the end. Without one what TargetTime tells about the time. In both cases the level
 * that the person should set, when a regulation only says it (LevelGuide). Only what is true now is
 * said, nothing is made up for later. Each kind of announcement can be switched off by itself.
 */
class Announcements : public QObject {
    Q_OBJECT
    /** Of the voice against the music, in % from 10 to 100. The music is quieter with a quiet voice. */
    Q_PROPERTY(int volume READ volume WRITE setVolume NOTIFY volumeChanged)
    /** The kinds in the order of the page, each with id, title, sentence (of its example) and on. */
    Q_PROPERTY(QVariantList kinds READ kinds NOTIFY kindsChanged)

  public:
    explicit Announcements(LiveState &live, QObject *parent = nullptr);

    /** Instead of the one of this system. Takes it. */
    void setOutput(AnnouncementOutput *output) { m_output.reset(output); }

    static int volume();
    void setVolume(int percent);

    QVariantList kinds() const;
    Q_INVOKABLE void setKind(const QString &id, bool on);
    /** sayLevel() can be heard. */
    Q_INVOKABLE static bool tellsLevels();
    /** Says the sentence of this kind, also when it or all announcements are off. */
    Q_INVOKABLE void playExample(const QString &id);

    /** After each update of the live state. */
    void update();
    /** To listen to, one after the other. Also when the announcements are off. */
    Q_INVOKABLE void playSample();
    /** The service of QZ is on. Without it Android may refuse the sound while another app is in front. */
    Q_INVOKABLE static bool hasService();

    /** The second of the plan at which its half is said: not close to a change, 0 if there is no such second. */
    static int halfOf(const QVector<PlanSection> &sections);

  public slots:
    /** "Drei Stufen höher! Jetzt Stufe neun!" */
    void sayLevel(int from, int to);

  signals:
    /** Something else than a level is being said. */
    void otherSaid();
    void volumeChanged();
    void kindsChanged();

  private:
    void begin();
    void say(const Announcement &announcement);
    /** The next variant of this sentence, unless its kind is switched off. */
    void sayNext(const QString &kind, const QString &name);
    /** The next variant of this sentence, never the same twice in a row. */
    static Announcement next(const QString &name);

    LiveState &m_live;
    QScopedPointer<AnnouncementOutput> m_output;
    bool m_on = false;
    bool m_running = false;
    // Of the plan at the last update
    bool m_finished = false;
    int m_index = -1;
    int m_remaining = 0;
    int m_elapsed = 0;
    int m_total = 0;
    int m_half = 0; // 0 once it is over
    int m_sample = 0;
};

#endif // MOBEATZ_ANNOUNCEMENTS_H
