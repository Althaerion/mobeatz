#ifndef MOBEATZ_BACKUP_H
#define MOBEATZ_BACKUP_H

#include "planstore.h"
#include "trainingstore.h"

#include <QObject>
#include <QPointer>
#include <QThread>
#include <QVariantMap>
#include <atomic>
#include <functional>
#ifdef Q_OS_ANDROID
#include <QAndroidActivityResultReceiver>
#endif

/**
 * The Datensicherung: writes everything into one file (BackupFile) and brings back from it what is missing here. What
 * is here is never changed. The work with the files is done in a thread of its own, one thing at a time.
 */
class Backup : public QObject
#ifdef Q_OS_ANDROID
    , private QAndroidActivityResultReceiver
#endif
{
    Q_OBJECT
    /** Empty, saving, saved, checking, ready (the chosen file is fine, see content), restoring, restored or failed. */
    Q_PROPERTY(QString state READ state NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    /** The last work was to save, else to restore. What failed belongs to that. */
    Q_PROPERTY(bool saving READ saving NOTIFY changed)
    /** What went wrong, in German. */
    Q_PROPERTY(QString error READ error NOTIFY changed)
    /**
     * ready: created (date), trainings (in the file), added (missing here), deleted (missing, deleted here on purpose),
     * hasSettings. saved: trainings, missing (without their FIT file), missingPlans and missingRecordings (could not be
     * read). restored: added, plans, recordings, settings.
     */
    Q_PROPERTY(QVariantMap content READ content NOTIFY changed)
    /** Trainings that are in no Datensicherung, without the simulated ones. */
    Q_PROPERTY(int unsaved READ unsaved NOTIFY unsavedChanged)

  public:
    /** Brings the finished file to where the person wants it, on the thread of the work. False if that failed. */
    using Delivery = std::function<bool(const QString &file)>;

    Backup(TrainingStore *trainings, PlanStore *plans, QObject *parent = nullptr);
    ~Backup();

    QString state() const { return m_state; }
    bool busy() const { return m_thread != nullptr; }
    bool saving() const { return m_saving; }
    QString error() const { return m_error; }
    QVariantMap content() const { return m_content; }
    int unsaved() const;

    /**
     * With a delivery the file is only there until it was delivered. discard: gives the place of the delivery up, called
     * on the thread of the work when there is nothing to deliver.
     */
    void save(const QString &file, const Delivery &deliver = {}, const std::function<void()> &discard = {});
    /** Checks a file. It is only read. fetch: brings it there before, then it is removed by close(). */
    void open(const QString &file, const Delivery &fetch = {});
    /** Brings back what is missing. settings: also the settings, from the next start on (applySettings()). */
    Q_INVOKABLE void restore(bool settings, bool deleted);
    /** Forgets the result and the chosen file. */
    Q_INVOKABLE void close();
    /** Asks with the dialog of Android where to save, or for the file to restore. Only there. */
    Q_INVOKABLE void pickTarget();
    Q_INVOKABLE void pickSource();

    /**
     * If a setting may be in a Datensicherung. A list of what is allowed: all numbers and switches of QZ, of its texts
     * only the known harmless ones, and what Mobeatz stores. Never what looks like an account.
     */
    static bool isAllowed(const QString &key);
    /** Writes the settings of a restored Datensicherung. At the start, before anything reads them. */
    static void applySettings();

  signals:
    void changed();
    void unsavedChanged();

  private:
    struct Found; // in a checked file
    struct Restored;

    void work(const QString &state, const std::function<void()> &job, const std::function<void()> &done);
    void finish(const QString &state, const QVariantMap &content = {});
    void fail(const QString &error);
    void describe();
    bool insert(const Restored &restored, bool deleted, int *added);
    void markSaved(const QStringList &ids);
    static QStringList savedIds();

    QPointer<TrainingStore> m_trainings;
    QPointer<PlanStore> m_plans;
    QString m_state;
    QString m_error;
    QVariantMap m_content;
    bool m_saving = false;
    QThread *m_thread = nullptr;
    std::atomic_bool m_canceled{false};
    QString m_file;
    bool m_fetched = false; // m_file is a copy
    QSharedPointer<Found> m_found;
#ifdef Q_OS_ANDROID
    void handleActivityResult(int request, int result, const QAndroidJniObject &data) override;
#endif
};

#endif // MOBEATZ_BACKUP_H
