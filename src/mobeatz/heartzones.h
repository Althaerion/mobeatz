#ifndef MOBEATZ_HEARTZONES_H
#define MOBEATZ_HEARTZONES_H

#include <QString>
#include <QVector>

/** The five heart rate zones of a person. */
class HeartZones {
  public:
    /** With a resting heart rate percent of the heart rate reserve, without one percent of the maximum. */
    explicit HeartZones(int maximum, int resting = 0);

    /** The zones that apply now. The only place in Mobeatz that says where they come from. */
    static HeartZones current();

    /** Lower limits of the zones 1 to 5 in bpm. */
    QVector<int> limits() const { return m_limits; }
    int maximum() const { return m_maximum; }

    /** Zone 1 to 5, also below the first limit. 0 without a pulse (0 or NaN). */
    int zoneOf(double heart) const;
    /** German name of the zone, empty for 0. */
    static QString name(int zone);

    bool operator==(const HeartZones &other) const {
        return m_limits == other.m_limits && m_maximum == other.m_maximum;
    }

  private:
    int m_maximum;
    QVector<int> m_limits;
};

#endif // MOBEATZ_HEARTZONES_H
