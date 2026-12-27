#include "levelguide.h"

#include "resistancecontrol.h"

void LevelGuide::update(const ResistanceControl &control, qint64 now) {
    m_now = now;
    const int level = control.reported(), wanted = control.wanted();
    if (wanted == 0 || level == 0) { // not guiding
        m_wanted = m_said = 0;
        return;
    }
    if (level != m_level) {
        m_level = level;
        m_movedAt = now;
    }
    if (wanted != m_wanted) {
        m_wanted = wanted;
        m_wantedSince = now;
    }
    if (wanted == level) {
        m_fittedAt = now;
        return;
    }

    const bool raise = wanted > level;
    const bool said = m_said > 0 && raise == m_saidRaise, moved = m_movedAt > m_saidAt;
    const bool about = said && (wanted == m_said || (!moved && qAbs(wanted - m_said) <= 1));
    if (about && (m_fittedAt <= m_saidAt || now - m_saidAt < forgetTime)) {
        if (m_repeated || moved || m_fittedAt > m_saidAt || now - m_saidAt < repeatTime)
            return;
        m_repeated = true;
    } else {
        // Down waits only for the end of the sentence before, and not for the one that said the opposite
        if (raise ? now - m_wantedSince < holdTime || now - m_movedAt < holdTime || now < m_quietUntil
                  : said && now - m_saidAt < againTime)
            return;
        m_repeated = false;
    }
    m_said = wanted;
    m_saidRaise = raise;
    m_saidAt = now;
    emit due(level, wanted);
}
