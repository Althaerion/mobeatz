# Mobeatz. New .cpp and .h files in this folder are picked up when qmake runs, nothing to add here.
# QML files go into qml/ and get a line in mobeatz.qrc.

INCLUDEPATH += $$PWD

SOURCES += $$files($$PWD/*.cpp)
HEADERS += $$files($$PWD/*.h)
RESOURCES += $$PWD/mobeatz.qrc
