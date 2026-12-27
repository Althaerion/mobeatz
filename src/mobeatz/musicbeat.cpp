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
constexpr double usualCadence = 80;  // as long as nobody pedals

/** A beat counted twice or half as fast is the same music. */
bool isOther(double bpm, double reference) {
    const double octaves = std::log2(bpm / reference);
    return std::abs(octaves - std::round(octaves)) > std::log2(1 + clearChange);
}

QVector<double> cadencesFor(double bpm) {
    QVector<double> fitting;
    for (const double cadence : {bpm / 2, bpm, bpm * 2})
        if (cadence > MusicBeat::lowestCadence - tolerance && cadence < MusicBeat::highestCadence + tolerance)
            fitting.append(cadence);
    return fitting;
}

} // namespace

double MusicBeat::clock() {
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

MusicBeat::MusicBeat(QObject *parent)
    : QObject(parent), m_microphone(AndroidSoundInput::microphone()), m_phoneSound(AndroidSoundInput::phoneSound()),
      m_offered(AppFunctions::isOn(function)), m_bpm(qQNaN()), m_reference(qQNaN()) {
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
    m_bpm = qQNaN();
    m_cadences.clear();
    m_beatTimer.stop();
}

void MusicBeat::chooseCadence(bool fast) {
    if (m_cadences.size() < 2)
        return;
    m_fast = fast;
    m_chosen = true;
    m_reference = m_bpm;
    emit changed();
}

void MusicBeat::take(const MusicalBeat &found) {
    m_found = found;
    if (found.confidence >= BeatTracker::sure) {
        m_bpm = found.bpm;
        m_beatTime = found.time;
        m_sureAt = m_clock();
        if (!qIsFinite(m_reference) || isOther(m_bpm, m_reference)) {
            m_reference = m_bpm;
            m_chosen = false;
        }
        m_cadences = cadencesFor(m_bpm);
    } else if (listening() && m_clock() - m_sureAt > keepTime) {
        m_bpm = qQNaN();
        m_cadences.clear();
    }
    planBeat();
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

    readObstacle();
    const bool wasListening = listening(), wasFast = m_fast;
    if (wasListening)
        readSound(appVisible);

    const double cadence = device && live.running() ? device->currentCadence().value() : 0;
    if (!m_chosen && m_cadences.size() == 2) {
        const double wanted = cadence > 0 ? cadence : usualCadence;
        m_fast = std::abs(m_cadences.last() - wanted) <= std::abs(m_cadences.first() - wanted);
        m_chosen = cadence > 0;
    }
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
    if (!qIsFinite(m_bpm) || passed > timeTrue)
        return qQNaN();
    const double beats = passed * m_bpm / 60;
    return beats - std::floor(beats);
}

void MusicBeat::planBeat() {
    const double now = m_clock(), period = 60 / m_bpm, phase = this->phase();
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
