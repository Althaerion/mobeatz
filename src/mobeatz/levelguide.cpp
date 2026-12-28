#include "levelguide.h"

#include "resistancecontrol.h"

void LevelGuide::update(const ResistanceControl &control, qint64 now, bool urgent, PowerControl::Pace pace) {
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

    if (pace == PowerControl::Changing) // soon she needs another one, or the same as before
        return;
    const bool raise = wanted > level;
    const bool newPace = pace == PowerControl::New && (m_said == 0 || m_saidAt < m_wantedSince);
    const bool said = m_said > 0 && raise == m_saidRaise, moved = m_movedAt > m_saidAt;
    // Much lower than where she went is never about the same, unless she was told to go down that far
    const bool farther = moved && !raise && level - wanted >= 2 && level - wanted > m_saidFrom - m_said;
    const bool about = said && !farther && (wanted == m_said || (!moved && qAbs(wanted - m_said) <= 1));
    if (about && !(newPace && now - m_saidAt >= repeatTime) && (m_fittedAt <= m_saidAt || now - m_saidAt < forgetTime)) {
        const bool again = urgent && !raise && now - m_saidAt >= (moved ? shortTime : urgentTime);
        if (!again && (m_repeated || moved || m_fittedAt > m_saidAt || now - m_saidAt < repeatTime))
            return;
        m_repeated = true;
    } else {
        // Down waits only for the end of the sentence before, and not for the one that said the opposite
        const bool lasts = newPace ? m_said == 0 || now - m_saidAt >= againTime
                                   : now - m_wantedSince >= holdTime && now - m_movedAt >= holdTime;
        if (raise ? !lasts || now < m_quietUntil : said && now - m_saidAt < againTime)
            return;
        // She went one too far on her way up: if she stays there it fits
        if (!raise && !urgent && level - wanted == 1 && now - m_movedAt < holdTime)
            return;
        m_repeated = false;
    }
    m_said = wanted;
    m_saidFrom = level;
    m_saidRaise = raise;
    m_saidAt = now;
    emit due(level, wanted);
}
