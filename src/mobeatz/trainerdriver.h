#ifndef MOBEATZ_TRAINERDRIVER_H
#define MOBEATZ_TRAINERDRIVER_H

#include <QString>

class QBluetoothAddress;

/**
 * Which driver of QZ a trainer gets, chosen for its address. QZ decides by the name, and takes some ellipticals for
 * treadmills. The choice belongs to KnownTrainers and is forgotten with the trainer.
 */
namespace TrainerDriver {
// The values in the settings, never change them
extern const QString automatic;    // as QZ decides
extern const QString crossTrainer; // the elliptical driver with FTMS, as for a Matrix

/** Property of the device: its driver was chosen by the user. Set before deviceDiscovered(). */
constexpr char chosenProperty[] = "mobeatzCrossTrainer";

/** Empty as long as the user has not chosen, that means automatic. */
QString choice(const QBluetoothAddress &trainer);
void choose(const QBluetoothAddress &trainer, const QString &driver);
bool isCrossTrainer(const QBluetoothAddress &trainer);

/** The trainer reports its levels in tenths in the Cross Trainer Data (0x2ACE): 110 is level 11. Only for trainers whose
    recordings show it, by the Bluetooth name. The FTMS standard is no help, others send whole levels. */
bool levelsInTenths(const QString &trainerName);
} // namespace TrainerDriver

#endif // MOBEATZ_TRAINERDRIVER_H
