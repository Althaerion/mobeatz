#ifndef MOBEATZ_MEASUREMENTS_H
#define MOBEATZ_MEASUREMENTS_H

#include "devices/bluetoothdevice.h"

#include <QMap>
#include <gtest/gtest.h>

// What the screen and the training file take from a driver
inline QMap<QString, double> measurements(bluetoothdevice *device) {
    QMap<QString, double> values;
    const auto add = [&](const char *name, metric value) {
        values[name] = value.value();
        values[QString(name) + " average"] = value.average();
        values[QString(name) + " maximum"] = value.max();
    };
    add("speed", device->currentSpeed());
    add("cadence", device->currentCadence());
    add("resistance", device->currentResistance());
    add("watt", device->wattsMetric());
    add("heart", device->currentHeart());
    add("inclination", device->currentInclination());
    add("METS", device->currentMETS());
    values["distance"] = device->odometer();
    values["calories"] = device->calories().value();
    values["joule"] = device->jouls().value();
    values["elapsed"] = QTime(0, 0).secsTo(device->elapsedTime());
    values["moving"] = QTime(0, 0).secsTo(device->movingTime());
    return values;
}

inline void expectSame(const QMap<QString, double> &expected, bluetoothdevice *device) {
    ASSERT_NE(nullptr, device);
    const QMap<QString, double> actual = measurements(device);
    for (const QString &name : expected.keys())
        EXPECT_NEAR(expected[name], actual[name], 1e-9) << name.toStdString();
}

#endif // MOBEATZ_MEASUREMENTS_H
