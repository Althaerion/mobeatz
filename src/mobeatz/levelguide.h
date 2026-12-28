#ifndef MOBEATZ_LEVELGUIDE_H
#define MOBEATZ_LEVELGUIDE_H

#include "powercontrol.h"

#include <QObject>

class ResistanceControl;

/**
 * Decides when the person is told which level to set, while the app only says it (Halbautomatik, see
 * ResistanceControl::guiding). As rarely as possible: a higher level only once it has lasted for some seconds, a lower
 * one at once, and so the one for a new pace. Once more when nothing happens, then it is hers.
 */
class LevelGuide : public QObject {
    Q_OBJECT

  public:
    // All in ms
    static constexpr qint64 holdTime = 4000;    ///< A higher level has to last this long
    static constexpr qint64 speechTime = 5000;  ///< No raise into another sentence
    static constexpr qint64 againTime = 4000;   ///< A new level may already interrupt the one before
    static constexpr qint64 repeatTime = 20000; ///< Once more
    static constexpr qint64 urgentTime = 90000; ///< and again after this, while a lower one is urgent,
    static constexpr qint64 shortTime = 15000;  ///< or after this when she stopped before it
    static constexpr qint64 forgetTime = 120000; ///< About the same as before is not worth another sentence until then

    explicit LevelGuide(QObject *parent = nullptr) : QObject(parent) {}

    /** After the regulations. now: the clock of ResistanceControl::update(). urgent: PulseControl::urgent().
        pace: PowerControl::pace(). */
    void update(const ResistanceControl &control, qint64 now, bool urgent = false, PowerControl::Pace pace = PowerControl::Even);
    /** Something else is being said. */
    void otherSpeaks() { m_quietUntil = m_now + speechTime; }

  signals:
    /** Say it now: the trainer is on level from, to is wanted. */
    void due(int from, int to);

  private:
    qint64 m_now = 0;
    qint64 m_quietUntil = 0;
    int m_level = 0, m_wanted = 0; // at the last update
    qint64 m_wantedSince = 0;
    qint64 m_movedAt = 0;  // she changed the level
    qint64 m_fittedAt = 0; // last on the wanted one
    // The last one that was said, 0 without one
    int m_said = 0, m_saidFrom = 0;
    bool m_saidRaise = false;
    bool m_repeated = false;
    qint64 m_saidAt = 0;
};

#endif // MOBEATZ_LEVELGUIDE_H
