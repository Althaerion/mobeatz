#ifndef MOBEATZ_CYCLING_H
#define MOBEATZ_CYCLING_H

#include <QObject>

class bluetoothdevice;
class LiveState;

/**
 * The five colors of the power (Farbzonen) in percent of the FTP, 1 is white and 5 is red, and the one the person aims
 * at. Part of the live state. Not to be mixed up with the zones of the pulse.
 */
class Cycling : public QObject {
    Q_OBJECT
    /** The trainer is a bike, or the last one was while the connection is broken. */
    Q_PROPERTY(bool bike READ bike NOTIFY changed)
    /** In W, 0 if it is not entered. Without it there are no colors. */
    Q_PROPERTY(int ftp READ ftp NOTIFY changed)
    /** Of the power now, 0 without power or FTP. */
    Q_PROPERTY(int zone READ zone NOTIFY changed)
    /** Where the power is within its color, 0 to 1. */
    Q_PROPERTY(double place READ place NOTIFY changed)
    /** 0 without a target. */
    Q_PROPERTY(int targetZone READ targetZone NOTIFY changed)
    Q_PROPERTY(Part targetPart READ targetPart NOTIFY changed)
    /** The same for the target. */
    Q_PROPERTY(double targetPlace READ targetPlace NOTIFY changed)
    /** In W, 0 without a target. */
    Q_PROPERTY(int targetPower READ targetPower NOTIFY changed)

  public:
    enum Part { Middle, Upper, Lower };
    Q_ENUM(Part)

    explicit Cycling(QObject *parent = nullptr) : QObject(parent) {}

    bool bike() const { return m_bike; }
    int ftp() const { return m_ftp; }
    int zone() const { return zoneOf(m_percent); }
    double place() const { return placeOf(m_percent); }
    int targetZone() const { return m_targetZone; }
    Part targetPart() const { return m_targetPart; }
    double targetPlace() const { return placeOf(targetPercent()); }
    int targetPower() const;

    Q_INVOKABLE static QString name(int zone);
    /** The first watt of a color. */
    Q_INVOKABLE int from(int zone) const;
    /** A tap on a color: aims at its middle, then at the upper and the lower part. White and red have one target. */
    Q_INVOKABLE void choose(int zone);

    /** From LiveState, null without a trainer. */
    void update(const LiveState &live, bluetoothdevice *device);
    /** The next training has no target until one is chosen. */
    void trainingFinished();

  signals:
    void changed();

  private:
    static int zoneOf(double percent);
    static double placeOf(double percent);
    double targetPercent() const;

    bool m_bike = false;
    int m_ftp = 0;
    double m_percent = -1; // of the FTP, negative without one
    int m_targetZone = 0;
    Part m_targetPart = Middle;
};

#endif // MOBEATZ_CYCLING_H
