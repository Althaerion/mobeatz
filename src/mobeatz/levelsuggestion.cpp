#include "levelsuggestion.h"

#include "appfunctions.h"
#include "devices/bluetoothdevice.h"
#include "livestate.h"

#include <cmath>

namespace {
constexpr double lowestCadence = 20; // rpm, below nobody trains
constexpr int cadenceSeconds = 5;    // the cadence of now is a mean over them
constexpr qint64 storeTime = 60000;  // ms
constexpr int comparedSeconds = 10;  // the bike of today with what is remembered
constexpr double unknownShare = 0.1; // until then: bikes of one model differ by up to 10 % (manual of the ICG IC5)
constexpr double largestDrift = 0.2; // more than that is another model with the same name
constexpr double sureEnough = 0.93;  // confidence, below it says "etwa"
constexpr double noBetter = 0.02;    // of the target: a level that is so little better is no reason for another suggestion
} // namespace

QString LevelSuggestion::text() const {
    if (m_state == Off)
        return QString();
    if (m_state == Learning)
        return QStringLiteral("Stufe, lernt noch");
    const int missing = m_targetLevel - m_level;
    return (m_confidence < sureEnough ? QStringLiteral("Zielstufe etwa %1, ") : QStringLiteral("Zielstufe %1, ")).arg(m_targetLevel) +
           (missing == 0 ? QStringLiteral("passt")
                         : (missing > 0 ? QStringLiteral("noch +%1") : QStringLiteral("noch −%1")).arg(qAbs(missing)));
}

void LevelSuggestion::update(const LiveState &live, bluetoothdevice *device, qint64 now) {
    const State state = m_state;
    const int level = m_level, targetLevel = m_targetLevel;
    const double confidence = m_confidence, cadence = m_cadence;
    const bool fromMusic = m_fromMusic;

    const bool usable = AppFunctions::isOn(QStringLiteral("levelSuggestion")) && device && live.connected() &&
                        device->deviceType() == BIKE;
    if (!usable || device != m_device) {
        m_device = usable ? device : nullptr;
        m_sequence = 0;
        m_valueAt = -1;
        m_cadences.clear();
        m_level = 0;
        // What was learned until now is remembered from now on, this may be another bike of the same model
        m_model.load(QString());
        m_key.clear();
    }
    bool fresh = false;
    if (usable) {
        const QString key = PowerModel::keyForModel(*device);
        if (key != m_key) {
            m_key = key;
            m_model.load(key);
            m_compares = m_model.remembers();
            m_compared = 0;
            m_share = 1;
        }
        metric level = device->currentResistance(), cadence = device->currentCadence(), power = device->wattsMetric();
        m_level = level.updateSequence() > 0 ? qRound(level.value()) : 0;
        if (power.updateSequence() != m_sequence && (m_valueAt < 0 || now - m_valueAt >= 900)) {
            m_sequence = power.updateSequence();
            m_valueAt = now;
            learn(now, cadence.value(), power.value());
            fresh = true;
        }
    }
    if (!live.running() || now - m_storedAt >= storeTime) {
        m_storedAt = now;
        m_model.store();
    }

    const int target = live.cycling().targetPower();
    m_cadence = live.musicBeat().cadence();
    m_fromMusic = qIsFinite(m_cadence);
    if (!m_fromMusic && !m_cadences.isEmpty()) {
        double sum = 0;
        for (const double one : qAsConst(m_cadences))
            sum += one;
        m_cadence = sum / m_cadences.size();
    }
    if (m_level > 0 && target > 0 && m_cadence >= lowestCadence) {
        if (fresh || m_state == Off || target != m_power || cadence != m_cadence)
            suggest(target, device->maxResistance());
    } else {
        m_state = Off;
        m_targetLevel = 0;
        m_confidence = 0;
        m_cadence = qQNaN();
        m_fromMusic = false;
    }
    if (state != m_state || level != m_level || targetLevel != m_targetLevel || confidence != m_confidence ||
        fromMusic != m_fromMusic || !(cadence == m_cadence || (qIsNaN(cadence) && qIsNaN(m_cadence))))
        emit changed();
}

void LevelSuggestion::learn(qint64 now, double cadence, double power) {
    m_cadences.append(cadence);
    if (m_cadences.size() > cadenceSeconds)
        m_cadences.removeFirst();
    if (!m_compares) {
        m_model.measured(now, m_level, cadence, power);
        return;
    }
    // First only a comparison: once it learns, it no longer knows what it remembered here
    const PowerModel::Prediction remembered = m_model.at(m_level, cadence);
    if (!m_model.measured(now, m_level, cadence, power, !remembered.sure()) || !remembered.sure())
        return;
    m_compared++;
    m_share += (power / remembered.power - m_share) / m_compared;
    if (m_compared < comparedSeconds)
        return;
    if (qAbs(m_share - 1) > largestDrift)
        m_model.forget();
    else
        m_model.scaleRemembered(m_share);
    m_share = 1;
    m_compares = false;
}

PowerModel::Prediction LevelSuggestion::at(int level) const {
    PowerModel::Prediction one = m_model.at(level, m_cadence);
    one.power *= m_share;
    return one;
}

void LevelSuggestion::suggest(int power, int highest) {
    m_power = power;
    int best = 0;
    double off = qInf(); // of the target
    const auto offAt = [&](int level) {
        const PowerModel::Prediction one = at(level);
        return one.sure() ? one.power / power - 1 : qInf();
    };
    for (int level = 1; level <= highest; level++) {
        const double one = offAt(level);
        if (qAbs(one) < qAbs(off)) {
            best = level;
            off = one;
        }
    }
    // The best of those it knows, but the target lies beyond them
    if (qAbs(off) > noBetter && ((off < 0 && best < highest && !at(best + 1).sure()) || (off > 0 && best > 1 && !at(best - 1).sure())))
        best = 0;
    if (best > 0 && m_targetLevel > 0 && qAbs(offAt(m_targetLevel)) <= qAbs(off) + noBetter)
        best = m_targetLevel;
    m_state = best > 0 ? Ready : Learning;
    m_targetLevel = best;
    if (best == 0) {
        m_confidence = 0;
        return;
    }
    // The right level is up to half a level away. With 24 levels that is a lot of power, with 100 nearly nothing
    const double halfLevel = (at(best + 1).power - at(qMax(1, best - 1)).power) / (best > 1 ? 4 : 2) / power;
    m_confidence = qMax(0.0, 1 - std::hypot(at(best).error, halfLevel, m_compares ? unknownShare : 0));
}
