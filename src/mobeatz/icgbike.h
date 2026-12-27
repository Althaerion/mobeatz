#ifndef MOBEATZ_ICGBIKE_H
#define MOBEATZ_ICGBIKE_H

#include <QBluetoothUuid>
#include <QByteArray>
#include <QList>

class QLowEnergyService;
class RawRecorder;

/**
 * The own service of ICG bikes (Nordic UART), for the drivers that such a bike may get. A message is ff, length, type,
 * data, checksum (XOR from the length on), 55.
 */
class IcgBike {
  public:
    /** What the user data hold. That these numbers stand where they do is a guess from the one message known, and was
     * never tried on a bike. */
    struct UserData {
        int age;
        int weight;       ///< kg
        int ftp;          ///< W
        int maximumHeart; ///< bpm
    };
    /** Of the live values, as the bike sent them. */
    struct Live {
        int power = 0;      ///< W
        int ftpPercent = 0; ///< The power in percent of the FTP the bike has. A guess too
    };

    static QByteArray message(int type, const QByteArray &data);
    /** The message that sets them. What the other bytes mean is not known, they are as in the known message. */
    static QByteArray userDataMessage(const UserData &data);

    virtual ~IcgBike() = default;

    /** It is an ICG bike, it has sent valid live values, and it has the characteristic for messages. */
    bool takesUserData() const { return m_liveCount > 0 && canWrite(); }
    /** Once, without a repetition. False if it cannot be written. Whether the bike makes use of it shows only in live(). */
    bool send(const UserData &data) { return takesUserData() && write(userDataMessage(data)); }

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
};

#endif // MOBEATZ_ICGBIKE_H
