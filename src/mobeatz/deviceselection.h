#ifndef MOBEATZ_DEVICESELECTION_H
#define MOBEATZ_DEVICESELECTION_H

#include "bluetoothproblem.h"
#include "devicelist.h"

#include <QObject>
#include <QVariantMap>

#include <functional>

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
    QVariantMap knownTrainers() const;
    bool automatic() const;
    void setAutomatic(bool automatic);
    QString beltAddress() const;
    QString beltName() const;
    bool beltConnected() const;

    /** Connects this trainer of the list, instead of the connected one. */
    Q_INVOKABLE void chooseTrainer(const QString &address);
    /** Disconnects. Nothing is connected until the next choice, also not automatically. */
    Q_INVOKABLE void releaseTrainer();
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
    void connectBelt(bluetoothdevice *device);
    void search(bool connected);
    void emitChanges();

    bluetooth *m_manager;
    DeviceList m_trainers, m_belts;
    QString m_trainerName, m_problem;
    bool m_open = false, m_searchedLong = false, m_trainerSilent = false;
    bool m_waitForChoice = false; // the user has let go of a trainer: no automatic connection
    bool m_wasConnected = false;  // since the trainer was chosen
    int m_beltSearches = 0;       // since the last choice
    // Times as in update()
    qint64 m_now, m_openSince = 0, m_lastSearch = 0, m_lastTry = 0, m_silentSince = 0;
    qint64 m_connectedSince = 0, m_lastBeltSearch = 0;
    QVariantList m_shown; // what the last changed() told
};

#endif // MOBEATZ_DEVICESELECTION_H
