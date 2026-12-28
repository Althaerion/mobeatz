#ifndef MOBEATZ_RAWRECORDER_H
#define MOBEATZ_RAWRECORDER_H

#include <QByteArray>
#include <QList>
#include <QScopedPointer>
#include <QString>

class DeviceReport;
class QBluetoothUuid;
class QLowEnergyService;
class bluetoothdevice;

/**
 * Records what a trainer sends and gets. Every bluetoothdevice has one, the drivers report to it.
 *
 * Events are collected and every few seconds appended to the file as one block, on a thread of its own. Without a
 * folder nothing is recorded (tests, other programs that use the library). A file begins with the services or the first
 * packet and with every further training of the same connection.
 *
 * bluetoothdevice.h includes this header: what is private belongs into the .cpp, a change here rebuilds all drivers.
 */
class RawRecorder {
  public:
    explicit RawRecorder(bluetoothdevice *device);
    ~RawRecorder();

    /** Where all recorders write, empty for not at all. */
    static void setFolder(const QString &folder);
    static QString folder();

    /** The driver has found these services at its trainer and reads them, without the ones it leaves out. What it gets
        stands in every file of this connection. */
    void services(const QList<QBluetoothUuid> &found, const QList<QLowEnergyService *> &read);
    const DeviceReport &deviceReport() const;
    /** The report is in the file, as far as the storage takes it (failing()). */
    bool deviceReportWritten() const;

    void packet(const QBluetoothUuid &characteristic, const QByteArray &data);
    void command(const QBluetoothUuid &characteristic, const QByteArray &data);
    /** This packet or command, which was just reported, also stands in every further file of this connection. Only the
        last one of each characteristic. */
    void keep(const QBluetoothUuid &characteristic, const QByteArray &data);
    /** The driver is about to update its metrics by its timer. */
    void tick();
    void paused(bool paused);
    /** The statistics were cleared for a new training. */
    void trainingStarted();
    /** The file of the current recording, empty until the first block is written. */
    QString file() const;
    /** Whether a recorder still writes to this file. */
    static bool isWriting(const QString &file);
    /** The evaluation mode now in use, called by Evaluation::setMode(). A change during the recording becomes an event. */
    void setMode(const QString &mode);
    /** The control by the pulse did something, PulseEvent::toString(). */
    void pulseControl(const QByteArray &event);

    /** The last block of a recorder could not be written, e.g. because the storage is full. It is kept and tried again. */
    static bool failing();

    /** Blocks until everything handed over so far is in the files. */
    static void waitForWrites();

    /** Set by RawReplay: the device gets its packets from a recording. It then counts as connected and records nothing. */
    void setReplaying();
    bool replaying() const;

  private:
    Q_DISABLE_COPY(RawRecorder)
    struct Private;
    QScopedPointer<Private> d;
};

#endif // MOBEATZ_RAWRECORDER_H
