#include "Tools/testsettings.h"
#include "devices/ypooelliptical/ypooelliptical.h"

#include <gtest/gtest.h>

// Friend of the driver, the name comes from tst/Devices/TestTreadmillHeartRate.cpp
class TreadmillHeartRateTestAccess {
  public:
    static void selectMatrix(ypooelliptical &device) { device.MX_AS = true; }
    static void feed(ypooelliptical &device, const QByteArray &packet) {
        device.processCharacteristic(QBluetoothUuid((quint16)0x2ACE), packet);
    }
};

// The phone (arm64) has an unsigned char, x86 a signed one. The driver builds the flags of a packet from chars:
// with a signed one, a flag byte from 0x80 on switches on all flags above it.
TEST(MobeatzCharTest, DecodesAFlagByteFrom0x80OnAsThePhoneDoes) {
    TestSettings settings(QStringLiteral("QZTests"), QStringLiteral("MobeatzChar"));
    settings.qsettings.clear();
    settings.activate();
    ypooelliptical device;
    TreadmillHeartRateTestAccess::selectMatrix(device);

    // Flags 0x000080: speed 5.00 km/h and resistance 25, no power. The last two bytes belong to no field.
    TreadmillHeartRateTestAccess::feed(device, QByteArray::fromHex("80 00 00 f4 01 19 00 64 00"));

    EXPECT_DOUBLE_EQ(5.0, device.currentSpeed().value());
    EXPECT_DOUBLE_EQ(25.0, device.currentResistance().value());
    EXPECT_DOUBLE_EQ(0.0, device.wattsMetric().value());
}
