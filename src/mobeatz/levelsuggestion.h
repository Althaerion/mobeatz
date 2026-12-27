#ifndef MOBEATZ_LEVELSUGGESTION_H
#define MOBEATZ_LEVELSUGGESTION_H

#include "powermodel.h"

#include <QObject>
#include <QPointer>
#include <QVector>

class LiveState;
class bluetoothdevice;

/**
 * Stufenvorschlag, part of the live state: the level of the bike that gives the power of the chosen color at the
 * cadence of the music, or at the one of now. It sends nothing, the person turns the knob. Never tried on a real bike.
 *
 * It learns from every calm second which level gives which power (PowerModel) and stores that for all bikes of one model.
 */
class LevelSuggestion : public QObject {
    Q_OBJECT
    Q_PROPERTY(State state READ state NOTIFY changed)
    /** The level to turn to, 0 unless Ready. */
    Q_PROPERTY(int targetLevel READ targetLevel NOTIFY changed)
    /** The level of now, 0 when the bike reports none. */
    Q_PROPERTY(int level READ level NOTIFY changed)
    /** 0 to 1, 0 unless Ready. 0.95: the power is expected to be 5 % off the target or less. */
    Q_PROPERTY(double confidence READ confidence NOTIFY changed)
    /** The one that it reckons with, and whether that comes from the music. NaN and false when Off. */
    Q_PROPERTY(double cadence READ cadence NOTIFY changed)
    Q_PROPERTY(bool fromMusic READ fromMusic NOTIFY changed)
    /** "Zielstufe 42, noch +5", with "etwa" when more than 7 % off is to be expected. Empty when Off. */
    Q_PROPERTY(QString text READ text NOTIFY changed)

  public:
    enum State {
        Off,      ///< Switched off, no bike, no color chosen, or level or cadence are missing
        Learning, ///< It does not know the bike well enough for this power and cadence
        Ready,
    };
    Q_ENUM(State)

    explicit LevelSuggestion(QObject *parent = nullptr) : QObject(parent) {}

    State state() const { return m_state; }
    int targetLevel() const { return m_targetLevel; }
    int level() const { return m_level; }
    double confidence() const { return m_confidence; }
    double cadence() const { return m_cadence; }
    bool fromMusic() const { return m_fromMusic; }
    QString text() const;

    /** After LiveState::update() and MusicBeat::update(). now: a clock in ms that never jumps. */
    void update(const LiveState &live, bluetoothdevice *device, qint64 now);

  signals:
    void changed();

  private:
    /** A new value of the bike, once a second. */
    void learn(qint64 now, double cadence, double power);
    void suggest(int power, int highest);
    /** With m_share. */
    PowerModel::Prediction at(int level) const;

    PowerModel m_model{PowerModel::bikeReach};
    qint64 m_storedAt = 0;
    QPointer<bluetoothdevice> m_device;
    quint64 m_sequence = 0;     // of the power of the device
    qint64 m_valueAt = -1;      // the last one
    QVector<double> m_cadences; // of the last seconds
    // Bikes of one model never give quite the same: at first it compares this one with what it remembers
    QString m_key;
    bool m_compares = false;
    int m_compared = 0; // seconds
    double m_share = 1; // what it gives of the remembered power, a mean over them

    State m_state = Off;
    int m_power = 0; // W, that the suggestion is for
    int m_level = 0, m_targetLevel = 0;
    double m_confidence = 0;
    double m_cadence = qQNaN();
    bool m_fromMusic = false;
};

#endif // MOBEATZ_LEVELSUGGESTION_H
