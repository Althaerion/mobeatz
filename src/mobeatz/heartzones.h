#ifndef MOBEATZ_HEARTZONES_H
#define MOBEATZ_HEARTZONES_H

#include <QString>
#include <QVector>

/** The five heart rate zones of a person, the only definition of zones in Mobeatz and QZ. */
class HeartZones {
  public:
    /** What is stored in the settings, 0 is not entered. */
    static const QString ageKey, restingKey, maximumKey;
    /** The lower limits the person has moved, five numbers in bpm. */
    static const QString limitsKey;

    /** With a resting heart rate percent of the heart rate reserve, without one percent of the maximum. */
    explicit HeartZones(int maximum, int resting = 0);

    /** The zones that apply now. The only place in Mobeatz that says where they come from. */
    static HeartZones current();

    /** The age Mobeatz was told, else the one of QZ. */
    static int currentAge();

    /** Lower limits of the zones 1 to 5 in bpm. */
    QVector<int> limits() const { return m_limits; }
    int maximum() const { return m_maximum; }
    /** The maximum was not entered but estimated from the age. */
    bool estimated() const { return m_estimated; }
    /** The limits are not the computed ones but were moved by the person. */
    bool moved() const { return m_moved; }

    /** Zone 1 to 5, also below the first limit. 0 without a pulse (0 or NaN). */
    int zoneOf(double heart) const { return zoneOf(heart, m_limits); }
    /** The same with other lower limits, those of a stored training. */
    static int zoneOf(double heart, const QVector<int> &limits);
    /** German name of the zone, empty for 0. */
    static QString name(int zone);

    /** Sets the zone settings of QZ so that QZ computes the same limits. */
    void applyToQz() const;

    bool operator==(const HeartZones &other) const {
        return m_limits == other.m_limits && m_maximum == other.m_maximum && m_estimated == other.m_estimated &&
               m_moved == other.m_moved;
    }

  private:
    int m_maximum;
    QVector<int> m_limits;
    bool m_estimated = false;
    bool m_moved = false;
};

#endif // MOBEATZ_HEARTZONES_H
