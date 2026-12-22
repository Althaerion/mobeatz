#ifndef MOBEATZ_TRAININGIMPORT_H
#define MOBEATZ_TRAININGIMPORT_H

#include <QObject>
#include <QStringList>
#include <QTimer>
#include <QVariantMap>
#ifdef Q_OS_ANDROID
#include <QAndroidActivityResultReceiver>
#endif

class TrainingStore;

/**
 * Brings the trainings of FIT files into the store, one file at a time so that the pages can show the progress. The
 * files are only read. A training is known by the second it starts at, so an export and a backup of the same are one.
 */
class TrainingImport : public QObject
#ifdef Q_OS_ANDROID
    , private QAndroidActivityResultReceiver
#endif
{
    Q_OBJECT
    /** The files chosen in the system dialog are being copied. */
    Q_PROPERTY(bool copying READ copying NOTIFY changed)
    Q_PROPERTY(bool running READ running NOTIFY changed)
    Q_PROPERTY(int done READ done NOTIFY changed)
    Q_PROPERTY(int total READ total NOTIFY changed)
    /**
     * Empty before an import. added and duplicates (number of files), damaged (their names), empty (without any
     * movement), deleted (trainings left out because they were deleted), failed (could not be stored).
     */
    Q_PROPERTY(QVariantMap result READ result NOTIFY changed)

  public:
    explicit TrainingImport(TrainingStore *store);

    bool copying() const { return m_copying; }
    bool running() const { return m_timer.isActive(); }
    int done() const { return m_done; }
    int total() const { return m_files.size(); }
    QVariantMap result() const;

    /**
     * device: "crosstrainer" or "laufband", for all of them. copies: a folder with copies of the files that were made
     * for this import, removed by close().
     */
    Q_INVOKABLE void start(const QStringList &files, const QString &device, const QString &copies = QString());
    /** Brings back what result() counts as deleted. */
    Q_INVOKABLE void restoreDeleted();
    /** Forgets the result. */
    Q_INVOKABLE void close();
    /** Asks for a folder or for files with the dialog of the system and imports them. Only on Android. */
    Q_INVOKABLE void pick(bool folder, const QString &device);

  signals:
    void changed();

  private:
    void next();
    void run(const QStringList &files);

    TrainingStore *m_store;
    QTimer m_timer;
    QStringList m_files;
    QStringList m_deletedFiles; // of deleted trainings, until the person has decided
    QStringList m_deletedIds;
    QStringList m_damaged;
    QString m_device;
    QString m_copies;
    int m_done = 0;
    int m_added = 0;
    int m_duplicates = 0;
    int m_empty = 0;
    int m_failed = 0;
    bool m_started = false;
    bool m_copying = false;
#ifdef Q_OS_ANDROID
    void handleActivityResult(int request, int result, const QAndroidJniObject &data) override;
    void copy(const QAndroidJniObject &data);
    QString m_pickedDevice;
#endif
};

#endif // MOBEATZ_TRAININGIMPORT_H
