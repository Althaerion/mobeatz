#include "Tools/testsettings.h"
#include "viewchecks.h"

namespace {

/** The room of a view on the phone: status bar, camera and gesture bar, with and without the bar of the pulse control. */
struct Room {
    const char *name;
    QSize size;
    int left, top, bottom;
};
const QVector<Room> rooms{{"landscape", {952, 427}, 52, 52, 24},
                          {"landscape beside the pulse control", {736, 427}, 0, 52, 24},
                          {"landscape with a low status bar", {952, 427}, 80, 28, 0},
                          {"portrait", {427, 952}, 0, 52, 24},
                          {"portrait above the pulse control", {427, 815}, 0, 52, 0}};

class MobeatzInsetTest : public testing::TestWithParam<const char *> {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("MobeatzInset")};
};

} // namespace

TEST_P(MobeatzInsetTest, NumbersStayReadableAndApart) {
    settings.qsettings.clear();
    settings.qsettings.setValue(QStringLiteral("mobeatz/last_view"), QLatin1String(GetParam()));
    settings.qsettings.sync();
    settings.activate();
    LiveState live;
    StaticTrainer trainer(293, 185, 63, 26);
    trainer.setProperty(LiveState::simulatedProperty, true);
    trainer.setSeconds(160);
    live.update(&trainer);
    EvaluationState evaluation;
    for (const Room &room : rooms) {
        Page page("LiveFrame.qml", {{QStringLiteral("live"), QVariant::fromValue(&live)},
                                    {QStringLiteral("evaluation"), QVariant::fromValue(&evaluation)},
                                    {QStringLiteral("insetLeft"), room.left},
                                    {QStringLiteral("insetTop"), room.top},
                                    {QStringLiteral("insetBottom"), room.bottom}}, room.size);
        QTest::qWait(100);
        if (qEnvironmentVariableIsSet("MOBEATZ_SHOTS"))
            page.window.grabWindow().save(QDir(qEnvironmentVariable("MOBEATZ_SHOTS"))
                .filePath(QStringLiteral("rand-%1-%2x%3.png").arg(QLatin1String(GetParam())).arg(room.size.width()).arg(room.size.height())));
        const QVector<const char *> names{"badge", "pauseButton", "moreButton", "fieldTime", "field0", "field1", "field2", "field3",
                                         "floorName5", "floorName4", "floorName1", "floorLimits5", "floorLimits1"};
        const QRectF free(0, room.top, room.size.width(), room.size.height() - room.top - room.bottom);
        for (int i = 0; i < names.size(); i++) {
            QQuickItem *item = page[names.at(i)];
            if (!item || !item->isVisible())
                continue; // not every view has every field
            EXPECT_TRUE(free.adjusted(0, -1, 0, 1).contains(boxOf(item))) << names.at(i) << ", " << room.name;
            if (QQuickItem *number = findItem(item, QStringLiteral("number")))
                EXPECT_GE(number->property("fontInfo").value<QJSValue>().property(QStringLiteral("pixelSize")).toInt(), 24)
                    << names.at(i) << ", " << room.name;
            for (int k = 0; k < i; k++)
                if (page[names.at(k)] && page[names.at(k)]->isVisible())
                    EXPECT_FALSE(boxOf(page[names.at(k)]).intersects(boxOf(item)))
                        << names.at(i) << " over " << names.at(k) << ", " << room.name;
        }
    }
}

INSTANTIATE_TEST_SUITE_P(Views, MobeatzInsetTest, testing::Values("landscape", "orbit", "ladder", "poster", "core", "cycling", "comic", "horizont"));
