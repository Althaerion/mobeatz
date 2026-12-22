#ifndef MOBEATZ_BLUETOOTHPROBLEM_H
#define MOBEATZ_BLUETOOTHPROBLEM_H

#include <QString>

/** Why the phone cannot find devices: "permission", "bluetooth" (off), "location" (off, Android 11 and older) or
 * empty. Always empty on other systems. */
QString bluetoothProblem();

/** Asks for the permission, for switching on Bluetooth, or opens the settings page. */
void solveBluetoothProblem(const QString &problem);

#endif // MOBEATZ_BLUETOOTHPROBLEM_H
