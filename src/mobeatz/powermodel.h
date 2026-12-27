#ifndef MOBEATZ_POWERMODEL_H
#define MOBEATZ_POWERMODEL_H

#include <QHash>
#include <QPair>
#include <QString>
#include <QVector>
#include <QtNumeric>

class QBluetoothAddress;
class bluetoothdevice;

/**
 * What power a trainer has on a level at a cadence, learned from the calm seconds on it and stored for each trainer, or
 * for all bikes of one model.
 * Knows nothing about a control.
 *
 * It keeps the mean of every level and every 5 rpm. Between them, and a little beyond, it reckons with
 * P = c (a + b L) + d c² L, fitted to the means nearby. The more it has to guess, the larger is the error it gives.
 */
class PowerModel {
  public:
    struct Prediction {
        double power = qQNaN(); ///< W
        double error = 1;       ///< Of the power, expected: 0.05 is 5 %
        /** Good enough to set a level by it. */
        bool sure() const { return error <= 0.06; }
    };

    /** For bikes: they have about 100 levels. Tried with several curves of the power over the level: with more it is
        too sure of what lies above the levels it has seen. */
    static constexpr double bikeReach = 0.3;

    /** reach: a mean counts for the levels nearby, at least for 3 up and down. With a reach for this share of the level,
        if that is more: from one high level to the next the power changes less. */
    explicit PowerModel(double reach = 0) : m_reach(reach) {}
    ~PowerModel() { store(); }
    PowerModel(const PowerModel &) = delete;
    PowerModel &operator=(const PowerModel &) = delete;

    /** Goes on with what is stored for this key, and stores the one before. Values of now soon count more than that. */
    void load(const QString &key);
    QString key() const { return m_key; }
    /** Writes it when something is new. */
    void store();
    /** Begins anew under the same key. */
    void forget();
    /** There are means that were loaded and not measured again since. */
    bool remembers() const;
    /** The trainer of today gives so much of what is remembered. */
    void scaleRemembered(double share);

    /** Everything stored for this trainer: by its name if that stands for one device, else by its address. */
    static QString folder(const QString &name, const QBluetoothAddress &address);
    /** For the values as this driver decodes them now. */
    static QString keyFor(bluetoothdevice &device);
    /** Everything stored for the bikes of this name. Without its number: a studio has many of one model. */
    static QString modelFolder(const QString &name);
    static QString keyForModel(bluetoothdevice &device);

    /** Once a second, whoever sets the level. Learns only when level and cadence have not changed for some seconds, and
        returns whether that is so. now: ms. */
    bool measured(qint64 now, int level, double cadence, double power, bool learns = true);

    Prediction at(int level, double cadence) const;

  private:
    struct Mean {
        double cadence = 0, power = 0;
        int count = 0;
        bool loaded = false; // not measured since
    };
    struct Sample {
        qint64 time;
        int level;
        double cadence, power;
    };

    double m_reach;
    QString m_key;
    QHash<QPair<int, int>, Mean> m_means; // level and cadence in steps of 5 rpm
    QVector<Sample> m_samples;            // the last seconds
    bool m_new = false;
};

#endif // MOBEATZ_POWERMODEL_H
