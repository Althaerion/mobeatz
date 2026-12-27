#include "targettime.h"

#include "livestate.h"

#include <QSettings>

namespace {
const QString lastKey = QStringLiteral("mobeatz/target_time"); // minutes
constexpr int late = 5; // so many seconds after its mark a sentence about the time left is no longer true
constexpr int fiveFrom = 15 * 60;  // shortest time with "noch fünf Minuten"
constexpr int apart = 3 * 60;      // between two sentences about the time
constexpr int praised[] = {10, 20, 30, 40, 50, 60, 70, 80, 90, 100, 110, 120, 150, 180, 210, 240, 270, 300}; // minutes
constexpr int longestLeft = 140;   // minutes
} // namespace

TargetTime::TargetTime(const PlanState &plan, QObject *parent) : QObject(parent), m_plan(plan) {
    connect(&plan, &PlanState::changed, this, [this] {
        if (m_plan.active())
            remove();
        emit changed(); // offered
    });
}

bool TargetTime::offered() const { return !m_plan.active() && (m_elapsed == 0 || m_plan.trainingId().isEmpty()); }

int TargetTime::suggestion() const {
    const int last = QSettings().value(lastKey).toInt();
    return last > 0 && last <= longest ? last : 0;
}

bool TargetTime::choose(int minutes) {
    if (!offered() || minutes > longest || minutes * 60 <= m_elapsed)
        return false;
    m_minutes = minutes;
    QSettings().setValue(lastKey, minutes);
    emit changed();
    return true;
}

void TargetTime::remove() {
    if (m_minutes == 0)
        return;
    m_minutes = 0;
    emit changed();
}

void TargetTime::update(const LiveState &live) {
    if (!live.connected())
        m_lost = true;
    if (live.paused()) // the clock may still move a little when the training ends
        return;
    const int seconds = live.seconds();
    if (seconds < m_seconds) { // a new training, or the trainer is back after a lost connection
        if (!m_lost && m_elapsed > 0)
            trainingFinished();
        m_seconds = 0;
    }
    if (live.connected())
        m_lost = false;
    if (seconds == m_seconds)
        return;
    const int before = m_elapsed;
    m_elapsed += seconds - m_seconds;
    m_seconds = seconds;
    emit changed();
    announce(before);
}

void TargetTime::goBack(int seconds) {
    m_elapsed = qMax(0, m_elapsed - seconds);
    m_seconds = qMax(0, m_seconds - seconds);
    emit changed();
}

void TargetTime::trainingFinished() {
    m_minutes = m_elapsed = 0;
    emit changed();
}

void TargetTime::resume(int minutes, int second) {
    m_minutes = offered() ? qBound(0, minutes, longest) : 0;
    m_elapsed = m_seconds = second;
    m_lost = false;
    emit changed();
}

void TargetTime::announce(int before) {
    if (m_minutes == 0) {
        announceBetween(before);
        return;
    }
    const int end = m_minutes * 60;
    // The last one first: only that is still true when the time has jumped over more than one
    const int seconds[] = {end, end >= fiveFrom ? end - 5 * 60 : -1, end / 2};
    void (TargetTime::*const marks[])() = {&TargetTime::reached, &TargetTime::fiveMinutesLeft, &TargetTime::half};
    for (int i = 0; i < 3; i++) {
        if (before >= seconds[i] || m_elapsed < seconds[i])
            continue;
        if (i == 0 || m_elapsed <= seconds[i] + late) {
            emit (this->*marks[i])();
            return;
        }
        break; // too late for it, but not for what may come after it
    }
    announceBetween(before);
}

// The marks of a chosen time go first: what is closer than three minutes to one of them is left out
void TargetTime::announceBetween(int before) {
    if (!offered()) // with a plan
        return;
    const int end = m_minutes * 60;
    const auto isNow = [this, before, end](int second) {
        if (before >= second || m_elapsed < second || m_elapsed > second + late)
            return false;
        return end == 0 || (qAbs(second - end / 2) >= apart && qAbs(second - end) >= apart &&
                            (end < fiveFrom || qAbs(second - (end - 5 * 60)) >= apart));
    };
    for (const int minutes : praised) {
        const int second = minutes * 60;
        // With a chosen time only before its half and after its end
        if ((end == 0 || second < end / 2 || second > end) && isNow(second))
            emit praise(minutes);
    }
    for (int minutes = 10; minutes <= longestLeft && minutes * 60 <= end / 2; minutes += 10)
        if (isNow(end - minutes * 60))
            emit remainingTime(minutes);
}
