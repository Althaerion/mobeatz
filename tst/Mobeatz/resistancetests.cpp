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

// The bytes of QZ for every other device of this driver. From level 26 on the tenths would not fit into the one byte:
// "04 04" would be level 0.4.
TEST_F(MobeatzResistanceTest, OtherFtmsDevicesKeepTheirOneByteAndEndAtLevel25) {
    for (auto mode : TreadmillHeartRateTestAccess::otherFtmsModes()) {
        RecordingElliptical device;
        TreadmillHeartRateTestAccess::select(device, mode);

        EXPECT_EQ("04 0a", sent(device, 1));
        EXPECT_EQ("04 fa", sent(device, 25));
        EXPECT_EQ("04 fa", sent(device, 26));
        EXPECT_EQ("04 fa", sent(device, 72));
        EXPECT_EQ(25, device.maxResistance()) << "for the bar, plans and controls";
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
    // Minimum 1.0, maximum 72.0, increment 1.0
    void reportLevelsTo72() {
        TreadmillHeartRateTestAccess::feedResistanceRange(matrix, QByteArray::fromHex("0a 00 d0 02 0a 00"));
    }
};

// Above 25 the level in tenths does not fit into one byte.
TEST_F(MobeatzMatrixResistanceTest, SendsLevel26InFull) {
    reportLevelsTo72();
    EXPECT_EQ("04 04 01", sent(matrix, 26));
}

TEST_F(MobeatzMatrixResistanceTest, SendsEveryLevelAsSixteenBitTenths) {
    reportLevelsTo72();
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
    EXPECT_EQ(25, matrix.maxResistance()) << "the trainer reports no range";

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

        EXPECT_EQ("04 fa 00", sent(matrix, 72)) << value;
    }
}

} // namespace

// ---- A trainer that understands only the older command with one byte

namespace {

using Access = TreadmillHeartRateTestAccess;

class MobeatzResistanceFallbackTest : public MobeatzResistanceTest {
  protected:
    RecordingElliptical trainer;

    void SetUp() override {
        MobeatzResistanceTest::SetUp();
        connect(trainer);
        Access::selectMatrix(trainer);
        // Minimum 1.0, maximum 72.0, increment 1.0
        Access::feedResistanceRange(trainer, QByteArray::fromHex("0a 00 d0 02 0a 00"));
    }
    static void connect(RecordingElliptical &device) { Access::connectWithoutBluetooth(device); }
    /** What the driver sends for this level, by its timer. */
    static QString command(RecordingElliptical &device, int level) {
        device.changeResistance(level);
        return next(device);
    }
    QString command(int level) { return command(trainer, level); }
    /** What the timer sends without a new request. */
    static QString next(RecordingElliptical &device) {
        device.written.clear();
        Access::update(device);
        QStringList commands;
        for (const QByteArray &bytes : qAsConst(device.written))
            commands << QString::fromLatin1(bytes.toHex(' '));
        return commands.join(QStringLiteral(", "));
    }
    QString next() { return next(trainer); }
    void answer(const char *bytes) { Access::answer(trainer, bytes); }
};

TEST_F(MobeatzResistanceFallbackTest, RepeatsARefusedLevelInOneByteAndStaysWithIt) {
    EXPECT_EQ("04 78 00", command(12));
    answer("80 04 03"); // invalid parameter
    EXPECT_EQ("04 78", next());
    answer("80 04 01");
    EXPECT_EQ("", next());
    EXPECT_EQ("04 c8", command(20));
}

TEST_F(MobeatzResistanceFallbackTest, OneByteEndsAtLevel25) {
    command(12);
    EXPECT_EQ(72, trainer.maxResistance());
    answer("80 04 03");
    next();
    EXPECT_EQ(25, trainer.maxResistance());
    EXPECT_EQ("04 fa", command(30));
}

TEST_F(MobeatzResistanceFallbackTest, ALevelAbove25HasNoOlderCommand) {
    EXPECT_EQ("04 2c 01", command(30));
    answer("80 04 03");
    EXPECT_EQ("", next());
    EXPECT_EQ("04 78 00", command(12));
    answer("80 04 03");
    EXPECT_EQ("04 78", next());
}

TEST_F(MobeatzResistanceFallbackTest, AskingForANewLevelMeanwhileWins) {
    command(12);
    answer("80 04 03");
    EXPECT_EQ("04 96", command(15));
    EXPECT_EQ("", next());
}

// The trainer understands the format, it refuses for another reason
TEST_F(MobeatzResistanceFallbackTest, KeepsAFormatThatWasAcceptedOnce) {
    command(12);
    answer("80 04 01");
    command(15);
    answer("80 04 04");
    EXPECT_EQ("", next());
    EXPECT_EQ("04 a0 00", command(16));
}

TEST_F(MobeatzResistanceFallbackTest, TriesTheOlderCommandOnlyOnce) {
    command(12);
    answer("80 04 03");
    next();
    answer("80 04 03");
    EXPECT_EQ("", next());
    EXPECT_EQ("04 2c 01", command(30));
    EXPECT_EQ("04 78 00", command(12));
    answer("80 04 03");
    EXPECT_EQ("", next());
}

TEST_F(MobeatzResistanceFallbackTest, BeginsAnewWithEveryConnection) {
    command(12);
    answer("80 04 03");
    next();
    Access::loseConnection(trainer);
    Access::connectWithoutBluetooth(trainer);
    EXPECT_EQ("04 78 00", command(12));
}

TEST_F(MobeatzResistanceFallbackTest, IgnoresOtherAnswers) {
    answer("80 04 03"); // nothing was sent yet
    command(12);
    for (const char *bytes : {"80 00 04", "80 04", "80", "", "07 04 03"})
        answer(bytes);
    EXPECT_EQ("", next());
    EXPECT_EQ("04 96 00", command(15));
}

TEST_F(MobeatzResistanceFallbackTest, OtherDevicesSendTheSameBytesAfterARefusal) {
    for (auto mode : Access::otherFtmsModes()) {
        RecordingElliptical device;
        connect(device);
        Access::select(device, mode);
        // The driver polls SOLE_E25 with the commands of the custom protocol
        const QString poll = next(device);
        command(device, 12);
        Access::answer(device, "80 04 03");
        EXPECT_EQ(poll.isEmpty(), next(device).isEmpty());
        EXPECT_TRUE(command(device, 26).endsWith("04 fa"));
        EXPECT_EQ(25, device.maxResistance());
    }
}

} // namespace
