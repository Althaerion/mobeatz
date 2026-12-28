#ifndef MOBEATZ_ICGBIKE_H
#define MOBEATZ_ICGBIKE_H

#include <QBluetoothUuid>
#include <QByteArray>
#include <QElapsedTimer>
#include <QList>

class QLowEnergyService;
class RawRecorder;

/**
 * The own service of ICG bikes (Nordic UART), for the drivers that such a bike may get. A message is ff, length, type,
 * data, checksum (XOR from the length on), 55.
 *
 * Soon after the connection the bike asks once for the user data (type 1). It gets one answer (type 2), if "FTP ans Rad
 * senden" is on and the person has entered all of it, else none. Nothing is sent without that question: an IC5 made no
 * use of what came later.
 */
class IcgBike {
  public:
    /** What the user data hold. Another project uses the same places with an IC6, on an IC5 nobody has tried. */
    struct UserData {
        int age;
        int weight;       ///< kg
        int ftp;          ///< W
        int maximumHeart; ///< bpm

        /** What the person has entered. The names of what is not there yet are added to missing, then all of it is
         * useless: the defaults of QZ belong to nobody. */
        static UserData ofPerson(QStringList &missing);
    };
    /** Of the live values, as the bike sent them. */
    struct Live {
        int power = 0;      ///< W
        int ftpPercent = 0; ///< The power in percent of the FTP the bike has. A guess too
    };

    static QByteArray message(int type, const QByteArray &data);
    /** The message that sets them. The other bytes are as in the known message. */
    static QByteArray userDataMessage(const UserData &data);

    virtual ~IcgBike() = default;

    static constexpr qint64 answerTime = 3000; // ms

    /** It is an ICG bike, it has asked for them or sent valid live values, and it has the characteristic for messages. */
    bool takesUserData() const { return (m_asked || m_liveCount > 0) && canWrite(); }
    /** The answer to the last question, if that was not possible at once. Called some times a second, does nothing
     * without a question or longer than answerTime after it. */
    void answer();
    /** Grows with every answer. Whether the bike makes use of it shows only in live(). */
    int answers() const { return m_answers; }
    /** The last one. */
    const UserData &answered() const { return m_answered; }

    const Live &live() const { return m_live; }
    /** Grows with every message with live values. */
    int liveCount() const { return m_liveCount; }

  protected:
    static const QBluetoothUuid fromBike, toBike;

    /** Every packet of the bike, of whatever characteristic. */
    void readIcg(const QBluetoothUuid &characteristic, const QByteArray &packet);

    virtual bool canWrite() const;
    virtual bool write(const QByteArray &message);
    /** The driver has these. */
    virtual QList<QLowEnergyService *> bluetoothServices() const { return {}; }
    virtual RawRecorder *recorder() { return nullptr; }

  private:
    /** The one with the characteristic for messages, null without. */
    QLowEnergyService *service() const;

    QByteArray m_received; // a message comes in several packets
    Live m_live;
    int m_liveCount = 0;
    bool m_asked = false;
    QElapsedTimer m_question; // since it asked, invalid when that is done with
    UserData m_answered{};
    int m_answers = 0;
};

#endif // MOBEATZ_ICGBIKE_H
