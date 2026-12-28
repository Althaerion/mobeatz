#include "rawrecording.h"
#include "qzsettings.h"

#include <QDataStream>
#include <QFile>
#include <QJsonDocument>
#include <QSettings>
#include <QtEndian>

const QString RawRecording::fileSuffix = QStringLiteral(".mobraw");

namespace {

const QByteArray magic = QByteArrayLiteral("MOBRAW1\n");
// A block holds a few seconds. Larger sizes come from a damaged file.
const quint32 maxBlockSize = 16 * 1024 * 1024;

QByteArray encodeBlock(const QByteArray &content) {
    const QByteArray compressed = qCompress(content);
    QByteArray length(4, 0);
    qToBigEndian<quint32>(compressed.size(), length.data());
    return length + compressed;
}

// The content of the next block, empty at the end of the file and at a block that is cut off or damaged.
QByteArray readBlock(QFile &file) {
    const QByteArray length = file.read(4);
    if (length.size() < 4)
        return QByteArray();
    const quint32 size = qFromBigEndian<quint32>(length.constData());
    if (size <= 4 || size > maxBlockSize)
        return QByteArray();
    const QByteArray compressed = file.read(size);
    // qCompress puts the size of the content in front
    if (compressed.size() < int(size) || qFromBigEndian<quint32>(compressed.constData()) > maxBlockSize)
        return QByteArray();
    return qUncompress(compressed);
}

bool isFitnessCharacteristic(const QBluetoothUuid &characteristic) {
    bool ok;
    const quint16 id = characteristic.toUInt16(&ok);
    return ok && ((id >= 0x2ACC && id <= 0x2ADA) || // Fitness Machine Service
                  id == 0x2A37 ||                   // heart rate
                  id == 0x2A53 ||                   // running speed and cadence
                  id == 0x2A5B ||                   // cycling speed and cadence
                  id == 0x2A63);                    // cycling power
}

// The service of ICG bikes sends messages in packets of up to 20 bytes. Only the live values are test data, others
// can hold names. Their watts per kg are left out, they tell the weight.
class IcgLiveValues {
  public:
    /** Whether the packet belongs to a message with live values. */
    bool take(RawEvent &event) {
        static const QBluetoothUuid fromBike(QStringLiteral("6e400003-b5a3-f393-e0a9-e50e24dcca9e"));
        if (event.type != RawEvent::Packet || event.characteristic != fromBike)
            return false;
        if (event.data.startsWith(QByteArray::fromHex("ff1f0c")) && event.data.size() > wattPerKg) {
            m_missing = messageSize;
            m_removed = event.data.at(wattPerKg);
            event.data[wattPerKg] = 0;
        }
        const bool taken = event.data.size() <= m_missing;
        m_missing = taken ? m_missing - event.data.size() : 0;
        // The checksum, the last byte but one, would still tell it
        if (taken && m_missing == 0 && event.data.size() > 1)
            event.data[event.data.size() - 2] = char(event.data.at(event.data.size() - 2) ^ m_removed);
        return taken;
    }

  private:
    static constexpr int messageSize = 34, wattPerKg = 11;
    int m_missing = 0; // bytes of the message that are still to come
    char m_removed = 0;
};

bool openRecording(QFile &file) { return file.open(QIODevice::ReadOnly) && file.read(magic.size()) == magic; }

} // namespace

QJsonObject RawRecording::decodingSettings(const QString &trainer) {
    const QSettings settings;
    QJsonObject result;
    const auto number = [&](const QString &key, double defaultValue) {
        result[key] = settings.value(key, defaultValue).toDouble();
    };
    const auto flag = [&](const QString &key, bool defaultValue) {
        result[key] = settings.value(key, defaultValue).toBool();
    };
    const auto sensor = [&](const QString &key, const QString &defaultValue) {
        const bool chosen = !settings.value(key, defaultValue).toString().startsWith(QLatin1String("Disabled"));
        result[key] = chosen ? QStringLiteral("Sensor") : QStringLiteral("Disabled");
    };
    number(QZSettings::watt_gain, QZSettings::default_watt_gain);
    number(QZSettings::watt_offset, QZSettings::default_watt_offset);
    number(QZSettings::watt_max, QZSettings::default_watt_max);
    number(QZSettings::speed_gain, QZSettings::default_speed_gain);
    number(QZSettings::speed_offset, QZSettings::default_speed_offset);
    number(QZSettings::cadence_gain, QZSettings::default_cadence_gain);
    number(QZSettings::cadence_offset, QZSettings::default_cadence_offset);
    number(QZSettings::peloton_gain, QZSettings::default_peloton_gain);
    number(QZSettings::peloton_offset, QZSettings::default_peloton_offset);
    number(QZSettings::step_gain, QZSettings::default_step_gain);
    number(QZSettings::weight, QZSettings::default_weight);
    number(QZSettings::cadence_sensor_speed_ratio, QZSettings::default_cadence_sensor_speed_ratio);
    number(QZSettings::flywheel_filter, QZSettings::default_flywheel_filter);
    flag(QZSettings::continuous_moving, true); // the default the drivers use
    flag(QZSettings::heart_ignore_builtin, QZSettings::default_heart_ignore_builtin);
    flag(QZSettings::iconsole_elliptical, QZSettings::default_iconsole_elliptical);
    flag(QZSettings::gymstick_gx6_0_elliptical, QZSettings::default_gymstick_gx6_0_elliptical);
    flag(QZSettings::speed_power_based, QZSettings::default_speed_power_based);
    flag(QZSettings::treadmill_direct_distance, QZSettings::default_treadmill_direct_distance);
    flag(QZSettings::treadmill_direct_distance_increment, QZSettings::default_treadmill_direct_distance_increment);
    flag(QZSettings::power_sensor_as_treadmill, QZSettings::default_power_sensor_as_treadmill);
    flag(QZSettings::instant_power_on_pause, QZSettings::default_instant_power_on_pause);
    flag(QZSettings::garmin_companion, QZSettings::default_garmin_companion);
    sensor(QZSettings::cadence_sensor_name, QZSettings::default_cadence_sensor_name);
    sensor(QZSettings::power_sensor_name, QZSettings::default_power_sensor_name);
    sensor(QZSettings::heart_rate_belt_name, QZSettings::default_heart_rate_belt_name);
    const QString ftms = settings.value(QZSettings::ftms_elliptical, QZSettings::default_ftms_elliptical).toString();
    result[QZSettings::ftms_elliptical] = ftms.compare(trainer, Qt::CaseInsensitive) == 0;
    return result;
}

QByteArray RawRecording::encodeHeader(const QJsonObject &header) {
    return magic + encodeBlock(QJsonDocument(header).toJson(QJsonDocument::Compact));
}

QByteArray RawRecording::encodeEvents(const QList<RawEvent> &events, qint64 &lastMs) {
    QByteArray content;
    QDataStream stream(&content, QIODevice::WriteOnly);
    stream.setVersion(QDataStream::Qt_5_12);
    for (const RawEvent &event : events) {
        stream << quint8(event.type) << qint32(event.ms - lastMs) << event.characteristic << event.data;
        lastMs = event.ms;
    }
    return encodeBlock(content);
}

RawRecording RawRecording::read(const QString &path) {
    RawRecording recording;
    QFile file(path);
    if (!openRecording(file))
        return recording;
    recording.header = QJsonDocument::fromJson(readBlock(file)).object();

    qint64 ms = 0;
    for (QByteArray content = readBlock(file); !content.isEmpty(); content = readBlock(file)) {
        QDataStream stream(content);
        stream.setVersion(QDataStream::Qt_5_12);
        while (!stream.atEnd()) {
            RawEvent event;
            quint8 type;
            qint32 delta;
            stream >> type >> delta >> event.characteristic >> event.data;
            if (stream.status() != QDataStream::Ok)
                return recording;
            event.type = RawEvent::Type(type);
            event.ms = ms += delta;
            recording.events.append(event);
        }
    }
    return recording;
}

RawRecording RawRecording::testData() const {
    const auto withoutWeight = [](QJsonObject settings) {
        settings.remove(QZSettings::weight);
        return settings;
    };
    RawRecording result;
    result.header = header;
    result.header.remove(QStringLiteral("start"));
    result.header.remove(QStringLiteral("driverOrigin"));
    result.header[QStringLiteral("trainer")] = result.header.take(QStringLiteral("trainerWithoutAddress"));
    result.header[QStringLiteral("settings")] = withoutWeight(header[QStringLiteral("settings")].toObject());
    IcgLiveValues icg;
    for (RawEvent event : events) {
        if (event.type == RawEvent::Services)
            continue;
        if (event.type == RawEvent::Settings) {
            const QJsonObject settings = withoutWeight(QJsonDocument::fromJson(event.data).object());
            event.data = QJsonDocument(settings).toJson(QJsonDocument::Compact);
        }
        if ((event.type == RawEvent::Packet || event.type == RawEvent::Command || event.type == RawEvent::Earlier) &&
            !isFitnessCharacteristic(event.characteristic) && !icg.take(event))
            continue;
        result.events.append(event);
    }
    return result;
}

bool RawRecording::write(const QString &path) const {
    QFile file(path);
    qint64 lastMs = 0;
    const QByteArray content = encodeHeader(header) + encodeEvents(events, lastMs);
    return file.open(QIODevice::WriteOnly) && file.write(content) == content.size() && file.flush();
}

QJsonObject RawRecording::readHeader(const QString &path) {
    QFile file(path);
    return openRecording(file) ? QJsonDocument::fromJson(readBlock(file)).object() : QJsonObject();
}
