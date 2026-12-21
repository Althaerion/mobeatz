#include "screenshot.h"

#include <QFontInfo>
#include <QTemporaryDir>
#include <gtest/gtest.h>

namespace {

const QUrl page(QStringLiteral("qrc:/testpages/ScreenshotPage.qml"));

QVariantMap state(QObject &live) { return {{QStringLiteral("live"), QVariant::fromValue(&live)}}; }

} // namespace

TEST(MobeatzScreenshotTest, RendersAtTheResolutionOfThePixelInBothOrientations) {
    Screenshot screenshot;
    const QImage landscape = screenshot.render(page, Screenshot::Landscape);
    const QImage portrait = screenshot.render(page, Screenshot::Portrait);

    EXPECT_EQ(QSize(2856, 1280), landscape.size());
    EXPECT_EQ(QSize(1280, 2856), portrait.size());
    // The red square sits in the bottom right corner: the page fills the picture and nothing is cut off
    EXPECT_EQ(QColor(Qt::red), landscape.pixelColor(2850, 1274));
    EXPECT_EQ(QColor(Qt::red), portrait.pixelColor(1274, 2850));
}

TEST(MobeatzScreenshotTest, ShowsTheStateFilledInCpp) {
    Screenshot screenshot;
    QObject live;
    live.setObjectName(QStringLiteral("148 W"));
    const QImage first = screenshot.render(page, Screenshot::Landscape, state(live));
    EXPECT_EQ(first, screenshot.render(page, Screenshot::Landscape, state(live)));

    live.setObjectName(QStringLiteral("152 W"));
    EXPECT_NE(first, screenshot.render(page, Screenshot::Landscape, state(live)));
}

TEST(MobeatzScreenshotTest, SavesBothOrientationsUnderTheGivenName) {
    const QByteArray folderBefore = qgetenv("MOBEATZ_SHOTS");
    QTemporaryDir folder;
    qputenv("MOBEATZ_SHOTS", folder.path().toLocal8Bit());
    const bool saved = Screenshot().save(page, QStringLiteral("probe"));
    folderBefore.isNull() ? qunsetenv("MOBEATZ_SHOTS") : qputenv("MOBEATZ_SHOTS", folderBefore);

    EXPECT_TRUE(saved);
    EXPECT_EQ(QSize(2856, 1280), QImage(folder.filePath(QStringLiteral("probe-quer.png"))).size());
    EXPECT_EQ(QSize(1280, 2856), QImage(folder.filePath(QStringLiteral("probe-hochkant.png"))).size());
}

TEST(MobeatzScreenshotTest, ReportsAPageThatDoesNotLoad) {
    EXPECT_TRUE(Screenshot().render(QUrl(QStringLiteral("qrc:/testpages/Missing.qml")), Screenshot::Landscape).isNull());
}

TEST(MobeatzScreenshotTest, UsesTheFontOfAndroid) {
    EXPECT_EQ(QStringLiteral("Roboto"), QFontInfo(QFont()).family());
}
