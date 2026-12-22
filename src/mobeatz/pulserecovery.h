#ifndef MOBEATZ_PULSERECOVERY_H
#define MOBEATZ_PULSERECOVERY_H

#include <QObject>
#include <QPointer>
#include <QVariantMap>
#include <QVector>

class TrainingStore;
class bluetoothdevice;

/**
 * Measures the Pulserholung: by how many beats the pulse falls in the minute after a training, standing still. It begins
 * by itself with TrainingStore::finished(), when there is a fresh pulse of at least zone 2. The training is stored
 * already, only the value is added to it.
 */
class PulseRecovery : public QObject {
    Q_OBJECT
    /** Empty (nothing to show), measuring, measured, or failed: no pulse at the end that can be trusted. */
    Q_PROPERTY(QString state READ state NOTIFY changed)
    /** The training it belongs to. */
    Q_PROPERTY(QString trainingId READ trainingId NOTIFY changed)
    Q_PROPERTY(int secondsLeft READ secondsLeft NOTIFY changed)
    /** Now, in bpm. 0 without one. */
    Q_PROPERTY(int pulse READ pulse NOTIFY changed)
    /** In bpm at the end of the training and, once measured, a minute later. */
    Q_PROPERTY(int before READ before NOTIFY changed)
    Q_PROPERTY(int after READ after NOTIFY changed)
    /** In beats, 0 if the pulse has not fallen. Only once measured. */
    Q_PROPERTY(int drop READ drop NOTIFY changed)
    /** The last measurement before on the same machine: value, date. Empty without one and for a simulated training. */
    Q_PROPERTY(QVariantMap earlier READ earlier NOTIFY changed)

  public:
    static constexpr qint64 duration = 60000; // ms

    using QObject::QObject;

    QString state() const { return m_state; }
    QString trainingId() const { return m_id; }
    int secondsLeft() const;
    int pulse() const;
    int before() const { return m_before; }
    int after() const { return m_after; }
    int drop() const { return qMax(0, m_before - m_after); }
    QVariantMap earlier() const { return m_earlier; }

    void setStore(TrainingStore *store);
    /**
     * Called some times a second, also during the training. antHeartRate: the driver passes it on only while the trainer
     * sends, so it is needed besides. now: ms since 1970, the clock goes on while the phone sleeps.
     */
    void update(bluetoothdevice *device, int antHeartRate, qint64 now);
    /** Skipped, or its page is closed. A value that is there already stays with the training. */
    Q_INVOKABLE void cancel();

  signals:
    void changed();

  private:
    struct Sample {
        qint64 time;
        int value;
    };

    void begin(const QString &id);
    void finish();
    void add(int value);
    /** Of the last seconds before this time, 0 without enough values. */
    int mean(qint64 end) const;
    void emitChanges();

    QPointer<TrainingStore> m_store;
    QString m_state;
    QString m_id;
    int m_before = 0;
    int m_after = 0;
    QVariantMap m_earlier;
    QVector<Sample> m_samples; // one a second
    qint64 m_now = 0;
    qint64 m_begin = 0;
    qint64 m_sameSince = 0; // the pulse has not changed
    QPointer<bluetoothdevice> m_device;
    quint32 m_sequence = 0; // of the pulse of the device
    QVariantList m_shown;
};

#endif // MOBEATZ_PULSERECOVERY_H
