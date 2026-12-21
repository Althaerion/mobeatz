#include "heartzoneeditor.h"

#include <QSettings>

namespace {
constexpr int lowestLimit = 30;

// The number that was typed, 0 for an empty field, -1 for anything else or out of range
int read(const QString &text, int from, int to) {
    if (text.trimmed().isEmpty())
        return 0;
    bool ok = false;
    const int value = text.trimmed().toInt(&ok);
    return ok && value >= from && value <= to ? value : -1;
}
} // namespace

int HeartZoneEditor::restingHeartRate() const { return QSettings().value(HeartZones::restingKey).toInt(); }

int HeartZoneEditor::maximumHeartRate() const { return QSettings().value(HeartZones::maximumKey).toInt(); }

QVariantList HeartZoneEditor::limits() const {
    QVariantList limits;
    for (const int limit : HeartZones::current().limits())
        limits.append(limit);
    return limits;
}

QString HeartZoneEditor::save(const QString &age, const QString &resting, const QString &maximum) {
    const int years = read(age, 10, 100);
    if (years <= 0)
        return QStringLiteral("Bitte gib dein Alter zwischen 10 und 100 Jahren ein.");
    const int low = read(resting, 30, 120);
    if (low < 0)
        return QStringLiteral("Der Ruhepuls liegt zwischen 30 und 120. Sonst lass das Feld leer.");
    const int high = read(maximum, 100, 230);
    if (high < 0)
        return QStringLiteral("Der Maximalpuls liegt zwischen 100 und 230. Sonst lass das Feld leer.");
    const int effective = high > 0 ? high : qRound(208 - 0.7 * years);
    if (low > effective - 20)
        return QStringLiteral("Der Ruhepuls (%1) muss deutlich unter dem Maximalpuls (%2) liegen.")
            .arg(low)
            .arg(effective);

    QSettings settings;
    settings.setValue(HeartZones::ageKey, years);
    settings.setValue(HeartZones::restingKey, low);
    settings.setValue(HeartZones::maximumKey, high);
    if (!HeartZones::current().moved())
        settings.remove(HeartZones::limitsKey); // moved limits that no longer fit
    apply();
    return QString();
}

void HeartZoneEditor::moveLimit(int zone, int bpm) {
    const HeartZones zones = HeartZones::current();
    QVector<int> limits = zones.limits();
    const int i = zone - 1;
    if (i < 0 || i >= limits.size())
        return;
    const int from = i == 0 ? lowestLimit : limits.at(i - 1) + 1;
    const int to = i == limits.size() - 1 ? zones.maximum() : limits.at(i + 1) - 1;
    limits[i] = qMax(from, qMin(bpm, to));

    QStringList stored;
    for (const int limit : limits)
        stored.append(QString::number(limit));
    QSettings().setValue(HeartZones::limitsKey, stored);
    apply();
}

void HeartZoneEditor::reset() {
    QSettings().remove(HeartZones::limitsKey);
    apply();
}

void HeartZoneEditor::apply() {
    HeartZones::current().applyToQz();
    emit changed();
}
