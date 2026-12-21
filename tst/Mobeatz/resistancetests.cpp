#include "Tools/testsettings.h"
#include "driveraccess.h"

#include <gtest/gtest.h>

namespace {

// The resistance writes of the driver, seen as the bytes it sends.
class MobeatzResistanceTest : public testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("MobeatzResistance")};

    void SetUp() override {
        settings.qsettings.clear();
        settings.activate();
    }

    static QByteArray sent(RecordingElliptical &device, resistance_t level) {
        device.written.clear();
        TreadmillHeartRateTestAccess::forceResistance(device, level);
        return device.written.value(0).toHex(' ');
    }
};

// Behaviour of QZ that Mobeatz leaves as it is, for every other device of this driver.
TEST_F(MobeatzResistanceTest, KeepsTheOneByteCommandOfOtherFtmsDevices) {
    for (auto mode : TreadmillHeartRateTestAccess::otherFtmsModes()) {
        RecordingElliptical device;
        TreadmillHeartRateTestAccess::select(device, mode);

        EXPECT_EQ("04 0a", sent(device, 1));
        EXPECT_EQ("04 fa", sent(device, 25));
        EXPECT_EQ("04 04", sent(device, 26));
        EXPECT_EQ("04 d0", sent(device, 72));
    }
}

TEST_F(MobeatzResistanceTest, KeepsTheCommandOfTheCustomProtocol) {
    RecordingElliptical device;

    EXPECT_EQ("02 44 05 01 00 3a 03", sent(device, 1));
    EXPECT_EQ("02 44 05 1a 00 53 03", sent(device, 26));
}

} // namespace

namespace {

class MobeatzMatrixResistanceTest : public MobeatzResistanceTest {
  protected:
    RecordingElliptical matrix;

    void SetUp() override {
        MobeatzResistanceTest::SetUp();
        TreadmillHeartRateTestAccess::selectMatrix(matrix);
    }
};

// Above 25 the level in tenths does not fit into one byte.
TEST_F(MobeatzMatrixResistanceTest, SendsLevel26InFull) { EXPECT_EQ("04 04 01", sent(matrix, 26)); }

// 72 is the highest level the driver asks for while the trainer reports no range.
TEST_F(MobeatzMatrixResistanceTest, SendsEveryLevelAsSixteenBitTenths) {
    EXPECT_EQ("04 0a 00", sent(matrix, 1));
    EXPECT_EQ("04 fa 00", sent(matrix, 25));
    EXPECT_EQ("04 d0 02", sent(matrix, 72));
}

// Minimum 5.0, maximum 30.0, increment 1.0
TEST_F(MobeatzMatrixResistanceTest, StaysWithinTheRangeTheTrainerReports) {
    TreadmillHeartRateTestAccess::feedResistanceRange(matrix, QByteArray::fromHex("32 00 2c 01 0a 00"));

    EXPECT_EQ("04 32 00", sent(matrix, 1));
    EXPECT_EQ("04 2c 01", sent(matrix, 30));
    EXPECT_EQ("04 2c 01", sent(matrix, 40));
}

TEST_F(MobeatzMatrixResistanceTest, TellsTheHighestLevel) {
    EXPECT_EQ(72, matrix.maxResistance());

    // Maximum 30.0
    TreadmillHeartRateTestAccess::feedResistanceRange(matrix, QByteArray::fromHex("0a 00 2c 01 0a 00"));
    EXPECT_EQ(30, matrix.maxResistance());

    // Maximum 100.0: the driver does not ask for more than 72
    TreadmillHeartRateTestAccess::feedResistanceRange(matrix, QByteArray::fromHex("0a 00 e8 03 0a 00"));
    EXPECT_EQ(72, matrix.maxResistance());

    RecordingElliptical other;
    TreadmillHeartRateTestAccess::feedResistanceRange(other, QByteArray::fromHex("0a 00 2c 01 0a 00"));
    EXPECT_EQ(100, other.maxResistance());
}

TEST_F(MobeatzMatrixResistanceTest, IgnoresAnUnusableRange) {
    // empty, too short, maximum below minimum, maximum below level 1
    for (const char *value : {"", "0a 00 2c 01", "2c 01 0a 00 0a 00", "00 00 05 00 0a 00"}) {
        TreadmillHeartRateTestAccess::feedResistanceRange(matrix, QByteArray::fromHex(value));

        EXPECT_EQ("04 d0 02", sent(matrix, 72)) << value;
    }
}

} // namespace
