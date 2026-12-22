#include "pulsesource.h"

#include "devices/heartratebelt/heartratebelt.h"
#include "livestate.h"
#include "qzsettings.h"
#ifdef Q_OS_ANDROID
#include "keepawakehelper.h"
#endif

#include <QSettings>

namespace {
constexpr int silentAfterSeconds = 10; // as heartratebelt

bool isOn(const QString &setting) { return QSettings().value(setting, false).toBool(); }
} // namespace

int antHeartRate() {
#ifdef Q_OS_ANDROID
    if (isOn(QZSettings::ant_heart))
        return KeepAwakeHelper::heart();
#endif
    return 0;
}

QString pulseSource(bluetoothdevice *trainer, bluetoothdevice *belt, int antHeartRate) {
    if (!trainer || !(trainer->currentHeart().value() > 0))
        return QString();
    if (trainer->property(LiveState::simulatedProperty).toBool())
        return QStringLiteral("Simulator");
    if (const heartratebelt *sensor = qobject_cast<heartratebelt *>(belt)) {
        if (sensor->lastHeartRateTime.isValid() &&
            sensor->lastHeartRateTime.secsTo(QDateTime::currentDateTime()) <= silentAfterSeconds)
            return QStringLiteral("Bluetooth");
    }
    if (antHeartRate > 0)
        return QStringLiteral("ANT+");
    return isOn(QZSettings::garmin_companion) ? QStringLiteral("Uhr") : QStringLiteral("Trainer");
}
