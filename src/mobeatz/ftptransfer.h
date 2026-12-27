#ifndef MOBEATZ_FTPTRANSFER_H
#define MOBEATZ_FTPTRANSFER_H

#include "icgbike.h"

#include <QObject>
#include <QPointer>
#include <QVector>

class bluetoothdevice;

/**
 * Sends the FTP of the person to an ICG bike, in QML "mobeatz.ftpTransfer". Only send() does that, once for each tap:
 * never with a connection and never again by itself. The message holds all user data, so the person needs an age and a
 * weight too: those in the known message belong to somebody else.
 *
 * Whether the bike took it shows only in the live values: it sends its power in percent of its FTP.
 */
class FtpTransfer : public QObject {
    Q_OBJECT
    /** The function is on and a bike is connected. */
    Q_PROPERTY(bool offered READ offered NOTIFY changed)
    /** The bike has the service for it. Without it the person enters the FTP at the bike. */
    Q_PROPERTY(bool possible READ possible NOTIFY changed)
    /** What the person has to enter before, empty if nothing. */
    Q_PROPERTY(QString obstacle READ obstacle NOTIFY changed)
    /** All of the person that send() would transmit, empty with an obstacle. */
    Q_PROPERTY(QString contents READ contents NOTIFY changed)
    /** Empty (not sent), checking, taken, notTaken, unclear. */
    Q_PROPERTY(QString state READ state NOTIFY changed)
    /** The same as a sentence with the reason. */
    Q_PROPERTY(QString result READ result NOTIFY changed)

  public:
    static constexpr qint64 checkTime = 30000; // ms

    using QObject::QObject;

    bool offered() const { return m_offered; }
    bool possible() const { return m_possible; }
    QString obstacle() const { return m_obstacle; }
    QString contents() const { return m_contents; }
    QString state() const { return m_state; }
    QString result() const { return m_result; }

    Q_INVOKABLE void send();

    /** Called some times a second. now: ms of any clock. */
    void update(bluetoothdevice *device, qint64 now);

  signals:
    void changed();

  private:
    using Values = QVector<IcgBike::Live>;

    void readPerson();
    void readValues();
    void judge();
    void finish(const QString &state, const QString &result);

    bool m_offered = false;
    bool m_possible = false;
    QString m_obstacle;
    QString m_contents;
    QString m_state;
    QString m_result;
    IcgBike::UserData m_person{};

    QPointer<bluetoothdevice> m_device;
    IcgBike *m_bike = nullptr; // m_device, null if it is not connected or no ICG bike
    int m_liveCount = 0;       // of m_bike when it was read last
    qint64 m_now = 0;
    qint64 m_sentAt = 0;
    int m_sentFtp = 0;
    double m_ftpBefore = 0; // of the bike when it was sent, NaN is unknown
    Values m_values;        // since the connection or since it was sent, only with enough power
    Values m_telling;       // of these, where the FTP sent and the one before give different percents
    bool m_silent = true;   // no live values since it was sent
    bool m_withoutShare = false; // power, but no percents
};

#endif // MOBEATZ_FTPTRANSFER_H
