#ifndef MOBEATZ_MATRIXPACKETS_H
#define MOBEATZ_MATRIXPACKETS_H

#include "rawrecording.h"

/**
 * Packets with the properties of a Matrix elliptical whose Bluetooth name begins with CTM. All values are made up.
 * It sends one packet a second with the level in tenths, an empty range of levels, and nothing while it is paused.
 */
namespace MatrixPackets {

const QString name = QStringLiteral("CTM550P0000X00000");

struct Second {
    int level = 110; // as it is sent
    int stepsPerMinute = 120;
    int watt = 100;
    int heart = 0; // no belt
    int speed = 800; // 8 km/h
};

/** Cross Trainer Data (0x2ACE) with every field the trainer sends. */
inline QByteArray crossTrainerData(const Second &second, int elapsed = 0) {
    QByteArray packet = QByteArray::fromHex("be 7f 00");
    const auto append = [&packet](int value, int bytes) {
        for (int i = 0; i < bytes; i++)
            packet.append(char(value >> (8 * i) & 0xFF));
    };
    append(second.speed, 2);
    append(second.speed, 2); // average
    append(elapsed * 8000 / 3600, 3); // distance
    append(second.stepsPerMinute, 2);
    append(second.stepsPerMinute, 2); // average
    append(elapsed * second.stepsPerMinute / 6, 2); // strides, in tenths too
    append(0, 4); // elevation gain and loss
    append(second.level, 2);
    append(second.watt, 2);
    append(second.watt, 2); // average
    append(elapsed / 10, 2); // energy
    append(300, 2);          // per hour
    append(5, 1);            // per minute
    append(second.heart, 1);
    append(60, 1); // metabolic equivalent
    append(elapsed, 2);
    append(0, 2); // remaining time
    return packet;
}

/** A recording: 30 s at each of these levels, as they are sent, and a pause at the trainer of 20 s after the first. */
inline RawRecording recording(const QString &driver, bool driverChosen, const QList<int> &levels) {
    RawRecording recording;
    recording.header = {{QStringLiteral("driver"), driver},
                        {QStringLiteral("driverChosen"), driverChosen},
                        {QStringLiteral("trainer"), name},
                        {QStringLiteral("mode"), QStringLiteral("automatik")}};
    const QBluetoothUuid data(quint16(0x2ACE)), range(quint16(0x2AD6)), status(quint16(0x2ADA));
    qint64 ms = 0;
    int elapsed = 0;
    const auto add = [&](const QBluetoothUuid &characteristic, const QByteArray &bytes) {
        recording.events.append({RawEvent::Packet, ms, characteristic, bytes});
    };
    const auto ticks = [&](int seconds) {
        for (int i = 0; i < seconds * 5; i++)
            recording.events.append({RawEvent::Tick, ms += 200, QBluetoothUuid(), QByteArray()});
    };
    add(range, QByteArray());
    add(status, QByteArray::fromHex("04"));
    for (int i = 0; i < levels.size(); i++) {
        for (int second = 0; second < 30; second++) {
            Second now;
            now.level = levels.at(i);
            add(data, crossTrainerData(now, elapsed++));
            ticks(1);
        }
        if (i == 0) {
            add(status, QByteArray::fromHex("02 02"));
            ticks(20);
            add(status, QByteArray::fromHex("04"));
        }
    }
    return recording;
}

} // namespace MatrixPackets

#endif // MOBEATZ_MATRIXPACKETS_H
