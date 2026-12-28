#include "pulsemodel.h"

#include "training.h"

#include <algorithm>
#include <cmath>
#include <iterator>

namespace {
constexpr double usualPower = 100, usualCadence = 80; // the form of the day is the pulse with them
constexpr double lowestCadence = 20; // rpm, below nobody trains
constexpr double limits[][2] = {{0.2, 1}, {0, 0.6}, {0, 0.6}}; // of the slopes: per W, per rpm, per minute

constexpr int valueTime = 10;     // s of the pulse in one value
constexpr int onsetTime = 120;    // s after the first step the pulse jumps, whatever the power
constexpr int longestGap = 5;     // s without values are no pause for a forecast
constexpr double meanTime = 8;    // s, for the pulse of now
constexpr double longestRise = 90; // min, nobody knows how it goes on
// Values follow each other closely and are off in the same direction for a while: each of them counts little
constexpr double noise = 8;       // bpm
constexpr double formOfTheDay = 8;    // bpm from one training to the next
constexpr double otherSlope = 0.05;   // of a slope, the same: people get fitter
constexpr double formChange = 0.15;   // bpm from one value to the next
// How far off a forecast is, before it has learned that. In the simulation (pulseforecasttests.cpp) these are about right
constexpr double steady = 1, drift = 1;       // bpm: at once, and by wandering for a minute (grows like its root)
constexpr double wrong = 0.25, late = 0.35;    // of a change: its size, and what is on its way at the begin and the end
constexpr double learning = 0.01, atFirst = 0.08; // for each value and each time ahead
constexpr double firstTime = 10;              // values, then it is half of that
constexpr double fourOfFive = 1.28;           // times the standard deviation
constexpr int fewest = 30, enough = 60; // values, 5 and 10 minutes
} // namespace

void PulseModel::begin() {
    for (Track &track : m_tracks) {
        track.open[0][0] += formOfTheDay * formOfTheDay;
        for (int i = 1; i < size; i++)
            track.open[i][i] += otherSlope * otherSlope * track.state[i] * track.state[i];
        track.power[0] = track.power[1] = track.cadence[0] = track.cadence[1] = 0;
    }
    m_seconds = 0;
    m_pedaled = m_still = m_going = 0;
    m_sum = 0;
    m_count = m_second = 0;
    m_heart = qQNaN();
    m_follow = 0;
}

void PulseModel::measured(double power, double cadence, double heart) {
    const bool pedals = power > 0 && cadence >= lowestCadence;
    for (Track &track : m_tracks)
        track.feel(pedals ? power : 0, pedals ? cadence : 0);
    if (heart > 0)
        m_heart = qIsFinite(m_heart) ? m_heart + (heart - m_heart) / meanTime : heart;
    m_seconds += pedals;
    m_pedaled = pedals ? m_pedaled + 1 : 0;
    m_still = pedals ? 0 : m_still + 1;
    m_going = m_still < longestGap ? m_going + 1 : 0;
    if (m_pedaled <= onsetTime) {
        m_follow = 0;
        m_sum = 0;
        m_count = m_second = 0;
        return;
    }
    if (heart > 0) {
        m_sum += heart;
        m_count++;
    }
    if (++m_second < valueTime)
        return;
    if (m_count * 2 >= valueTime) {
        m_values++;
        const int counted = m_values - fewest / 2; // before, it only finds the form of the day
        for (Track &track : m_tracks)
            track.learn(m_sum / m_count, qMin(m_seconds / 60, longestRise), counted > 0 ? 1.0 / qMin(counted, 360) : 0);
        std::copy_backward(m_hearts, m_hearts + kept - 1, m_hearts + kept);
        m_hearts[0] = m_heart;
        m_follow = qMin(m_follow + 1, int(kept));
        for (Track &track : m_tracks)
            track.check(m_hearts, m_follow, qMax(learning, atFirst * firstTime / (firstTime + m_checked)));
        m_checked++;
    } else {
        m_follow = 0;
    }
    m_sum = 0;
    m_count = m_second = 0;
}

void PulseModel::learn(const Training &training) {
    int pause = 0;
    const QVector<TrainingInfo::Pause> &pauses = training.info.pauses;
    for (int i = 0; i < qMin(training.power.size(), qMin(training.cadence.size(), training.heart.size())); i++) {
        for (; pause < pauses.size() && pauses.at(pause).second <= i; pause++)
            for (int second = 0; second < qMin(pauses.at(pause).duration, 600); second++) // more changes nothing
                measured(0, 0, qQNaN());
        measured(training.power.at(i), training.cadence.at(i), training.heart.at(i));
    }
}

void PulseModel::Track::feel(double felt, double feltCadence) {
    for (int i = 0; i < 2; i++) {
        power[i] += (felt - power[i]) * 2 / delay;
        cadence[i] += (feltCadence - cadence[i]) * 2 / delay;
        felt = power[i];
        feltCadence = cadence[i];
    }
}

// A Kalman filter
void PulseModel::Track::learn(double heart, double minute, double weight) {
    const double terms[size] = {1, power[1] - usualPower, cadence[1] - usualCadence, minute};
    open[0][0] += formChange * formChange;
    double off = heart, gain[size] = {}, variance = noise * noise;
    for (int i = 0; i < size; i++) {
        off -= terms[i] * state[i];
        for (int k = 0; k < size; k++)
            gain[i] += open[i][k] * terms[k];
        variance += terms[i] * gain[i];
    }
    for (int i = 0; i < size; i++)
        state[i] += gain[i] / variance * off;
    for (int i = 0; i < size; i++)
        for (int k = 0; k <= i; k++)
            open[i][k] = open[k][i] = open[i][k] - gain[i] * gain[k] / variance;
    limit();
    squares += (off * off - squares) * weight;
}

void PulseModel::Track::limit() {
    for (int i = 1; i < size; i++) {
        const double over = state[i] - qBound(limits[i - 1][0], state[i], limits[i - 1][1]);
        if (over == 0)
            continue;
        const double share = over / open[i][i];
        for (int k = 0; k < size; k++) // the others make up for it
            state[k] -= share * open[k][i];
    }
    for (int i = 1; i < size; i++)
        state[i] = qBound(limits[i - 1][0], state[i], limits[i - 1][1]);
}

const PulseModel::Track &PulseModel::best() const {
    if (m_values < enough)
        return m_tracks[usual];
    return *std::min_element(std::begin(m_tracks), std::end(m_tracks),
                             [](const Track &one, const Track &other) { return one.squares < other.squares; });
}

double PulseModel::settles(double power, double cadence) const {
    const Track &track = best();
    return m_heart + (power - track.power[1]) * track.state[1] + (cadence - track.cadence[1]) * track.state[2];
}

double PulseModel::Track::moving(const double (&power)[2], const double (&cadence)[2]) const {
    return (power[0] - power[1]) * state[1] + (cadence[0] - cadence[1]) * state[2];
}

double PulseModel::Track::off(const double (&terms)[size], double before, double after, bool *calmer) const {
    double change = 0, open = 0;
    for (int i = 1; i < size; i++) {
        change += terms[i] * state[i];
        for (int k = 1; k < size; k++)
            open += terms[i] * this->open[i][k] * terms[k];
    }
    const double still = calm * std::sqrt(steady * steady + drift * drift * terms[3]);
    const double byChange = moved * std::sqrt(open + wrong * wrong * change * change + late * late * (before * before + after * after));
    if (calmer)
        *calmer = still > byChange;
    return std::hypot(still, byChange);
}

void PulseModel::Track::check(const double *hearts, int count, double learning) {
    std::copy_backward(said, said + kept - 1, said + kept);
    said[0] = {power[1], cadence[1], moving(power, cadence), {state[0], state[1], state[2], state[3]}};
    for (const int ago : {3, 6, 12, 18}) { // half a minute to 3
        if (ago >= count)
            break;
        const Said &then = said[ago];
        const double terms[size] = {0, power[1] - then.power, cadence[1] - then.cadence, ago * valueTime / 60.0};
        double missed = hearts[0] - hearts[ago];
        for (int i = 1; i < size; i++)
            missed -= terms[i] * then.state[i];
        bool calmer = false;
        const double most = off(terms, then.moving, said[0].moving, &calmer);
        double &width = calmer ? calm : moved;
        // Outside it grows four times as much as it shrinks inside: then 4 of 5 are inside
        width = qBound(0.5, width * (std::abs(missed) > most ? 1 + 4 * learning : 1 - learning), 8.0);
    }
}

PulseModel::Ahead PulseModel::ahead(double power, double cadence, double seconds, double powerError) const {
    if (m_values < fewest || m_going <= onsetTime)
        return {};
    const Track &track = best();
    const double step = 2.0 / track.delay, left = std::pow(1 - step, seconds);
    const auto then = [&](const double (&felt)[2], double to, double (&after)[2]) { // of the felt one, as feel() does it
        after[0] = to + left * (felt[0] - to);
        after[1] = to + left * ((felt[1] - to) + seconds * step * (felt[0] - to));
    };
    double powers[2], cadences[2];
    then(track.power, power, powers);
    then(track.cadence, cadence, cadences);
    const double terms[size] = {0, powers[1] - track.power[1], cadences[1] - track.cadence[1], seconds / 60};
    Ahead ahead;
    ahead.pulse = m_heart;
    for (int i = 1; i < size; i++)
        ahead.pulse += terms[i] * track.state[i];
    ahead.off = std::hypot(track.off(terms, track.moving(track.power, track.cadence), track.moving(powers, cadences)),
                           fourOfFive * powerError * track.state[1] * (1 - left * (1 + seconds * step)));
    return ahead;
}

double PulseModel::powerFor(double pulse, double cadence, bool careful) const {
    const Track &track = best();
    // From the power the pulse has felt: what is not known counts only for the way from there
    const double way = pulse - settles(track.power[1], cadence);
    return track.power[1] + way / (track.state[1] + (careful && way > 0 ? std::sqrt(track.open[1][1]) : 0));
}

double PulseModel::powerOfCadence(double faster, bool careful) const {
    const Track &track = best();
    return faster * (careful ? qMax(0.0, track.state[2] - std::sqrt(track.open[2][2])) : track.state[2]) / track.state[1];
}

double PulseModel::predicted(double power, double cadence, double minute) const {
    const Track &track = best();
    return track.state[0] + (power - usualPower) * track.state[1] + (cadence - usualCadence) * track.state[2] +
           qMin(minute, longestRise) * track.state[3];
}

double PulseModel::error() const { return m_values < fewest ? qQNaN() : std::sqrt(best().squares); }

bool PulseModel::sure() const { return m_values >= enough && std::sqrt(best().open[1][1]) <= best().state[1] * 0.2; }
