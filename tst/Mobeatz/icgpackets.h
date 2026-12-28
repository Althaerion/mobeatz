#ifndef MOBEATZ_ICGPACKETS_H
#define MOBEATZ_ICGPACKETS_H

#include <QBluetoothUuid>
#include <QByteArray>
#include <QList>

/**
 * Packets of an ICG bike. All values are made up. Its own service (Nordic UART) sends messages: ff, length, type, data,
 * checksum (XOR from the length on), 55. A message of more than 20 bytes comes in two packets.
 */
namespace IcgPackets {

const QBluetoothUuid ownService(QStringLiteral("6e400003-b5a3-f393-e0a9-e50e24dcca9e")); // what the bike sends there
const QBluetoothUuid toTheBike(QStringLiteral("6e400002-b5a3-f393-e0a9-e50e24dcca9e")); // and gets
const QBluetoothUuid cadenceMeasurement(quint16(0x2A5B)), powerMeasurement(quint16(0x2A63)),
    heartMeasurement(quint16(0x2A37)), indoorBikeData(quint16(0x2AD2));

struct Second {
    int level = 31;
    int cadence = 90;
    int watt = 160;
    int heart = 120;
    int ftpPercent = 80;
    int wattPerKg = 21; // tenths
};

inline QByteArray message(int type, const QByteArray &data) {
    QByteArray result;
    result.append(char(data.size() + 2));
    result.append(char(type));
    result.append(data);
    char checksum = 0;
    for (const char byte : result)
        checksum = char(checksum ^ byte);
    return char(0xFF) + result + checksum + char(0x55);
}

/** The live values, type 12. The bike sends them about once a second. */
inline QByteArray liveMessage(const Second &second) {
    QByteArray data;
    const auto append = [&data](int value, int bytes) { // the highest byte first
        for (int i = bytes - 1; i >= 0; i--)
            data.append(char(value >> (8 * i) & 0xFF));
    };
    append(second.watt, 2);
    append(second.ftpPercent, 2);
    append(3, 1); // zone
    append(second.heart, 1);
    append(65, 1); // percent of the maximum pulse
    append(13, 1); // power to pulse
    append(second.wattPerKg, 1);
    append(second.cadence, 1);
    append(255, 2); // speed, 25.5 km/h
    append(second.level, 1);
    append(1, 1);   // lap
    append(100, 4); // its time
    append(70, 2);  // its distance
    append(1, 1);   // laps
    append(100, 4); // time
    append(70, 2);  // distance
    append(20, 2);  // energy
    return message(12, data);
}

/** What the bike asks half a second after its first value: type 1, "give me the user data". From a real IC5, there is nothing
 * personal in it. */
inline QByteArray userDataQuestion() { return QByteArray::fromHex("ff02010355"); }

/** The user data that QZ sends to an IC5: 42 years, 91 kg, FTP 226 W and maximum pulse 184, as far as one can guess. */
inline QByteArray knownUserData() { return QByteArray::fromHex("ff0c02002a5b0200e2b8014a4a2655"); }

inline QList<QByteArray> packets(const QByteArray &message) {
    QList<QByteArray> result;
    for (int from = 0; from < message.size(); from += 20)
        result.append(message.mid(from, 20));
    return result;
}

/** Cycling Speed and Cadence: turns of the crank and the time of the last one in 1/1024 s, both go round at 65536. */
inline QByteArray cadencePacket(int turns, int time) {
    QByteArray packet(1, 2);
    for (const int value : {turns & 0xFF, turns >> 8 & 0xFF, time & 0xFF, time >> 8 & 0xFF})
        packet.append(char(value));
    return packet;
}

inline QByteArray powerPacket(int watt) {
    QByteArray packet(2, 0);
    packet.append(char(watt & 0xFF));
    packet.append(char(watt >> 8));
    return packet;
}

inline QByteArray heartPacket(int heart) { return QByteArray(1, 0) + char(heart); }

/** Indoor Bike Data of a bike with FTMS: speed, cadence, level, power and heart rate. */
inline QByteArray fitnessMachinePacket(const Second &second) {
    QByteArray packet;
    for (const int value : {0x0264, second.cadence * 28, second.cadence * 2, second.level, second.watt}) {
        packet.append(char(value & 0xFF));
        packet.append(char(value >> 8));
    }
    return packet + char(second.heart);
}

} // namespace IcgPackets

#endif // MOBEATZ_ICGPACKETS_H
