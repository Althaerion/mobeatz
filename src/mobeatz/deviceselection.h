#ifndef MOBEATZ_DEVICESELECTION_H
#define MOBEATZ_DEVICESELECTION_H

#include "bluetoothproblem.h"
#include "devicelist.h"
#include "traininghandover.h"

#include <QObject>
#include <QVariantMap>

#include <functional>
#include <memory>

class bluetooth;
class bluetoothdevice;

/**
 * Which trainer and which belt are used. Closes the gate of bluetooth: only what is chosen here is connected.
 * update() has to be called about once a second.
 */
class DeviceSelection : public QObject {
    Q_OBJECT
    Q_PROPERTY(DeviceList *trainers READ trainers CONSTANT)
    Q_PROPERTY(DeviceList *belts READ belts CONSTANT)
    /** The page with the lists is shown: search without long pauses. */
    Q_PROPERTY(bool open READ open WRITE setOpen NOTIFY changed)
    Q_PROPERTY(bool searching READ searching NOTIFY changed)
    /** The search has been running for a while: an empty list means that nothing is there. */
    Q_PROPERTY(bool searchedLong READ searchedLong NOTIFY changed)
    /** Why nothing can be found: "permission", "bluetooth", "location" or empty. */
    Q_PROPERTY(QString problem READ problem NOTIFY changed)

    /** The chosen trainer, empty without one. Kept while the connection is broken. */
    Q_PROPERTY(QString trainerAddress READ trainerAddress NOTIFY changed)
    Q_PROPERTY(QString trainerName READ trainerName NOTIFY changed)
    /** The chosen trainer does not answer. The app goes on trying. */
    Q_PROPERTY(bool trainerSilent READ trainerSilent NOTIFY changed)
    /** For half a minute of a running training there is no connection: time to offer another trainer. */
    Q_PROPERTY(bool lostLong READ lostLong NOTIFY changed)
    /** The kind of the chosen trainer, see TrainerDriver. */
    Q_PROPERTY(QString trainerDriver READ trainerDriver NOTIFY changed)
    /** It was chosen for another trainer of the same model and is not stored for this one. */
    Q_PROPERTY(bool driverPreselected READ driverPreselected NOTIFY changed)
    /** The trainer sent the data of an elliptical, although its name says treadmill. */
    Q_PROPERTY(bool crossTrainerSeen READ crossTrainerSeen NOTIFY changed)
    /** Whether the Bluetooth services of the connected trainer are in the raw recording, as the page tells it. Empty for
        drivers that do not report them. */
    Q_PROPERTY(QString deviceReport READ deviceReport NOTIFY changed)
    /** Set by the page: a training runs or is paused. Another driver or trainer then goes on with it. */
    Q_PROPERTY(bool training READ training WRITE setTraining NOTIFY changed)
    /** Address: day of the last connection. */
    Q_PROPERTY(QVariantMap knownTrainers READ knownTrainers NOTIFY changed)
    /** Connects a known trainer without a tap. */
    Q_PROPERTY(bool automatic READ automatic WRITE setAutomatic NOTIFY changed)

    /** The chosen belt. Without an address it was chosen in the settings of QZ. */
    Q_PROPERTY(QString beltAddress READ beltAddress NOTIFY changed)
    Q_PROPERTY(QString beltName READ beltName NOTIFY changed)
    Q_PROPERTY(bool beltConnected READ beltConnected NOTIFY changed)

  public:
    explicit DeviceSelection(bluetooth *manager, QObject *parent = nullptr);

    DeviceList *trainers() { return &m_trainers; }
    DeviceList *belts() { return &m_belts; }
    bool open() const { return m_open; }
    void setOpen(bool open);
    bool searching() const;
    bool searchedLong() const { return m_searchedLong; }
    QString problem() const { return m_problem; }
    QString trainerAddress() const;
    QString trainerName() const { return m_trainerName; }
    bool trainerSilent() const { return m_trainerSilent; }
    bool lostLong() const { return m_lostLong; }
    QString trainerDriver() const;
    bool driverPreselected() const;
    bool crossTrainerSeen() const;
    QString deviceReport() const { return m_deviceReport; }
    bool training() const { return m_training; }
    void setTraining(bool training);
    QVariantMap knownTrainers() const;
    bool automatic() const;
    void setAutomatic(bool automatic);
    QString beltAddress() const;
    QString beltName() const;
    bool beltConnected() const;

    /** Connects this trainer of the list, instead of the connected one. A running training goes on. */
    Q_INVOKABLE void chooseTrainer(const QString &address);
    /** Disconnects. Nothing is connected until the next choice, also not automatically. A running training is kept for
        that. */
    Q_INVOKABLE void releaseTrainer();
    /** Keeps this kind for the chosen trainer and connects it anew. A running training goes on. */
    Q_INVOKABLE void chooseDriver(const QString &driver);
    /** Connects the chosen trainer anew. A running training goes on. */
    void reconnect();
    /** Deletes what is stored for a known trainer. Not for the chosen one, it would be known again at once. */
    Q_INVOKABLE void forgetTrainer(const QString &address);
    Q_INVOKABLE void chooseBelt(const QString &address);
    /** The pulse comes from the trainer or from ANT+. */
    Q_INVOKABLE void chooseNoBelt();
    /** Asks for the permission or opens the settings of the phone. */
    Q_INVOKABLE void solveProblem() { solveBluetoothProblem(m_problem); }

    /** Looks after search, connection and lists. device: the one of bluetooth or null, now: ms since 1970. */
    void update(bluetoothdevice *device, qint64 now);

    /** Replaced in tests. */
    std::function<QString()> problemOfPhone = bluetoothProblem;

  signals:
    void changed();
    /** Comes before a trainer is connected: a simulation has to end. */
    void trainerWanted();

  private:
    void connectKnownTrainer();
    /** Another driver for this trainer goes on with the training. */
    void handOver(const TrainingHandover &training, const QBluetoothDeviceInfo &trainer);
    void connectBelt(bluetoothdevice *device);
    void search(bool connected);
    void emitChanges();

    bluetooth *m_manager;
    DeviceList m_trainers, m_belts;
    QString m_trainerName, m_problem, m_deviceReport;
    bool m_open = false, m_searchedLong = false, m_trainerSilent = false;
    bool m_training = false;
    bool m_lostLong = false;
    std::unique_ptr<TrainingHandover> m_released; // the running training, while no trainer is chosen
    bool m_waitForChoice = false; // the user has let go of a trainer: no automatic connection
    bool m_wasConnected = false;  // since the trainer was chosen
    int m_beltSearches = 0;       // since the last choice
    // Times as in update()
    qint64 m_now, m_openSince = 0, m_lastSearch = 0, m_lastTry = 0, m_silentSince = 0, m_lostSince = 0;
    qint64 m_connectedSince = 0, m_lastBeltSearch = 0;
    QVariantList m_shown; // what the last changed() told
};

#endif // MOBEATZ_DEVICESELECTION_H
