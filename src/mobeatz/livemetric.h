#ifndef MOBEATZ_LIVEMETRIC_H
#define MOBEATZ_LIVEMETRIC_H

#include "appfunctions.h"

#include <QObject>
#include <QVector>
#include <QtNumeric>

class bluetoothdevice;
class LiveState;

/** One entry of the list of metrics in livemetric.cpp. */
struct LiveMetricDefinition {
    /** The displayed number of decimals, or this for a duration in seconds (6:40, 1:06:40). */
    static constexpr int duration = -1;

    const char *id;    ///< Fixed name, also for stored settings: never change it
    const char *name;  ///< Full German name
    const char *label; ///< Short German name for a display field, with the unit where it helps
    const char *unit;  ///< May be empty
    int decimals;
    /** The value now, NaN when it is not available. */
    double (*read)(const LiveState &live, bluetoothdevice &device);
    const char *group = nullptr; ///< German name of the group. In the list only at the first metric of a group
    /** For a value that is no plain number: the text while the value is available. */
    QString (*write)(const LiveState &live, double value) = nullptr;
};

const QVector<LiveMetricDefinition> &liveMetricDefinitions();

/** The current value of a metric, for bindings in QML. */
class LiveMetric : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString id READ id CONSTANT)
    Q_PROPERTY(QString name READ name CONSTANT)
    Q_PROPERTY(QString label READ label CONSTANT)
    Q_PROPERTY(QString unit READ unit CONSTANT)
    Q_PROPERTY(QString group READ group CONSTANT)
    Q_PROPERTY(bool available READ available NOTIFY changed)
    /** False when it belongs to a function that is off: not offered and not shown. */
    Q_PROPERTY(bool offered READ offered NOTIFY changed)
    /** NaN when not available. */
    Q_PROPERTY(double value READ value NOTIFY changed)
    /** The formatted value without the unit, an en dash when not available. */
    Q_PROPERTY(QString text READ text NOTIFY changed)

  public:
    LiveMetric(const LiveMetricDefinition &definition, QObject *parent);

    QString id() const { return QString::fromUtf8(m_definition.id); }
    QString name() const { return QString::fromUtf8(m_definition.name); }
    QString label() const { return QString::fromUtf8(m_definition.label); }
    QString unit() const { return QString::fromUtf8(m_definition.unit); }
    QString group() const { return QString::fromUtf8(m_definition.group); }
    bool available() const { return qIsFinite(m_value); }
    bool offered() const { return AppFunctions::isMetricVisible(id()); }
    double value() const { return m_value; }
    QString text() const { return m_text; }

    void update(const LiveState &live, bluetoothdevice *device);

  signals:
    void changed();

  private:
    QString format(const LiveState &live, double value) const;

    const LiveMetricDefinition m_definition;
    double m_value = qQNaN();
    QString m_text = QStringLiteral("–");
};

#endif // MOBEATZ_LIVEMETRIC_H
