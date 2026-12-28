#ifndef MOBEATZ_FTPTRANSFER_H
#define MOBEATZ_FTPTRANSFER_H

#include "icgbike.h"

#include <QObject>
#include <QPointer>
#include <QVector>

class bluetoothdevice;

/**
 * The FTP of the person on its way to an ICG bike, in QML "mobeatz.ftpTransfer". The bike asks for it when it is
 * connected and IcgBike answers. This tells the person about it, and send() connects the bike anew so that it asks again.
 * The message holds all user data, so the person needs an age and a weight too.
 *
 * Whether the bike took it shows only in the live values: it sends its power in percent of its FTP. They begin about a
 * minute after the connection.
 */
class FtpTransfer : public QObject {
    Q_OBJECT
    /** The function is on and a bike is connected. */
    Q_PROPERTY(bool offered READ offered NOTIFY changed)
    /** It is an ICG bike, see IcgBike::takesUserData(). Without it the person enters the FTP at the bike. */
    Q_PROPERTY(bool possible READ possible NOTIFY changed)
    /** What the person has to enter before, empty if nothing. */
    Q_PROPERTY(QString obstacle READ obstacle NOTIFY changed)
    /** All of the person that the bike gets, empty with an obstacle. */
    Q_PROPERTY(QString contents READ contents NOTIFY changed)
    /** A training is running: send() would leave a gap in it. */
    Q_PROPERTY(bool interrupts READ interrupts NOTIFY changed)
    /** Empty (not sent), connecting (since send()), checking (answered), taken, notTaken, unclear. */
    Q_PROPERTY(QString state READ state NOTIFY changed)
    /** The same as a sentence with the reason. */
    Q_PROPERTY(QString result READ result NOTIFY changed)

  public:
    // ms
    static constexpr qint64 checkTime = 30000;     // of live values
    static constexpr qint64 longestCheck = 180000; // with waiting for them, and for enough power
    static constexpr qint64 questionTime = 30000;  // from the connection to the question
    static constexpr qint64 connectTime = 60000;

    using QObject::QObject;

    bool offered() const { return m_offered; }
    bool possible() const { return m_possible; }
    QString obstacle() const { return m_obstacle; }
    QString contents() const { return m_contents; }
    bool interrupts() const { return m_interrupts; }
    QString state() const { return m_state; }
    QString result() const { return m_result; }

    /** Asks for a new connection. */
    Q_INVOKABLE void send();

    /** Called some times a second. now: ms of any clock. */
    void update(bluetoothdevice *device, qint64 now);

  signals:
    void changed();
    /** The bike has to be connected anew, for its question. */
    void connectionWanted();

  private:
    using Values = QVector<IcgBike::Live>;

    void readPerson();
    void readAnswer();
    void waitForQuestion(bool connected);
    void readValues();
    void judge();
    void finish(const QString &state, const QString &result);

    bool m_offered = false;
    bool m_possible = false;
    bool m_interrupts = false;
    QString m_obstacle;
    QString m_contents;
    QString m_state;
    QString m_result;

    QPointer<bluetoothdevice> m_device;
    IcgBike *m_bike = nullptr; // m_device, null if it is not connected or no ICG bike
    int m_liveCount = 0;       // of m_bike when it was read last
    int m_answers = 0;         // of m_device, all that are dealt with
    qint64 m_now = 0;
    qint64 m_tappedAt = 0;
    qint64 m_connectedAt = 0; // after the tap
    qint64 m_sentAt = 0;
    qint64 m_valuesAt = 0; // the first live values after that
    int m_sentFtp = 0;
    double m_ftpBefore = 0; // of the bike when it was sent or tapped, NaN is unknown
    Values m_values;        // since the connection or since it was sent, only with enough power
    Values m_telling;       // of these, where the FTP sent and the one before give different percents
    bool m_silent = true;   // no live values since it was sent
    bool m_withoutShare = false; // power, but no percents
};

#endif // MOBEATZ_FTPTRANSFER_H
