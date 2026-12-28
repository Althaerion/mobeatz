#ifndef MOBEATZ_TRAININGSTORE_H
#define MOBEATZ_TRAININGSTORE_H

#include "bluetoothdevicetype.h"
#include "training.h"
#include "trainingcomparison.h"
#include "trainingimport.h"
#include "trainingsummary.h"

#include <QObject>
#include <QSqlDatabase>
#include <QVariantMap>

class LiveState;

/**
 * All trainings of Mobeatz. What a FIT file cannot hold is in mobeatz.sqlite, the files are next to it in the folder
 * "Trainings", one per training. The database of QZ (ddb.sqlite) is not touched, it is only a cache.
 */
class TrainingStore : public QObject {
    Q_OBJECT
    /** All tags in use, sorted. */
    Q_PROPERTY(QStringList tags READ tags NOTIFY changed)
    /** The training a crash cut off: title, seconds, simulated. Empty without one. */
    Q_PROPERTY(QVariantMap recoverable READ recoverable NOTIFY recoverableChanged)
    /** Brings trainings in from files. */
    Q_PROPERTY(TrainingImport *importer READ importer CONSTANT)
    /** Compares them and follows them over the weeks. */
    Q_PROPERTY(TrainingComparison *comparison READ comparison CONSTANT)
    /** What the training that has just ended has brought. */
    Q_PROPERTY(TrainingSummary *summary READ summary CONSTANT)

  public:
    /** exportFolder: where QZ writes, its backups are read from there. */
    explicit TrainingStore(const QString &folder = defaultFolder(), const QString &exportFolder = QString(),
                           QObject *parent = nullptr);
    ~TrainingStore();

    /** Documents/Mobeatz, where it stays when the app is removed. */
    static QString defaultFolder();

    /** Newest first, with the simulated ones. */
    QList<TrainingInfo> all() const;
    /** Empty id if unknown. */
    TrainingInfo info(const QString &id) const;
    /**
     * The training with its courses, the corrections applied. The only source for whatever evaluates a training.
     * Not valid if its file is missing.
     */
    Training load(const QString &id) const;
    /** Sets columns of the table trainings, the others stay. */
    bool set(const QString &id, const QVariantMap &columns);

    /**
     * Called some times a second: notes what finish() and a recovery need to know. recording: file of RawRecorder,
     * modes: Evaluation::changes(). plan: what the training will have in its column plan. now: ms since 1970.
     * resume: ResumeState::toString().
     */
    void track(const LiveState &live, const QString &recording, const QVector<Evaluation::Change> &modes = {},
               const QString &plan = QString(), qint64 now = QDateTime::currentMSecsSinceEpoch(),
               const QString &resume = QString());

    /** The training that can go on (Fortsetzen) on such a machine: the last one, for an hour after its last value.
        Empty id without one. now: ms since 1970. */
    TrainingInfo resumable(BLUETOOTH_TYPE machine, bool simulated,
                           qint64 now = QDateTime::currentMSecsSinceEpoch()) const;
    /** Whether it can go on at this time, on the machine in its ResumeState. */
    static bool canGoOn(const TrainingInfo &info, qint64 now = QDateTime::currentMSecsSinceEpoch());
    /** What a crash has cut off and recover() will store. Empty id without. */
    TrainingInfo interrupted() const { return m_interrupted.info; }
    /** A training has begun and is not finished. */
    bool tracking() const { return m_begin != 0; }
    /** It is one that was stored before and goes on. */
    bool resuming() const { return !m_context.resumed.isEmpty(); }
    /** Its file, for resuming. */
    QString pathOf(const QString &id) const;
    /**
     * From now on track() and finish() are about this training. The time since its last value becomes a pause. It stays
     * stored as it is until a longer export replaces it. False if there is none with this id.
     */
    bool resume(const QString &id, qint64 now = QDateTime::currentMSecsSinceEpoch());

    /** After LiveState::goBackTo(): what came after this second was a pause. Before track(). */
    void goBackTo(int second, qint64 now = QDateTime::currentMSecsSinceEpoch());

    QStringList tags() const;
    QVariantMap recoverable() const;
    TrainingImport *importer() const { return m_importer; }
    TrainingComparison *comparison() const { return m_comparison; }
    TrainingSummary *summary() const { return m_summary; }

    /** What was computed of the courses, by id, with the corrections. Missing where it has to be computed (again). */
    QHash<QString, TrainingFigures> figures() const;
    /** The same as it is stored. Reading the text takes long with many trainings, any thread can do it. */
    struct StoredFigures {
        QString data;
        double powerFactor;
        TrainingFigures read() const;
    };
    QHash<QString, StoredFigures> storedFigures() const;
    /** figures: of the file with this many seconds, without corrections. Does not count as a change. */
    void setFigures(const QString &id, int seconds, const TrainingFigures &figures);

    /** filter: from, to (dates, both included), kind, tag, simulated (true: also those). All can be left out. */
    Q_INVOKABLE QVariantList find(const QVariantMap &filter) const;
    /** All of one training for its page. "valid" is false if its file is missing. */
    Q_INVOKABLE QVariantMap details(const QString &id) const;
    /** name, kind, tags (text with commas), note, effort, device. What is left out stays. */
    Q_INVOKABLE bool edit(const QString &id, const QVariantMap &values);
    /** Deletes the training with its files. False if nothing was deleted. */
    Q_INVOKABLE bool remove(const QString &id, bool withRecording);
    /**
     * What the factors on watts and cadence would make of the values in the file: averagePower, highestPower,
     * averageCadence, efficiency, each also with "Before" (as in the file), and the course "power".
     */
    Q_INVOKABLE QVariantMap preview(const QString &id, double powerFactor, double cadenceFactor) const;
    /** Applies factors to all evaluations, the file stays. 1 and 1 take them back. False if not between 0.1 and 10. */
    Q_INVOKABLE bool correct(const QString &id, double powerFactor, double cadenceFactor);
    /** Out of comparisons and trends, or back in. */
    Q_INVOKABLE bool exclude(const QString &id, bool excluded);
    /** Stores what a crash has cut off, a resumed training becomes longer. Returns its id, empty if that failed. */
    Q_INVOKABLE QString recover();
    Q_INVOKABLE void discardRecoverable();

    /** Brings a database to the last of the steps. PRAGMA user_version counts them. */
    static bool migrate(QSqlDatabase &database, const QVector<QStringList> &steps = schema());
    /** Never change a step that was released, append one. */
    static QVector<QStringList> schema();

  public slots:
    /** QZ has exported the training. Every export of a training ends in the same entry. Returns its id. */
    QString finish(const QString &fitFile);

  signals:
    void changed();
    void recoverableChanged();
    /** A training was added that was not there before. */
    void finished(const QString &id);
    /** A training that a crash had cut off was added. Another one may be running, what is set now belongs to that. */
    void recovered(const QString &id);
    /** A longer export has replaced the file of a training. */
    void extended(const QString &id);

  private:
    mutable Training m_previewed; // of preview(), until something changes
    /** The trainings of a query on the table trainings. */
    QList<TrainingInfo> read(QSqlQuery query) const;
    friend class Backup;
    friend class TrainingImport;
    friend class TrainingComparison;
    friend class TrainingSummary;
    friend class EarlierTrainings;
    friend class PulseLearner;

    /** What is known of the running training besides its values. */
    struct Context {
        bool simulated = false;
        QVector<int> zoneLimits;
        int ftp = 0;
        QStringList recordings;
        QStringList modes; // "second id"
        QStringList pulseControl; // PulseEvent::toString()
        QStringList pauses; // "second duration"
        QString plan; // as in the table trainings
        QString templateId;
        QString resume; // ResumeState::toString()
        QString resumed; // the id of the stored training that goes on, else empty
        bool operator==(const Context &other) const {
            return simulated == other.simulated && zoneLimits == other.zoneLimits && ftp == other.ftp &&
                   recordings == other.recordings && modes == other.modes && pulseControl == other.pulseControl &&
                   pauses == other.pauses && plan == other.plan && templateId == other.templateId &&
                   resume == other.resume && resumed == other.resumed;
        }
    };
    struct Interrupted {
        qint64 begin = 0;
        QStringList files; // of the same training, the longest first
        Context context;
        TrainingInfo info;
    };

    void open();
    void findInterrupted();
    /**
     * source: the file to keep a copy of. exports: files of QZ with the same training, deleted with it. An imported
     * training has none, what it came from is never deleted.
     */
    QString add(const Training &training, const QString &source, const QStringList &exports, const Context &context,
                const QString &importedDevice = QString(), bool interrupted = false);
    static bool pedaled(const Training &training);
    void allowAgain(const QString &id);
    bool isDeleted(const QString &id) const;
    /** Touches no database, for any thread. */
    static Training read(const TrainingInfo &info, const QString &path);
    void endTracking();
    void writeContext();
    void trackPulseControl(const LiveState &live);
    void trackPause(const LiveState &live, qint64 now);

    TrainingImport *m_importer;
    TrainingComparison *m_comparison;
    TrainingSummary *m_summary;
    QString m_folder;
    QString m_exportFolder;
    QSqlDatabase m_database;
    Context m_context;
    Context m_stored;      // as it is in the table running
    QString m_oldRecording; // belongs to the training before
    QStringList m_earlierModes; // from before a reconnection
    QStringList m_earlierPulseControl;
    int m_earlierSeconds = 0;
    int m_lastSeconds = 0;
    qint64 m_pausedAt = 0; // ms, 0 while the training runs
    qint64 m_written = 0;  // ms, the last writeContext()
    bool m_over = false; // finished, the clock of the trainer has not started again
    qint64 m_begin = 0;    // of the running training in ms, 0 without one
    qint64 m_opened = 0;   // ms, files that are newer belong to this run of the app
    Interrupted m_interrupted;
};

#endif // MOBEATZ_TRAININGSTORE_H
