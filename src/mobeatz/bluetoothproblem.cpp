#include "bluetoothproblem.h"

#ifdef Q_OS_ANDROID
#include <QAndroidJniEnvironment>
#include <QAndroidJniObject>
#include <QStringList>
#include <QtAndroid>

namespace {

QStringList neededPermissions() {
    if (QtAndroid::androidSdkVersion() >= 31)
        return {QStringLiteral("android.permission.BLUETOOTH_SCAN"), QStringLiteral("android.permission.BLUETOOTH_CONNECT")};
    return {QStringLiteral("android.permission.ACCESS_FINE_LOCATION")};
}

QStringList missingPermissions() {
    QStringList missing;
    for (const QString &permission : neededPermissions()) {
        if (QtAndroid::checkPermission(permission) == QtAndroid::PermissionResult::Denied)
            missing.append(permission);
    }
    return missing;
}

void clearException() {
    QAndroidJniEnvironment environment;
    if (environment->ExceptionCheck())
        environment->ExceptionClear();
}

bool bluetoothOn() {
    const QAndroidJniObject adapter = QAndroidJniObject::callStaticObjectMethod(
        "android/bluetooth/BluetoothAdapter", "getDefaultAdapter", "()Landroid/bluetooth/BluetoothAdapter;");
    const bool on = adapter.isValid() && adapter.callMethod<jint>("getState") == 12; // STATE_ON
    clearException();
    return on;
}

// Android 12 and later: the permission BLUETOOTH_SCAN has neverForLocation, the location does not matter
bool locationOff() {
    const int version = QtAndroid::androidSdkVersion();
    if (version < 28 || version > 30)
        return false;
    const QAndroidJniObject service = QtAndroid::androidContext().callObjectMethod(
        "getSystemService", "(Ljava/lang/String;)Ljava/lang/Object;",
        QAndroidJniObject::fromString(QStringLiteral("location")).object<jstring>());
    const bool off = service.isValid() && !service.callMethod<jboolean>("isLocationEnabled");
    clearException();
    return off;
}

void openActivity(const QString &action, bool ofThisApp = false) {
    QAndroidJniObject intent("android/content/Intent", "(Ljava/lang/String;)V",
                             QAndroidJniObject::fromString(action).object<jstring>());
    if (ofThisApp) {
        const QString package =
            QtAndroid::androidContext().callObjectMethod("getPackageName", "()Ljava/lang/String;").toString();
        const QAndroidJniObject uri = QAndroidJniObject::callStaticObjectMethod(
            "android/net/Uri", "parse", "(Ljava/lang/String;)Landroid/net/Uri;",
            QAndroidJniObject::fromString(QStringLiteral("package:") + package).object<jstring>());
        intent.callObjectMethod("setData", "(Landroid/net/Uri;)Landroid/content/Intent;", uri.object());
    }
    QtAndroid::startActivity(intent, 0);
    clearException();
}

} // namespace

QString bluetoothProblem() {
    if (!missingPermissions().isEmpty())
        return QStringLiteral("permission");
    if (!bluetoothOn())
        return QStringLiteral("bluetooth");
    return locationOff() ? QStringLiteral("location") : QString();
}

void solveBluetoothProblem(const QString &problem) {
    if (problem == QLatin1String("bluetooth")) {
        openActivity(QStringLiteral("android.bluetooth.adapter.action.REQUEST_ENABLE"));
    } else if (problem == QLatin1String("location")) {
        openActivity(QStringLiteral("android.settings.LOCATION_SOURCE_SETTINGS"));
    } else if (problem == QLatin1String("permission")) {
        QtAndroid::requestPermissions(missingPermissions(), [](const QtAndroid::PermissionResultMap &results) {
            for (auto result = results.begin(); result != results.end(); ++result) {
                // Denied for good: Android does not ask any more, only the settings of the app are left
                if (result.value() == QtAndroid::PermissionResult::Denied &&
                    !QtAndroid::shouldShowRequestPermissionRationale(result.key())) {
                    openActivity(QStringLiteral("android.settings.APPLICATION_DETAILS_SETTINGS"), true);
                    return;
                }
            }
        });
    }
}

#else

QString bluetoothProblem() { return QString(); }
void solveBluetoothProblem(const QString &) {}

#endif
