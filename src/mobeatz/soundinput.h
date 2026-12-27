#ifndef MOBEATZ_SOUNDINPUT_H
#define MOBEATZ_SOUNDINPUT_H

#include <QString>
#include <QVector>
#include <vector>

/** A piece of sound without a gap. */
struct SoundPiece {
    std::vector<float> samples; ///< One channel, -1 to 1
    double rate = 0;            ///< Samples per second
    double time = 0;            ///< Of the first sample in s, on the clock of MusicBeat
};

/**
 * Where the sound for the beat of the music comes from, the border to the system. Pieces may have gaps between them. The
 * sound is only in memory and gone as soon as it was read: nobody stores or sends it. This one hears nothing.
 */
class SoundInput {
  public:
    enum State {
        Off,
        Asking, ///< The person is being asked for the permission
        On,
        Failed ///< It ended by itself or could not start, see problem()
    };

    virtual ~SoundInput() = default;
    /** Why it cannot be used now, a sentence for the person. Empty if it can. */
    virtual QString obstacle() const { return QStringLiteral("Auf diesem Gerät gibt es kein Mikrofon für Mobeatz."); }
    /** Begins to listen, or to ask for the permission. inTraining: goes on while another app is in front. */
    virtual void start(bool inTraining) { Q_UNUSED(inTraining) }
    virtual void stop() {}
    virtual State state() { return Off; }
    /** A sentence for the person: after Failed, or while it is On and hears nothing. */
    virtual QString problem() const { return QString(); }
    /** What was heard since the last call. */
    virtual QVector<SoundPiece> read() { return {}; }
};

#endif // MOBEATZ_SOUNDINPUT_H
