#ifndef MOBEATZ_PULSESOURCE_H
#define MOBEATZ_PULSESOURCE_H

#include <QString>

class bluetoothdevice;

/** The pulse of the last seconds, NaN without one. It does not depend on the connection of the trainer. */
double currentPulse(bluetoothdevice &device);

/** The heart rate from ANT+, 0 if it is switched off or silent. */
int antHeartRate();

/**
 * Where the shown pulse comes from: "Bluetooth" (belt), "ANT+", "Trainer", "Uhr", "Simulator", or empty without a pulse.
 * belt: bluetooth::heartRateDevice() or null.
 */
QString pulseSource(bluetoothdevice *trainer, bluetoothdevice *belt, int antHeartRate);

#endif // MOBEATZ_PULSESOURCE_H
