#ifndef MOBEATZ_RAWRECORDING_H
#define MOBEATZ_RAWRECORDING_H

#include <QBluetoothUuid>
#include <QByteArray>
#include <QJsonObject>
#include <QList>
#include <QString>

/** One entry of a raw recording. The numbers are part of the file format. */
struct RawEvent {
    enum Type : quint8 {
        Packet = 1,  // from the trainer: characteristic, data
        Command = 2, // to the trainer: characteristic, data
        Tick = 3,    // the driver updated its metrics (its timer, about every 200 ms)
        Paused = 4,
        Resumed = 5,
        TrainingStarted = 6, // the statistics were cleared
        Mode = 7,            // new evaluation mode, name in data
        Settings = 8,        // the settings used for decoding changed, JSON in data
        PulseControl = 9,    // what the control by the pulse did, PulseEvent::toString() in data
        Earlier = 10,        // a packet or command of this connection from before the file, at its beginning: ms is negative
        Services = 11,       // the Bluetooth services of the trainer, DeviceReport::json() in data. The last one counts
    };

    Type type = Packet;
    qint64 ms = 0; // since the start of the recording
    QBluetoothUuid characteristic;
    QByteArray data;
};

/**
 * A raw recording and its file format:
 * magic, then blocks of a length (quint32, big endian) and that many bytes from qCompress. The first block is the
 * header (JSON), the others hold events. A block that was cut off by a crash ends the file, all before it is valid.
 */
class RawRecording {
  public:
    static const QString fileSuffix;

    // driver, driverChosen (by the user, not by the name), trainer, app, mode, settings, start, driverOrigin
    // (TrainerDriver::description()) and trainerWithoutAddress, the last three not in test data
    QJsonObject header;
    QList<RawEvent> events;

    bool isValid() const { return !header.isEmpty(); }

    static RawRecording read(const QString &path);
    /** A copy to give away as test data: without date, weight, the report of the services and the address of the trainer in
        its name, and only with the packets of the standard characteristics of fitness machines and the live values of ICG
        bikes. Others can hold serial numbers or names. */
    RawRecording testData() const;
    bool write(const QString &path) const;
    /** Only the header, for lists. */
    static QJsonObject readHeader(const QString &path);

    /** The settings of QZ that change the result of the decoding, as they are now. Of names of sensors only whether one
        is chosen, of the FTMS elliptical whether it is this trainer. */
    static QJsonObject decodingSettings(const QString &trainer);

    /** The start of a file. */
    static QByteArray encodeHeader(const QJsonObject &header);
    /** One block. lastMs is the time of the event before, updated to the last one written. */
    static QByteArray encodeEvents(const QList<RawEvent> &events, qint64 &lastMs);
};

#endif // MOBEATZ_RAWRECORDING_H
