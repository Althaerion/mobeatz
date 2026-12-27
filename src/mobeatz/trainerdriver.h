#ifndef MOBEATZ_TRAINERDRIVER_H
#define MOBEATZ_TRAINERDRIVER_H

#include <QString>

class QBluetoothAddress;
class QBluetoothDeviceInfo;

/**
 * The kind of a trainer (Geräteart) and with it the driver of QZ. QZ decides by the name, and takes some ellipticals for
 * treadmills. The choice of the person is stored in KnownTrainers and forgotten with the trainer.
 */
namespace TrainerDriver {
// The values in the settings, never change them
extern const QString automatic;    // as QZ decides, and an elliptical as soon as the trainer sends the data of one
extern const QString crossTrainer; // the elliptical driver with FTMS, as for a Matrix
extern const QString treadmill;
extern const QString cycling;

/** Property of the device: the elliptical driver was not taken because of the name. Set before deviceDiscovered(). */
constexpr char chosenProperty[] = "mobeatzCrossTrainer";
/** Property of the device: description(), for the raw recording. */
constexpr char originProperty[] = "mobeatzDriverOrigin";

enum Origin {
    NoChoice, // nobody has chosen, that means automatic
    ByName,   // for this device, found by its name with the serial number
    ByAddress,
    SameModel // for another device of the same model: preselected, not stored for this one
};

struct Choice {
    QString driver; // one of the values above
    Origin origin = NoChoice;
    bool sendsCrossTrainerData = false; // was seen before, this device
};

Choice choice(const QBluetoothAddress &trainer, const QString &name);
/** Stores the choice of the person for this device. */
void choose(const QBluetoothAddress &trainer, const QString &name, const QString &driver);
/** Automatic makes it an elliptical from now on. */
void crossTrainerDataSeen(const QBluetoothAddress &trainer, const QString &name);

/** The driver that bluetooth has to create whatever the name says: crossTrainer, treadmill or cycling. Empty if QZ
    decides, also where its driver for this name is one of the wanted kind. */
QString forced(const QBluetoothDeviceInfo &trainer);

/** For a forced "cycling": the trainer advertises cadence, power or the service of ICG, but not FTMS. ftmsbike would show
    the power at most, no cadence and no level. npecablebike knows these services. Without any service in the advertisement it
    is false, the others are only known after the connection. */
bool bikeWithoutFtms(const QBluetoothDeviceInfo &trainer);

/** One line for the log: the driver, where the choice came from, and only the end of the address. */
QString description(const QBluetoothAddress &trainer, const QString &name);

/** The level a trainer reports in the Cross Trainer Data (0x2ACE), as it shows it itself. Some send tenths, 110 is level
    11: only those whose recordings show it, by the Bluetooth name. The FTMS standard is no help, others send whole ones. */
double shownLevel(const QString &trainerName, double reported);
} // namespace TrainerDriver

#endif // MOBEATZ_TRAINERDRIVER_H
