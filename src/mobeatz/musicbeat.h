#ifndef MOBEATZ_MUSICBEAT_H
#define MOBEATZ_MUSICBEAT_H

#include "beattracker.h"
#include "soundinput.h"
#include "tappedbeat.h"

#include <QObject>
#include <QScopedPointer>
#include <QTimer>
#include <QVariantList>
#include <functional>

class LiveState;
class bluetoothdevice;

/**
 * The beat of the music (Takt), part of the live state: heard in what the phone plays or by the microphone, or tapped
 * by the person, and the cadence that fits it. Only the person starts to listen, nothing resumes it by itself.
 */
class MusicBeat : public QObject {
    Q_OBJECT
    /** The function is switched on in the wizard. Without it nothing of this is to be seen. */
    Q_PROPERTY(bool offered READ offered NOTIFY changed)
    Q_PROPERTY(Source source READ source NOTIFY changed)
    /** Beats per minute as the person pedals them, the same as cadence. NaN as long as it is not sure. Stays for some
        seconds when it gets lost. */
    Q_PROPERTY(double bpm READ bpm NOTIFY changed)
    /** What was found last, sure or not, and how sure that is from 0 to 1. NaN without any. */
    Q_PROPERTY(double foundBpm READ foundBpm NOTIFY changed)
    Q_PROPERTY(double confidence READ confidence NOTIFY changed)
    /** The one or two cadences that fit the beat, the slow one first. Empty without a beat. */
    Q_PROPERTY(QVariantList cadences READ cadences NOTIFY changed)
    /** The one of them that counts, NaN without a beat: chosen by the person, else the one that is pedalled. The slow one
        as long as nobody pedals. */
    Q_PROPERTY(double cadence READ cadence NOTIFY changed)

    /** Why the microphone is not offered, empty if it is. */
    Q_PROPERTY(QString microphoneObstacle READ microphoneObstacle NOTIFY changed)
    /** What the phone plays itself can be heard on this system. */
    Q_PROPERTY(bool phoneSoundOffered READ phoneSoundOffered CONSTANT)
    /** The person is being asked for the permission. */
    Q_PROPERTY(bool asking READ asking NOTIFY changed)
    /** Why listening has ended by itself, or why nothing is heard. */
    Q_PROPERTY(QString notice READ notice NOTIFY changed)
    /** Taps of the current row, the beat comes with the fourth. */
    Q_PROPERTY(int taps READ taps NOTIFY changed)
    /** The page of it is open. Without a training it listens only there. */
    Q_PROPERTY(bool pageOpen READ pageOpen WRITE setPageOpen NOTIFY changed)

  public:
    enum Source { Taps, Microphone, PhoneSound };
    Q_ENUM(Source)

    static constexpr int lowestCadence = 50, highestCadence = 150; ///< twice as much at least, so that one fits each beat
    static constexpr int highestOnBike = 110;
    static constexpr double keepTime = 7;          ///< s, a break in a song
    static constexpr double timeTrue = 10;         ///< s, for so long the next beats are known from the last one
    static constexpr double longestBreak = 5 * 60; ///< s without pedalling, then listening ends

    /** s, the clock of all times here: steady_clock, on Android the same as System.nanoTime(). */
    static double clock();

    explicit MusicBeat(QObject *parent = nullptr);
    ~MusicBeat() override;
    /** Takes it over. */
    void setMicrophone(SoundInput *input);
    void setPhoneSound(SoundInput *input);
    /** For tests: another clock than clock(). */
    void setClock(std::function<double()> clock) { m_clock = clock; }

    bool offered() const { return m_offered; }
    Source source() const { return m_source; }
    double bpm() const { return cadence(); }
    double foundBpm() const;
    double confidence() const { return m_found.confidence; }
    QVariantList cadences() const;
    double cadence() const;
    QString microphoneObstacle() const { return m_obstacle; }
    bool phoneSoundOffered() const { return m_phoneSound->obstacle().isEmpty(); }
    bool asking() const { return m_asking; }
    QString notice() const { return m_notice; }
    int taps() const { return m_taps.count(); }
    bool pageOpen() const { return m_pageOpen; }
    void setPageOpen(bool open);

    Q_INVOKABLE void tap();
    /** Asks for the permission if needed. */
    Q_INVOKABLE void useMicrophone();
    /** The same, on each device and with a headset. */
    Q_INVOKABLE void usePhoneSound();
    Q_INVOKABLE void useTaps();
    /** One of cadences(), also for the beat that is shown. Counts until the beat clearly changes. */
    Q_INVOKABLE void chooseCadence(bool fast);
    /** Where the music is between two beats, 0 on the beat to 1. NaN when that is not known. For views that move. */
    Q_INVOKABLE double phase() const;

    /** Called some times a second by MobeatzApp, after live. */
    void update(const LiveState &live, bluetoothdevice *device, bool appVisible = true);
    /** The training was stored. */
    void trainingFinished();

  signals:
    void changed();
    /** A beat of the music, now. Only while somebody is connected to it. */
    void beat();

  private:
    void readObstacle();
    void listen(Source source);
    void readSound(bool appVisible);
    void endListening(const QString &notice);
    bool listening() const { return m_source != Taps; }
    void take(const MusicalBeat &found);
    QVector<double> cadencesFor(double bpm) const;
    void followPedals();
    void forget();
    void planBeat();
    /** Somebody has moved, and it is not stored yet. A connected trainer alone is no training. */
    bool inTraining() const { return m_begun && !m_finished; }

    std::function<double()> m_clock = &MusicBeat::clock;
    QScopedPointer<SoundInput> m_microphone;
    QScopedPointer<SoundInput> m_phoneSound;
    BeatTracker m_tracker;
    TappedBeat m_taps;
    Source m_source = Taps;
    bool m_offered;
    bool m_pageOpen = false;
    bool m_asking = false;
    bool m_listensInTraining = false;
    QString m_obstacle;
    QString m_notice;

    MusicalBeat m_found;
    double m_sureAt = 0;     // clock
    double m_beatTime;       // of a sure beat, one that the person pedals
    QVector<double> m_cadences;
    double m_reference;      // the beat for which slow or fast was chosen
    bool m_fast = false;
    bool m_chosen = false;   // by the pedals, stays until these clearly go with the other one
    bool m_byPerson = false; // stays
    double m_pedals = 0;     // rpm, 0 when nobody pedals
    double m_otherSince;     // clock, the pedals go with the other one

    bool m_running = false;
    bool m_begun = false;
    bool m_finished = false;
    bool m_bike = false;
    double m_pedalledAt = 0; // clock
    QTimer m_beatTimer;
    double m_nextBeat = 0;
};

#endif // MOBEATZ_MUSICBEAT_H
