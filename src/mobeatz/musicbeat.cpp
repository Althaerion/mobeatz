#include "musicbeat.h"

#include "androidsoundinput.h"
#include "appfunctions.h"
#include "livestate.h"
#include "qfit.h"

#include <QMetaMethod>
#include <chrono>
#include <cmath>

namespace {

const QString function = QStringLiteral("musicBeat");
constexpr double clearChange = 0.04; // part of the beat, more is another song
constexpr double tolerance = 0.4;    // rpm, at the ends of the range the beat is never exact
constexpr double settled = 5;        // s, then the pedals go with the other count and are not only on their way

/** A beat counted twice or half as fast is the same music. */
bool isOther(double bpm, double reference) {
    const double octaves = std::log2(bpm / reference);
    return std::abs(octaves - std::round(octaves)) > std::log2(1 + clearChange);
}

} // namespace

double MusicBeat::clock() {
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

MusicBeat::MusicBeat(QObject *parent)
    : QObject(parent), m_microphone(AndroidSoundInput::microphone()), m_phoneSound(AndroidSoundInput::phoneSound()),
      m_offered(AppFunctions::isOn(function)), m_beatTime(qQNaN()), m_reference(qQNaN()), m_otherSince(qQNaN()) {
    m_beatTimer.setSingleShot(true);
    m_beatTimer.setTimerType(Qt::PreciseTimer);
    connect(&m_beatTimer, &QTimer::timeout, this, [this] {
        m_nextBeat = qMin(m_nextBeat, m_clock()); // the timer may be a little early: this beat is said
        emit beat();
        planBeat();
    });
}

MusicBeat::~MusicBeat() {
    m_microphone->stop();
    m_phoneSound->stop();
}

void MusicBeat::setMicrophone(SoundInput *input) {
    m_microphone->stop();
    m_microphone.reset(input);
}

void MusicBeat::setPhoneSound(SoundInput *input) {
    m_phoneSound->stop();
    m_phoneSound.reset(input);
}

QVariantList MusicBeat::cadences() const {
    QVariantList list;
    for (const double cadence : m_cadences)
        list.append(cadence);
    return list;
}

double MusicBeat::cadence() const {
    return m_cadences.isEmpty() ? qQNaN() : m_fast ? m_cadences.last() : m_cadences.first();
}

/** The slowest first. */
QVector<double> MusicBeat::cadencesFor(double bpm) const {
    const double lowest = lowestCadence - tolerance, highest = (m_bike ? highestOnBike : highestCadence) + tolerance;
    QVector<double> fitting;
    if (!qIsFinite(bpm) || bpm <= 0)
        return fitting;
    while (bpm / 2 > lowest)
        bpm /= 2;
    while (bpm <= lowest)
        bpm *= 2;
    for (; bpm < highest; bpm *= 2)
        fitting.append(bpm);
    return fitting;
}

double MusicBeat::foundBpm() const {
    const QVector<double> cadences = cadencesFor(m_found.bpm);
    return cadences.isEmpty() ? qQNaN() : m_fast ? cadences.last() : cadences.first();
}

void MusicBeat::setPageOpen(bool open) {
    if (open == m_pageOpen)
        return;
    m_pageOpen = open;
    m_notice.clear();
    if (!open && listening() && !m_listensInTraining)
        endListening({});
    readObstacle();
    emit changed();
}

void MusicBeat::tap() {
    if (!m_offered || m_source != Taps)
        return;
    m_taps.tap(m_clock());
    take(m_taps.beat());
    emit changed();
}

void MusicBeat::useMicrophone() {
    if (m_obstacle.isEmpty())
        listen(Microphone);
}

void MusicBeat::usePhoneSound() {
    if (phoneSoundOffered())
        listen(PhoneSound);
}

void MusicBeat::listen(Source source) {
    if (!m_offered || m_source == source)
        return;
    endListening({});
    m_source = source;
    m_listensInTraining = inTraining();
    m_pedalledAt = m_clock();
    SoundInput &input = source == Microphone ? *m_microphone : *m_phoneSound;
    input.start(m_listensInTraining);
    m_asking = input.state() == SoundInput::Asking;
    emit changed();
}

void MusicBeat::useTaps() {
    if (m_source == Taps)
        return;
    endListening({});
    emit changed();
}

void MusicBeat::endListening(const QString &notice) {
    m_microphone->stop();
    m_phoneSound->stop();
    m_source = Taps;
    m_asking = false;
    m_notice = notice;
    forget();
}

/** Another source may hear other music. */
void MusicBeat::forget() {
    m_tracker.clear();
    m_taps = TappedBeat();
    m_found = MusicalBeat();
    m_beatTime = qQNaN();
    m_cadences.clear();
    m_beatTimer.stop();
}

void MusicBeat::chooseCadence(bool fast) {
    if (m_cadences.size() < 2)
        return;
    m_fast = fast;
    m_byPerson = true;
    m_reference = cadence();
    planBeat();
    emit changed();
}

void MusicBeat::take(const MusicalBeat &found) {
    m_found = found;
    if (found.confidence >= BeatTracker::sure) {
        m_sureAt = m_clock();
        if (!qIsFinite(m_reference) || isOther(found.bpm, m_reference)) {
            m_reference = found.bpm;
            m_chosen = m_byPerson = false;
        }
        m_cadences = cadencesFor(found.bpm);
        followPedals();
        // Of the beats that were found, one that goes on where the person pedals: maybe only each second one counts
        const double period = 60 / found.bpm;
        const double off = qIsFinite(m_beatTime) ? std::remainder(m_beatTime - found.time, 60 / cadence()) : 0;
        m_beatTime = found.time + std::round(off / period) * period;
    } else if (listening() && m_clock() - m_sureAt > keepTime) {
        m_cadences.clear();
    }
    planBeat();
}

/** Slow or fast, unless the person has chosen. */
void MusicBeat::followPedals() {
    if (m_byPerson || m_cadences.size() < 2)
        return;
    // 0 as the slow one, 1 as the fast one. In between it is in doubt
    const double place = m_pedals > 0 ? std::log2(m_pedals / m_cadences.first()) : 0;
    if (!m_chosen) {
        m_fast = place > 0.55;
        m_chosen = m_pedals > 0;
        m_otherSince = qQNaN();
        return;
    }
    if (m_pedals <= 0 || (m_fast ? place > 0.25 : place < 0.75)) {
        m_otherSince = qQNaN();
    } else if (!qIsFinite(m_otherSince)) {
        m_otherSince = m_clock();
    } else if (m_clock() - m_otherSince >= settled) {
        m_fast = !m_fast;
        m_otherSince = qQNaN();
    }
}

void MusicBeat::update(const LiveState &live, bluetoothdevice *device, bool appVisible) {
    const bool offered = AppFunctions::isOn(function);
    if (!offered) {
        if (!m_offered)
            return;
        endListening({});
        m_reference = qQNaN();
        m_offered = false;
        emit changed();
        return;
    }
    m_offered = true;

    if (live.running() && !m_running)
        m_finished = false;
    m_running = live.running();
    m_begun = live.seconds() > 0;
    if (device)
        m_bike = device->deviceType() == BIKE;
    if (m_running && qfit::isMoving(device->deviceType(), device->currentSpeed().value(),
                                    device->currentCadence().value(), device->wattsMetric().value()))
        m_pedalledAt = m_clock();

    m_pedals = device && m_running ? device->currentCadence().value() : 0;

    readObstacle();
    const bool wasListening = listening(), wasFast = m_fast;
    if (wasListening)
        readSound(appVisible);

    followPedals();
    if (m_pageOpen || wasListening || m_fast != wasFast)
        emit changed();
}

void MusicBeat::readObstacle() {
    m_obstacle.clear();
    if (inTraining() && !m_bike)
        m_obstacle = QStringLiteral("Im Training gibt es das Mikrofon nur beim Cycling.");
    else if (m_pageOpen || m_source == Microphone)
        m_obstacle = m_microphone->obstacle();
}

void MusicBeat::readSound(bool appVisible) {
    if (m_source == Microphone && !m_obstacle.isEmpty()) {
        endListening(QStringLiteral("Das Mikrofon ist aus. ") + m_obstacle);
        return;
    }
    if (m_listensInTraining ? !inTraining() || m_clock() - m_pedalledAt > longestBreak : !m_pageOpen || (!appVisible && !m_asking)) {
        endListening({});
        return;
    }
    SoundInput &input = m_source == Microphone ? *m_microphone : *m_phoneSound;
    if (!m_listensInTraining && inTraining() && !m_asking) { // it has begun with the page open and takes it along
        m_listensInTraining = true;
        input.start(true);
    }
    const SoundInput::State state = input.state();
    m_asking = state == SoundInput::Asking;
    if (state == SoundInput::Failed || state == SoundInput::Off) {
        endListening(input.problem());
        return;
    }
    m_notice = input.problem();
    for (const SoundPiece &piece : input.read())
        m_tracker.add(piece.samples.data(), int(piece.samples.size()), piece.rate, piece.time);
    if (state == SoundInput::On)
        take(m_tracker.beat());
}

void MusicBeat::trainingFinished() {
    m_finished = true;
    if (listening() && m_listensInTraining) {
        endListening({});
        emit changed();
    }
}

double MusicBeat::phase() const {
    const double passed = m_clock() - m_beatTime;
    if (m_cadences.isEmpty() || passed > timeTrue)
        return qQNaN();
    const double beats = passed * cadence() / 60;
    return beats - std::floor(beats);
}

void MusicBeat::planBeat() {
    const double now = m_clock(), period = 60 / cadence(), phase = this->phase();
    if (!qIsFinite(phase) || !isSignalConnected(QMetaMethod::fromSignal(&MusicBeat::beat))) {
        m_beatTimer.stop();
        return;
    }
    double next = now + (1 - phase) * period;
    // The last one came a little early, or the time was corrected meanwhile
    if (next - m_nextBeat < period / 2 && m_nextBeat <= now)
        next += period;
    m_nextBeat = next;
    m_beatTimer.start(qMax(0, qRound((next - now) * 1000)));
}
