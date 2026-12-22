#include "screenshot.h"

#include <QApplication>
#include <QFont>
#include <QTimer>
#include <gtest/gtest.h>

// mobeatz-tests [Google Test options]
// mobeatz-tests --shot <page.qml or qrc:/...> <name>   screenshots of one page without a test
int main(int argc, char *argv[]) {
    qputenv("QT_SCALE_FACTOR", QByteArray::number(Screenshot::pixelRatio));

    ::testing::InitGoogleTest(&argc, argv);
    QApplication app(argc, argv);
    // The font of Android
    QFont font(QStringLiteral("Roboto"));
    font.setPixelSize(14);
    app.setFont(font);

    // The library is static, its resources have to be named: pages and icons of QZ (with the Material style), Mobeatz
    Q_INIT_RESOURCE(qml);
    Q_INIT_RESOURCE(icons);
    Q_INIT_RESOURCE(translations);
    Q_INIT_RESOURCE(mobeatz);

    QTimer::singleShot(0, [&]() {
        const QStringList arguments = app.arguments();
        if (arguments.size() == 4 && arguments.at(1) == QStringLiteral("--shot")) {
            const bool saved = Screenshot().save(QUrl::fromUserInput(arguments.at(2)), arguments.at(3));
            app.exit(saved ? 0 : 1);
            return;
        }
        app.exit(RUN_ALL_TESTS());
    });
    return app.exec();
}
