#include "beattracker.h"

#include <algorithm>
#include <cmath>
#include <numeric>

namespace {

constexpr double pi = 3.14159265358979323846;
constexpr double slowest = 60, fastest = 185; // bpm. Every other beat fits as half or double of one in between
constexpr double lookEvery = 0.5;             // s
constexpr double longestGap = 0.12;           // s, a change over a longer one says nothing about the beat
constexpr double silence = 0.0003;            // effective value of a frame, -70 dB. Quiet music at a phone is louder
constexpr double silentAfter = 3;             // s
constexpr int longestFrame = 1024;            // samples, the sound of the phone comes in pieces of so many
constexpr int bands = 20;
constexpr int bassBands = 4;
constexpr double sameBeat = 0.03;    // octaves, two results less apart are the same
constexpr double otherBeat = 0.05;   // octaves
// How well a beat fits, see fit(): music with drums has 0.3 to 0.8, a break without them 0.15 to 0.4, speech and noise up
// to 0.2 at the beat that fits them best, but less than 0.1 at the one of the music before them
constexpr double noFit = 0.1, clearFit = 0.46;
constexpr double stillFits = 0.15, fitsAgain = 0.2; // the second for one that got lost
constexpr double anotherFits = 0.35;                 // for one instead of the last
constexpr double remembered = 30; // s, for so long a beat that got lost comes back at once

void fft(std::vector<std::complex<float>> &values) {
    const size_t count = values.size();
    for (size_t i = 1, j = 0; i < count; i++) {
        size_t bit = count >> 1;
        for (; j & bit; bit >>= 1)
            j ^= bit;
        j ^= bit;
        if (i < j)
            std::swap(values[i], values[j]);
    }
    for (size_t length = 2; length <= count; length *= 2) {
        const std::complex<float> turn = std::polar(1.0f, float(-2 * pi / length));
        for (size_t i = 0; i < count; i += length) {
            std::complex<float> factor = 1;
            for (size_t j = i; j < i + length / 2; j++, factor *= turn) {
                const std::complex<float> even = values[j], odd = values[j + length / 2] * factor;
                values[j] = even + odd;
                values[j + length / 2] = even - odd;
            }
        }
    }
}

/** Between two entries. */
double at(const std::vector<double> &values, double position) {
    const size_t i = size_t(position);
    if (i + 1 >= values.size())
        return 0;
    const double part = position - i;
    return values[i] * (1 - part) + values[i + 1] * part;
}

/** From one beat to another, -0.5 to 0.5. Counted twice or half as fast it is the same one. */
double octavesBetween(double bpm, double other) {
    const double octaves = std::log2(bpm / other);
    return octaves - std::round(octaves);
}

/** The peaks above the mean around them, a little smoothed: a beat is never exactly on time. */
std::vector<double> peaks(const std::vector<double> &values) {
    const int count = int(values.size()), around = 30;
    std::vector<double> sums(count + 1), result(count);
    std::partial_sum(values.begin(), values.end(), sums.begin() + 1);
    for (int i = 0; i < count; i++) {
        const int from = std::max(0, i - around), to = std::min(count, i + around + 1);
        const auto value = [&](int j) { return values[std::min(std::max(j, 0), count - 1)]; };
        const double smooth = (value(i - 2) + 2 * value(i - 1) + 3 * value(i) + 2 * value(i + 1) + value(i + 2)) / 9;
        result[i] = std::max(0.0, smooth - (sums[to] - sums[from]) / (to - from));
    }
    return result;
}

} // namespace

void BeatTracker::setRate(double rate) {
    clear();
    m_rate = rate;
    m_size = 256;
    while (m_size < longestFrame && m_size * 1.5 < 0.023 * rate)
        m_size *= 2;
    m_window.resize(m_size);
    for (int i = 0; i < m_size; i++)
        m_window[i] = float(0.5 - 0.5 * std::cos(2 * pi * (i + 0.5) / m_size));
    // From 40 Hz to 10 kHz, each as wide as the ear hears it. Low ones share a frequency else
    m_band.assign(m_size / 2, -1);
    for (int i = 1; i < m_size / 2; i++) {
        const double frequency = i * rate / m_size;
        if (frequency <= 10000)
            m_band[i] = std::min(bands - 1, int(bands * std::log(1 + frequency / 200) / std::log(1 + 10000 / 200.0)));
    }
}

void BeatTracker::add(const float *samples, int count, double rate, double time) {
    if (count <= 0 || rate <= 0)
        return;
    if (rate != m_rate)
        setRate(rate);
    const double expected = m_begin + m_samples.size() / rate;
    if (m_samples.empty() || std::abs(time - expected) > 0.005) {
        m_samples.clear();
        m_begin = time;
    }
    m_samples.insert(m_samples.end(), samples, samples + count);

    const double step = rate / cellsPerSecond;
    double from = 0;
    for (; from + m_size <= m_samples.size(); from += step)
        analyseFrame(m_samples.data() + size_t(from), m_begin + (from + m_size / 2) / rate);
    const size_t done = std::min(size_t(from), m_samples.size());
    m_samples.erase(m_samples.begin(), m_samples.begin() + long(done));
    m_begin += done / rate;
}

void BeatTracker::analyseFrame(const float *samples, double time) {
    if (time <= m_last)
        return;
    std::vector<std::complex<float>> values(m_size);
    double energy = 0;
    for (int i = 0; i < m_size; i++) {
        values[i] = samples[i] * m_window[i];
        energy += samples[i] * samples[i];
    }
    fft(values);
    std::vector<double> levels(bands);
    for (int i = 0; i < m_size / 2; i++)
        if (m_band[i] >= 0)
            levels[m_band[i]] += std::norm(values[i]);
    double loudness = 0;
    for (double &level : levels) {
        level = std::sqrt(level);
        loudness += level / bands;
    }

    const double passed = time - m_last;
    const bool first = m_last < 0 || passed > 2;
    m_loudness = first ? loudness : m_loudness + (loudness - m_loudness) * (1 - std::exp(-passed / 3));
    // In steps as the ear hears them. What is far below the rest does not count, so that the volume does not matter
    for (double &level : levels)
        level = std::log(level + 0.1 * m_loudness + 1e-6);
    if (first || std::sqrt(energy / m_size) > silence)
        m_heard = time;

    if (first) {
        m_filled = 0;
        m_sureAt = -1e9;
        m_found.clear();
        m_beat = MusicalBeat();
        std::fill(m_change.begin(), m_change.end(), 0);
        std::fill(m_bass.begin(), m_bass.end(), 0);
        m_cell = (long long)(std::floor(time * cellsPerSecond));
        m_untilNext = 3 * cellsPerSecond;
    } else {
        double change = 0, bass = 0;
        for (int i = 0; i < bands; i++) {
            const double rise = std::max(0.0, levels[i] - m_levels[i]);
            change += rise;
            if (i < bassBands)
                bass += rise;
        }
        const long long cell = (long long)(std::floor(time * cellsPerSecond));
        const long long before = m_cell;
        advanceTo(cell);
        if (passed <= longestGap) {
            // It happened anywhere between the two frames
            const int share = int(std::max(1LL, cell - before));
            for (int i = 0; i < share; i++) {
                m_change[cells - 1 - i] += change / share;
                m_bass[cells - 1 - i] += bass / share;
            }
        }
    }
    m_levels = levels;
    m_last = time;
    if (m_untilNext <= 0) {
        m_untilNext = int(lookEvery * cellsPerSecond);
        findBeat();
    }
}

void BeatTracker::advanceTo(long long cell) {
    const int steps = int(std::min<long long>(cells, cell - m_cell));
    if (steps <= 0)
        return;
    for (std::vector<double> *values : {&m_change, &m_bass}) {
        std::move(values->begin() + steps, values->end(), values->begin());
        std::fill(values->end() - steps, values->end(), 0);
    }
    m_cell = cell;
    m_filled = std::min(cells, m_filled + steps);
    m_untilNext -= steps;
}

void BeatTracker::findBeat() {
    if (m_last - m_heard > silentAfter) {
        m_sureAt = -1e9;
        m_found.clear();
        m_beat = MusicalBeat();
        return;
    }
    // How similar the sound is to itself some time before. Regular beats show at each multiple of their distance
    std::vector<double> values = peaks(std::vector<double>(m_change.end() - m_filled, m_change.end()));
    const double mean = std::accumulate(values.begin(), values.end(), 0.0) / m_filled;
    for (int i = 0; i < m_filled; i++)
        values[i] = (values[i] - mean) * std::min(1.0, 0.3 + 1.4 * i / m_filled); // the last seconds count more
    const int longest = std::min(m_filled * 3 / 4, 60 * 4 * cellsPerSecond / int(slowest) + 2);
    std::vector<double> similar(longest);
    for (int lag = 0; lag < longest; lag++) {
        double sum = 0;
        for (int i = lag; i < m_filled; i++)
            sum += values[i] * values[i - lag];
        similar[lag] = sum / std::max(m_filled - lag, cells * 2 / 5); // after few seconds much is similar by chance
    }
    if (similar[0] <= 0)
        return;
    // The sound comes again after a half, one, two, four and eight beats, that is how bars are made. A figure of three or
    // six sixteenths comes again as well, and without drums louder than the beat, but not with the bar
    const auto fit = [&](double bpm) {
        if (bpm < slowest * 0.98 || bpm > fastest * 1.02)
            return 0.0;
        const double period = 60.0 * cellsPerSecond / bpm;
        constexpr double half = 0.7, bar = 1.5;
        double sum = half * at(similar, period / 2), weights = half;
        for (int beats = 1; beats <= 8 && beats * period < longest - 1; beats *= 2) {
            const double weight = beats == 4 ? bar : 1;
            sum += weight * at(similar, beats * period);
            weights += weight;
        }
        // Between two beats something may be missing, but nothing speaks against them. Else it is another beat
        return (sum / weights + std::min(0.0, at(similar, period / 2))) / similar[0];
    };
    const auto fitInAnyCount = [&](double bpm) { return std::max(fit(bpm), std::max(fit(bpm / 2), fit(bpm * 2))); };
    const auto best = [](double from, double to, const auto &value) {
        double result = from, highest = value(from);
        for (double bpm = from; bpm <= to; bpm *= 1.001) {
            const double one = value(bpm);
            if (one > highest) {
                highest = one;
                result = bpm;
            }
        }
        return result;
    };
    const double found = best(slowest, fastest, [&](double bpm) {
        const double octaves = std::log2(bpm / 120);
        return fit(bpm) * std::exp(-0.5 * octaves * octaves / 1.5);
    });

    // Once it is sure it keeps the beat and how it is counted, as long as that still fits. Another one has to fit better,
    // and for some time unless it fits a lot better: a break may sound like another beat
    double bpm = found;
    bool holds = false, doubtful = false;
    if (m_last - m_sureAt < remembered) {
        const double before = best(m_sureBpm * 0.99, m_sureBpm * 1.01, fit), fits = fitInAnyCount(before);
        const bool other = std::abs(octavesBetween(found, before)) > otherBeat;
        const bool again = other && m_others > 0 && std::abs(octavesBetween(found, m_found.back())) <= otherBeat;
        m_others = again ? m_others + 1 : other ? 1 : 0;
        const double enough = m_beat.confidence >= sure ? stillFits : fitsAgain, better = fit(found);
        const bool stays = fits > enough && (!other || fits >= better || (fits > 0.8 * better && m_others < 3));
        if (!other || stays)
            bpm = before;
        holds = stays;
        doubtful = other && !stays && fits > 0.03 && better < anotherFits; // the song before may still be there
    }

    m_found.push_back(found);
    if (m_found.size() > 8)
        m_found.erase(m_found.begin());
    int agreeing = 0;
    double sum = 0; // octaves
    for (const double one : m_found) {
        const double octaves = octavesBetween(one, bpm);
        if (std::abs(octaves) < sameBeat) {
            agreeing++;
            sum += octaves;
        }
    }
    // Another beat that fits nearly as well makes the result doubtful
    double rival = 0;
    for (double other = slowest; other <= fastest; other *= 1.01)
        if (std::abs(octavesBetween(other, bpm)) > 0.08)
            rival = std::max(rival, fit(other));
    const double fits = fitInAnyCount(bpm);
    MusicalBeat beat;
    if (fits > 0) {
        beat.confidence = std::min(1.0, std::max(0.0, (fits - noFit) / (clearFit - noFit))) *
                          std::min(1.0, std::max(0.0, 4 * (1 - rival / fits))) * agreeing / 8;
        beat.bpm = agreeing > 0 ? bpm * std::exp2(sum / agreeing) : bpm;
        beat.time = findTime(60 / beat.bpm);
    }
    if (holds)
        beat.confidence = std::max(beat.confidence, sure);
    else if (doubtful)
        beat.confidence /= 2;
    m_beat = beat;
    if (beat.confidence >= sure) {
        m_sureBpm = beat.bpm;
        m_sureAt = m_last;
    }
}

/** The bass says which of the beats is meant and not the one in between. What it said before counts, a bass between the
    beats does not make it jump. */
double BeatTracker::findTime(double period) const {
    std::vector<double> values(cells);
    const std::vector<double> all = peaks(m_change), bass = peaks(m_bass);
    for (int i = 0; i < cells; i++)
        values[i] = all[i] + 2 * bass[i];
    const double step = period * cellsPerSecond;
    const int beats = std::min(int(m_filled / step), int(5 / period));
    // Where the beats of the last result go on
    const bool known = m_beat.confidence >= sure;
    const double expected = known ? m_cell - 0.5 - m_beat.time * cellsPerSecond : 0;
    double best = 0, highest = -1;
    for (double shift = 0; shift < step; shift += 0.5) {
        double sum = 0;
        for (int i = 0; i < beats; i++)
            sum += at(values, std::max(0.0, cells - 2 - shift - i * step));
        if (known && std::abs(std::remainder(shift - expected, step)) < 0.1 * step)
            sum *= 1.3;
        if (sum > highest) {
            highest = sum;
            best = shift;
        }
    }
    return (m_cell - 1 - best + 0.5) / cellsPerSecond;
}
