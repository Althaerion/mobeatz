#ifndef MOBEATZ_HEALTHCONNECT_H
#define MOBEATZ_HEALTHCONNECT_H

#include <QByteArray>
#include <QObject>
#include <QStringList>

class TrainingStore;
struct Training;

/**
 * Brings the finished trainings of the store to Health Connect and notes there what became of them, in
 * TrainingInfo::transferState: empty (never tried), "waiting", "sent" or "failed". The Android side is MobeatzHealth.kt.
 */
class HealthConnect : public QObject {
    Q_OBJECT
    /** ready, missing (permissions), update (Health Connect is old or not installed), unavailable, empty is unknown. */
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)
    /** Kinds of data without permission, in German. */
    Q_PROPERTY(QStringList missing READ missing NOTIFY statusChanged)
    /** Trainings that failed or wait, or arrived without data that had no permission. */
    Q_PROPERTY(int openCount READ openCount NOTIFY openCountChanged)

  public:
    explicit HealthConnect(TrainingStore *trainings, QObject *parent = nullptr);
    ~HealthConnect();

    QString status() const { return m_status; }
    QStringList missing() const { return m_missing; }

    /** Once when the app starts: sends what the last run could not finish. */
    void start();

    Q_INVOKABLE void refresh();
    /** Asks for the missing permissions, or opens the settings if Android does not let the app ask any more. */
    Q_INVOKABLE void requestPermissions();
    Q_INVOKABLE void openSettings();
    /** Also sends again. A simulated training is refused. */
    Q_INVOKABLE bool send(const QString &id);
    int openCount() const;
    Q_INVOKABLE void sendOpen();

  public slots:
    void onStatus(const QString &status, const QStringList &missing);
    void onResult(const QString &id, const QString &state, const QString &message);

  signals:
    void statusChanged();
    void openCountChanged();

  protected:
    // Android, in tests replaced
    virtual void transfer(const QString &id, const QByteArray &training);
    virtual void askAndroid(const char *method);

  private:
    static QByteArray toJson(const Training &training);
    QStringList openTrainings() const;
    void sendLater(const QStringList &ids);
    void sendNext();

    TrainingStore *m_trainings;
    QString m_status;
    QStringList m_missing;
    QStringList m_queue; // ids to send, one in every round of the event loop: each reads its file
};

#endif // MOBEATZ_HEALTHCONNECT_H
