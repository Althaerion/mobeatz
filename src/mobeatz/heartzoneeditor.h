#ifndef MOBEATZ_HEARTZONEEDITOR_H
#define MOBEATZ_HEARTZONEEDITOR_H

#include "heartzones.h"

#include <QObject>
#include <QVariantList>

/** What the page of the heart rate zones shows and changes, in QML "mobeatz.zones". */
class HeartZoneEditor : public QObject {
    Q_OBJECT
    Q_PROPERTY(int age READ age NOTIFY changed)
    /** 0 is not entered. */
    Q_PROPERTY(int restingHeartRate READ restingHeartRate NOTIFY changed)
    /** As entered, 0 is not entered. */
    Q_PROPERTY(int maximumHeartRate READ maximumHeartRate NOTIFY changed)
    /** The one the zones are computed with. */
    Q_PROPERTY(int maximum READ maximum NOTIFY changed)
    Q_PROPERTY(bool estimated READ estimated NOTIFY changed)
    /** Lower limits of the zones 1 to 5 in bpm. */
    Q_PROPERTY(QVariantList limits READ limits NOTIFY changed)
    Q_PROPERTY(bool moved READ moved NOTIFY changed)

  public:
    using QObject::QObject;

    int age() const { return HeartZones::currentAge(); }
    int restingHeartRate() const;
    int maximumHeartRate() const;
    int maximum() const { return HeartZones::current().maximum(); }
    bool estimated() const { return HeartZones::current().estimated(); }
    QVariantList limits() const;
    bool moved() const { return HeartZones::current().moved(); }

    Q_INVOKABLE QString zoneName(int zone) const { return HeartZones::name(zone); }

    /** Takes what was typed, resting and maximum may be empty. Returns why it is refused, else an empty text. */
    Q_INVOKABLE QString save(const QString &age, const QString &resting, const QString &maximum);
    /** Moves the lower limit of zone 1 to 5, as far as the neighbours allow. */
    Q_INVOKABLE void moveLimit(int zone, int bpm);
    /** Back to the computed limits. */
    Q_INVOKABLE void reset();

  signals:
    void changed();

  private:
    void apply();
};

#endif // MOBEATZ_HEARTZONEEDITOR_H
