#ifndef MOBEATZ_CONNECTIONGATE_H
#define MOBEATZ_CONNECTIONGATE_H

#include <QBluetoothAddress>
#include <QBluetoothDeviceInfo>

/**
 * Which found devices the class bluetooth may connect. Open, as in the tests of QZ, it changes nothing. Mobeatz closes
 * it: then only the trainer with the released address is connected, also after a break, and QZ's filter by name is
 * without effect.
 */
struct ConnectionGate {
    bool closed = false;
    QBluetoothAddress trainer; // null: none is released
    bool keepsBelt = false;    // bluetooth::restart() is for the trainer only
    QBluetoothAddress belt;    // null: the belt is chosen by its name only, in the settings of QZ

    bool allowsTrainer(const QBluetoothDeviceInfo &device) const {
        // The empty device stands for equipment chosen in the settings: simulator, USB, Wi-Fi, ANT+
        const bool standIn = device.address().isNull() && device.name().isEmpty();
        return !closed || standIn || (!trainer.isNull() && device.address() == trainer);
    }
    bool allowsBelt(const QBluetoothDeviceInfo &device) const {
        return !closed || belt.isNull() || device.address() == belt;
    }
};

#endif // MOBEATZ_CONNECTIONGATE_H
