#ifndef MOBEATZ_LIVEHISTORY_H
#define MOBEATZ_LIVEHISTORY_H

#include <QHash>
#include <QPointF>
#include <QString>
#include <QVector>
#include <QtNumeric>

/**
 * Course of the running training: one value per second and metric, 4 bytes each (2 hours with
 * 4 metrics: 115 kB). NaN is a missing value.
 */
class LiveHistory {
  public:
    /** A longer delay between two values is a break in the training. */
    static constexpr int maximumDelay = 10;

    /** Values of the given second of the training. A delay of up to maximumDelay seconds since the last call
        is filled in between, a longer one stays open. */
    void append(int second, const QHash<QString, double> &values);
    void clear();
    /** Forgets everything from this second on. */
    void cut(int second);
    int seconds() const { return m_seconds; }

    /**
     * Points (second, value) from second to second, condensed to at most maximumPoints means. The latest value is
     * always the last point. A point keeps its place while the window moves on, y is NaN in a gap.
     */
    QVector<QPointF> series(const QString &metric, double from, double to, int maximumPoints) const;
    /** Power or heart rate are missing for more than maximumDelay seconds in a row between these seconds. */
    bool interrupted(int from, int to) const;
    /** Highest value so far, 0 without values. */
    double highest(const QString &metric) const;
    /** Mean of the last seconds without the gaps, NaN without values. until: the first second after them, -1 for the end. */
    double average(const QString &metric, int lastSeconds, int until = -1) const;
    /** Mean of all values above 0, as Training::average(). NaN without one. */
    double trainedAverage(const QString &metric) const;
    /** Average power by average heart rate before this second, NaN without values. */
    double averageEfficiency(int until) const {
        const double heart = average(QStringLiteral("heart"), until, until);
        return heart > 0 ? average(QStringLiteral("power"), until, until) / heart : qQNaN();
    }

  private:
    QHash<QString, QVector<float>> m_values;
    QHash<QString, float> m_highest;
    int m_seconds = 0;
};

#endif // MOBEATZ_LIVEHISTORY_H
