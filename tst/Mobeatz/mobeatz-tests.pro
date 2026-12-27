# Tests of Mobeatz. New .cpp and .h files in this folder are picked up when qmake runs, nothing to add here.
# Built and started by tools/mobeatz/test.sh.
GOOGLETEST_DIR = $$PWD/../googletest

include(../../defaults.pri)
include(../gtest_dependency.pri)

TEMPLATE = app
TARGET = mobeatz-tests
QT += testlib quickcontrols2
CONFIG += console c++17 thread
CONFIG -= app_bundle

INCLUDEPATH += $$PWD/.. $$PWD/../../src $$PWD/../../src/devices $$PWD/../../src/fit-sdk $$PWD/../../src/mobeatz
INCLUDEPATH += $$OUT_PWD/../../src # qz_build_info.h, for main.cpp in quittests.cpp
DEPENDPATH += $$PWD/../../src $$PWD/../../src/devices $$PWD/../../src/mobeatz

SOURCES += $$files($$PWD/*.cpp) ../Tools/testsettings.cpp ../Devices/devicediscoveryinfo.cpp
HEADERS += $$files($$PWD/*.h) ../Tools/testsettings.h ../Devices/devicediscoveryinfo.h
RESOURCES += testpages.qrc

LIBS += -L$$OUT_PWD/../../src/ -lqdomyos-zwift
PRE_TARGETDEPS += $$OUT_PWD/../../src/libqdomyos-zwift.a
