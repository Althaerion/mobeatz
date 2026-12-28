#include "icgbike.h"

#include "appfunctions.h"
#include "bodydata.h"
#include "heartzones.h"
#include "qzsettings.h"
#include "rawrecorder.h"

#include <QLowEnergyService>
#include <QSettings>
#include <cmath>

namespace {
enum MessageType { GetAllUserData = 1, SetAllUserData = 2, LiveValues = 12 };
constexpr char begin = char(0xFF), end = char(0x55);

char checksumOf(const QByteArray &bytes) {
    char checksum = 0;
    for (const char byte : bytes)
        checksum = char(checksum ^ byte);
    return checksum;
}

int number(const QByteArray &data, int at) { return uchar(data.at(at)) << 8 | uchar(data.at(at + 1)); }

bool ageEntered() {
    const QSettings settings;
    return settings.value(HeartZones::ageKey).toInt() > 0 ||
           (settings.contains(QZSettings::age) && settings.value(QZSettings::age).toInt() != int(QZSettings::default_age));
}
} // namespace

const QBluetoothUuid IcgBike::fromBike(QStringLiteral("6e400003-b5a3-f393-e0a9-e50e24dcca9e"));
const QBluetoothUuid IcgBike::toBike(QStringLiteral("6e400002-b5a3-f393-e0a9-e50e24dcca9e"));

IcgBike::UserData IcgBike::UserData::ofPerson(QStringList &missing) {
    const double ftp = BodyData::number(QZSettings::ftp), weight = BodyData::number(QZSettings::weight);
    if (std::isnan(ftp))
        missing.append(QStringLiteral("FTP"));
    if (std::isnan(weight))
        missing.append(QStringLiteral("Gewicht"));
    if (!ageEntered())
        missing.append(QStringLiteral("Alter"));
    if (!missing.isEmpty())
        return {};
    return {HeartZones::currentAge(), qRound(weight), qRound(ftp), HeartZones::current().maximum()};
}

QByteArray IcgBike::message(int type, const QByteArray &data) {
    QByteArray checked;
    checked.append(char(data.size() + 2)); // with type and checksum
    checked.append(char(type));
    checked.append(data);
    return begin + checked + checksumOf(checked) + end;
}

QByteArray IcgBike::userDataMessage(const UserData &user) {
    QByteArray data;
    data.append(char(0)); // the sex, but which one is 0?
    data.append(char(user.age));
    data.append(char(user.weight));
    data.append(char(2)); // the level of fitness, as in the known message
    data.append(char(user.ftp >> 8));
    data.append(char(user.ftp & 0xFF));
    data.append(char(user.maximumHeart));
    data.append(QByteArray::fromHex("014a4a")); // colors on, two initials of somebody ("JJ")
    return message(SetAllUserData, data);
}

void IcgBike::readIcg(const QBluetoothUuid &characteristic, const QByteArray &packet) {
    if (characteristic != fromBike)
        return;
    m_received += packet;
    while (true) {
        m_received.remove(0, m_received.contains(begin) ? m_received.indexOf(begin) : m_received.size());
        if (m_received.size() < 2)
            return;
        const int length = uchar(m_received.at(1)), whole = length + 3;
        if (length >= 2 && m_received.size() < whole)
            return;
        // With its own checksum the sum is 0. Else a packet is missing: look for the next beginning
        if (length < 2 || m_received.at(whole - 1) != end || checksumOf(m_received.mid(1, length + 1)) != 0) {
            m_received.remove(0, 1);
            continue;
        }
        const int type = m_received.at(2);
        const QByteArray message = m_received.left(whole), data = message.mid(3, length - 2);
        m_received.remove(0, whole);
        if (type == LiveValues && data.size() >= 4) {
            m_live = {number(data, 0), number(data, 2)};
            m_liveCount++;
        } else if (type == GetAllUserData && data.isEmpty()) {
            m_asked = true;
            if (recorder())
                recorder()->keep(fromBike, message);
            m_question.start();
            answer();
        }
    }
}

void IcgBike::answer() {
    if (!m_question.isValid())
        return;
    QStringList missing;
    const UserData person = UserData::ofPerson(missing);
    const bool wanted = AppFunctions::isOn(QStringLiteral("ftpTransfer")) && missing.isEmpty() && m_question.elapsed() < answerTime;
    if (wanted && !canWrite())
        return;
    m_question.invalidate();
    if (!wanted || !write(userDataMessage(person)))
        return;
    m_answered = person;
    m_answers++;
}

QLowEnergyService *IcgBike::service() const {
    const QList<QLowEnergyService *> services = bluetoothServices();
    for (int i = services.size() - 1; i >= 0; i--) // after a reconnection the old ones are still there
        if (services.at(i) && services.at(i)->state() != QLowEnergyService::InvalidService &&
            services.at(i)->characteristic(toBike).isValid())
            return services.at(i);
    return nullptr;
}

bool IcgBike::canWrite() const { return service() != nullptr; }

bool IcgBike::write(const QByteArray &message) {
    QLowEnergyService *service = this->service();
    if (!service)
        return false;
    const QLowEnergyCharacteristic characteristic = service->characteristic(toBike);
    if (recorder()) {
        recorder()->command(toBike, message);
        recorder()->keep(toBike, message);
    }
    // Without a response where the bike allows it, as in the one project that says it works (with an IC6)
    service->writeCharacteristic(characteristic, message,
                                 characteristic.properties() & QLowEnergyCharacteristic::WriteNoResponse
                                     ? QLowEnergyService::WriteWithoutResponse
                                     : QLowEnergyService::WriteWithResponse);
    return true;
}
