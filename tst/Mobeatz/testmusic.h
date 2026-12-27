#ifndef MOBEATZ_TESTMUSIC_H
#define MOBEATZ_TESTMUSIC_H

#include <algorithm>
#include <cmath>
#include <random>
#include <vector>

/** Sounds made up for the tests of the beat: music with a known beat, noise and something like speech. */
class TestMusic {
  public:
    enum Style { FourOnTheFloor, Rock, Ballad, Hardstyle };
    /** A bar: how loud each of its sixteenths is, 0 to 9. Null for silence. */
    struct Bar {
        const char *kick, *snare, *hat, *openHat, *bass, *melody;
        float chords; ///< that sound on, 0 to 1
        float volume = 0.3f;
    };
    static constexpr int rate = 44100;
    static constexpr double pi = 3.14159265358979323846;

    explicit TestMusic(unsigned seed = 1) : m_random(seed) {}

    std::vector<float> samples;
    std::vector<double> beats; ///< The time of each beat of the music in s

    /** The effective value of all there is. */
    float loudness() const {
        double sum = 0;
        for (const float sample : samples)
            sum += sample * sample;
        return float(std::sqrt(sum / samples.size()));
    }
    double seconds() const { return samples.size() / double(rate); }

    /** Adds music at the end. */
    TestMusic &play(Style style, double bpm, double seconds, float volume = 0.3f) {
        const double begin = this->seconds(), step = 60 / bpm / 2; // eighths
        const size_t from = samples.size();
        samples.resize(from + size_t(seconds * rate));
        for (int i = 0; i * step < seconds; i++) {
            const double time = begin + i * step;
            const int eighth = i % 8;
            if (i % 2 == 0)
                beats.push_back(time);
            switch (style) {
            case FourOnTheFloor:
                eighth % 2 == 0 ? kick(time, volume) : hat(time, volume * 0.4f);
                if (eighth % 4 == 2)
                    snare(time, volume * 0.5f);
                break;
            case Rock:
                hat(time, volume * 0.3f);
                if (eighth == 0 || eighth == 4 || eighth == 5)
                    kick(time, volume);
                if (eighth == 2 || eighth == 6)
                    snare(time, volume * 0.8f);
                break;
            case Ballad:
                if (eighth % 2 == 0)
                    hat(time, volume * 0.3f);
                if (eighth == 0)
                    kick(time, volume * 0.8f);
                if (eighth == 4)
                    snare(time, volume * 0.6f);
                break;
            case Hardstyle:
                if (eighth % 2 == 0)
                    kick(time, volume, 4);
                else
                    tone(time, step * 0.8, 55, volume * 0.7f);
                break;
            }
            if (eighth == 0) { // a chord for each bar, it sounds on
                static const double roots[] = {220, 174.6, 261.6, 196};
                const double root = roots[i / 8 % 4];
                for (const double interval : {1.0, 1.26, 1.5})
                    tone(time, step * 8, root * interval, volume * 0.12f);
            }
        }
        samples.resize(from + size_t(seconds * rate));
        while (!beats.empty() && beats.back() >= this->seconds())
            beats.pop_back();
        return *this;
    }
    /** Adds the same bar some times at the end, with a chord for each and a melody that changes. */
    TestMusic &bars(int count, double bpm, const Bar &bar) {
        const double begin = seconds(), step = 60 / bpm / 4;
        samples.resize(size_t(std::lround((begin + count * 16 * step) * rate)));
        for (int i = 0; i < count * 16; i++) {
            const double time = begin + i * step;
            const auto volume = [&](const char *part) { return part ? (part[i % 16] - '0') / 9.0f * bar.volume : 0; };
            if (i % 4 == 0)
                beats.push_back(time);
            static const double roots[] = {220, 174.6, 261.6, 196}, scale[] = {1, 1.19, 1.335, 1.5, 1.78};
            const double root = roots[i / 16 % 4];
            if (volume(bar.kick) > 0)
                kick(time, volume(bar.kick));
            if (volume(bar.snare) > 0)
                snare(time, volume(bar.snare) * 0.8f);
            if (volume(bar.hat) > 0)
                hat(time, volume(bar.hat) * 0.5f);
            if (volume(bar.openHat) > 0)
                burst(time, 0.2, volume(bar.openHat) * 0.6f, 14, false);
            if (volume(bar.bass) > 0)
                tone(time, step * 1.6, root / 4, volume(bar.bass) * 0.5f);
            if (volume(bar.melody) > 0)
                tone(time, step * 1.8, root * 2 * scale[m_random() % 5], volume(bar.melody) * 0.35f);
            for (const double interval : {1.0, 1.26, 1.5})
                if (i % 16 == 0 && bar.chords > 0)
                    swell(time, step * 16, root * interval, bar.volume * bar.chords * 0.2f);
        }
        return *this;
    }
    TestMusic &silence(double seconds) {
        samples.resize(samples.size() + size_t(seconds * rate));
        return *this;
    }
    /** Over all there is: hiss, and a rumble as of fans and bikes. Volume as the effective value. */
    TestMusic &addNoise(float volume) {
        std::normal_distribution<float> normal;
        float rumble = 0;
        for (float &sample : samples) {
            const float white = normal(m_random);
            rumble = 0.98f * rumble + 0.2f * white;
            sample += volume * 0.7f * (white + rumble);
        }
        return *this;
    }
    /** Over all there is: somebody talks. Syllables of uneven length and pitch, with breaks between the words. */
    TestMusic &addSpeech(float volume) {
        std::uniform_real_distribution<double> uniform(0, 1);
        double time = 0.1;
        while (time < seconds()) {
            const int syllables = 1 + int(uniform(m_random) * 4);
            for (int i = 0; i < syllables; i++) {
                const double length = 0.09 + 0.2 * uniform(m_random), pitch = 100 + 60 * uniform(m_random);
                const double formant = 400 + 1600 * uniform(m_random);
                if (uniform(m_random) < 0.5)
                    burst(time, 0.05 + 0.05 * uniform(m_random), volume * 0.5f, 60, false); // s, t, f
                for (int harmonic = 1; harmonic * pitch < 3500; harmonic++) {
                    const double distance = (harmonic * pitch - formant) / 500;
                    const float part = float(volume * (0.15 + std::exp(-distance * distance)));
                    swell(time + 0.03, length, harmonic * pitch, part * 0.5f);
                }
                time += length + 0.02 + 0.06 * uniform(m_random);
            }
            time += 0.05 + 0.6 * uniform(m_random) * uniform(m_random);
        }
        return *this;
    }
    /** The sound of a hall, as a phone hears it: echoes for half a second and hardly any bass. */
    TestMusic &throughRoom() {
        const std::vector<float> dry = samples;
        std::uniform_real_distribution<double> uniform(0, 1);
        for (int echo = 0; echo < 40; echo++) {
            const double delay = 0.008 + 0.5 * uniform(m_random);
            const float part = float(0.4 * std::exp(-delay / 0.15) * (uniform(m_random) < 0.5 ? -1 : 1));
            for (size_t i = size_t(delay * rate), j = 0; i < samples.size(); i++, j++)
                samples[i] += part * dry[j];
        }
        float low = 0;
        const float share = float(1 - std::exp(-2 * pi * 150 / rate));
        for (float &sample : samples) {
            low += share * (sample - low);
            sample = 0.3f * (sample - low);
        }
        return *this;
    }

  private:
    void tone(double time, double length, double frequency, float volume) {
        each(time, length, [=](double t) {
            return volume * float(std::sin(2 * pi * frequency * t) * std::min(1.0, t / 0.01) * std::min(1.0, (length - t) / 0.02));
        });
    }
    void swell(double time, double length, double frequency, float volume) {
        each(time, length, [=](double t) { return volume * float(std::sin(2 * pi * frequency * t) * std::sin(pi * t / length)); });
    }
    void kick(double time, float volume, float drive = 1) {
        each(time, 0.25, [=](double t) {
            const double phase = 2 * pi * (50 * t + 5 * (1 - std::exp(-t / 0.03)));
            return volume * float(std::tanh(drive * 1.5 * std::sin(phase) * std::exp(-t / 0.1)));
        });
    }
    void snare(double time, float volume) {
        burst(time, 0.15, volume, 20, true);
        each(time, 0.1, [=](double t) { return volume * 0.5f * float(std::sin(2 * pi * 190 * t) * std::exp(-t / 0.04)); });
    }
    void hat(double time, float volume) { burst(time, 0.04, volume, 90, false); }
    /** Noise that fades by decay per s. Without its low part it hisses. */
    void burst(double time, double length, float volume, double decay, bool low) {
        std::uniform_real_distribution<float> uniform(-1, 1);
        float before = 0;
        each(time, length, [&](double t) {
            const float white = uniform(m_random), sound = low ? white : (white - before) / 2;
            before = white;
            return volume * sound * float(std::exp(-t * decay));
        });
    }
    template <class Sound> void each(double time, double length, Sound sound) {
        const size_t from = size_t(time * rate), to = std::min(samples.size(), size_t((time + length) * rate));
        for (size_t i = from; i < to; i++)
            samples[i] += sound((i - from) / double(rate));
    }

    std::mt19937 m_random;
};

#endif // MOBEATZ_TESTMUSIC_H
