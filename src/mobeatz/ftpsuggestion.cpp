#include "ftpsuggestion.h"

#include "bodydata.h"
#include "qzsettings.h"
#include "trainingstore.h"

#include <QSettings>
#include <cmath>

namespace {
const QString declined = QStringLiteral("mobeatz/ftp_declined"); // W
constexpr double share = 0.95; // of the best 20 minutes

bool fromRealTrainer(const TrainingInfo &info) { return Progress::counts(info) && !info.recordings.isEmpty(); }
} // namespace

FtpSuggestion::FtpSuggestion(BodyData *body, QObject *parent) : QObject(parent), m_body(body) {
    connect(body, &BodyData::changed, this, &FtpSuggestion::update);
}

void FtpSuggestion::setStore(TrainingStore *store) {
    m_store = store;
    connect(store->comparison(), &TrainingComparison::changed, this, &FtpSuggestion::update);
    update();
}

void FtpSuggestion::update() {
    const double entered = BodyData::number(QZSettings::ftp);
    double best = 0;
    QDateTime date;
    if (m_store && !std::isnan(entered)) {
        const QDateTime now = QDateTime::currentDateTime(), from = now.addDays(-days);
        const auto stored = m_store->storedFigures();
        for (const TrainingInfo &info : m_store->all()) {
            const auto figures = stored.constFind(info.id);
            if (info.start < from || info.start > now || !fromRealTrainer(info) || figures == stored.constEnd())
                continue;
            const double value = figures->read().bikeBest20;
            if (value > best) { // false for NaN
                best = value;
                date = info.start;
            }
        }
    }
    const int current = std::isnan(entered) ? 0 : qRound(entered), suggested = qRound(share * best);
    const bool offers = suggested > current && suggested > QSettings().value(declined).toInt() &&
                        BodyData::isPlausible(QZSettings::ftp, suggested);
    const int watts = offers ? suggested : 0;
    if (watts == m_watts && current == m_current && qRound(best) == m_best && date == m_date)
        return;
    m_watts = watts;
    m_current = current;
    m_best = qRound(best);
    m_date = date;
    emit changed();
}

void FtpSuggestion::accept() {
    if (m_watts > 0)
        m_body->saveFtp(QString::number(m_watts)); // update() follows
}

void FtpSuggestion::decline() {
    if (m_watts == 0)
        return;
    QSettings().setValue(declined, m_watts);
    update();
}
