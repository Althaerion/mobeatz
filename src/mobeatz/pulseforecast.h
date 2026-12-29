#ifndef MOBEATZ_PULSEFORECAST_H
#define MOBEATZ_PULSEFORECAST_H

#include <QObject>
#include <QVariantList>

class LiveState;
class PowerControl;
class PulseControl;
class ResistanceControl;

/**
 * The Pulsvorhersage: where the pulse probably goes in the next minutes on the level that PulseControl has said or set,
 * for the small chart beside it (ForecastChart.qml). It only reads. What it says holds for a person who goes on pedaling
 * as now: a new song is not to be foreseen.
 */
class PulseForecast : public QObject {
    Q_OBJECT
    /** Where the chart is: "bar" (in the Widerstandsleiste), "strip" (above it) or "off". Stored. */
    Q_PROPERTY(QString place READ place WRITE setPlace NOTIFY placeChanged)
    /** PulseControl is active. All the rest is only right while it is, and new at most once a second. */
    Q_PROPERTY(bool active READ active NOTIFY changed)
    /** The status of PulseControl says something the chart does not: it has to be readable beside it. */
    Q_PROPERTY(bool notable READ notable NOTIFY changed)
    /** Points: seconds from now (-back to 0) and bpm, NaN in a gap. */
    Q_PROPERTY(QVariantList course READ course NOTIFY changed)
    Q_PROPERTY(int target READ target NOTIFY changed)
    Q_PROPERTY(int window READ window NOTIFY changed)
    /** The same for what comes, from 0 to on. Empty when nobody knows, also while the cadence is just changing. */
    Q_PROPERTY(QVariantList way READ way NOTIFY changed)
    /** bpm for each of these points: in 4 of 5 cases the pulse is at most so far from there. */
    Q_PROPERTY(QVariantList off READ off NOTIFY changed)
    /** Without the change of the level that is due. Empty when none is. */
    Q_PROPERTY(QVariantList unchanged READ unchanged NOTIFY changed)
    /** bpm at the end of way, 0 without one. */
    Q_PROPERTY(int landing READ landing NOTIFY changed)
    /** The landing is in the window of the target (0), below (-1) or above it (1). */
    Q_PROPERTY(int side READ side NOTIFY changed)
    /** bpm at the ends of the axis. Everything is always between them, without need they come back softly. */
    Q_PROPERTY(double lowest READ lowest NOTIFY changed)
    Q_PROPERTY(double highest READ highest NOTIFY changed)
    /** What is still missing for a forecast, or for a good one. Empty when nothing is, or when the status says it. */
    Q_PROPERTY(QString hint READ hint NOTIFY changed)
    /** All of it in a sentence, for the screen reader. */
    Q_PROPERTY(QString description READ description NOTIFY changed)

  public:
    static constexpr int back = 240, on = 180; // s

    explicit PulseForecast(QObject *parent = nullptr) : QObject(parent) {}

    QString place() const;
    void setPlace(const QString &place);
    bool active() const { return m_active; }
    bool notable() const { return m_notable; }
    QVariantList course() const { return m_course; }
    int target() const { return m_target; }
    int window() const { return m_window; }
    QVariantList way() const { return m_way; }
    QVariantList off() const { return m_off; }
    QVariantList unchanged() const { return m_unchanged; }
    int landing() const { return m_landing; }
    int side() const;
    double lowest() const { return m_lowest; }
    double highest() const { return m_highest; }
    QString hint() const { return m_hint; }
    QString description() const;

    /** After PulseControl::update(), with the same clock. */
    void update(const LiveState &live, const PulseControl &control, const PowerControl &power, const ResistanceControl &resistance, qint64 now);

  signals:
    void placeChanged();
    void changed();

  private:
    void look(const LiveState &live, const PulseControl &control, const PowerControl &power, const ResistanceControl &resistance);
    void moveAxis(bool atOnce);

    bool m_active = false, m_notable = false;
    qint64 m_second = -1; // of the clock, when it looked last
    QVariantList m_course, m_way, m_off, m_unchanged;
    int m_target = 0, m_window = 0, m_landing = 0;
    double m_lowest = 0, m_highest = 0;
    QString m_hint;
};

#endif // MOBEATZ_PULSEFORECAST_H
