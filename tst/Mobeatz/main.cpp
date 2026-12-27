#include "screenshot.h"

#include <QApplication>
#include <QFont>
#include <QTimer>
#include <csignal>
#include <execinfo.h>
#include <gtest/gtest.h>
#include <unistd.h>

// A crash shows in the log where it happened
static void showCrash(int number) {
    void *calls[60];
    backtrace_symbols_fd(calls, backtrace(calls, 60), STDERR_FILENO);
    signal(number, SIG_DFL);
    raise(number);
}

int runMainOfTheApp(int argc, char *argv[]); // quittests.cpp

// mobeatz-tests [Google Test options]
// mobeatz-tests --shot <page.qml or qrc:/...> <name>   screenshots of one page without a test
int main(int argc, char *argv[]) {
    qputenv("QT_SCALE_FACTOR", QByteArray::number(Screenshot::pixelRatio));

    signal(SIGSEGV, showCrash);
    signal(SIGABRT, showCrash);
    if (qEnvironmentVariableIsSet("MOBEATZ_MAIN"))
        return runMainOfTheApp(argc, argv);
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
