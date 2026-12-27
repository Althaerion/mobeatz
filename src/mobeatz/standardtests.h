#ifndef MOBEATZ_STANDARDTESTS_H
#define MOBEATZ_STANDARDTESTS_H

#include "standardtest.h"

#include <QHash>
#include <QObject>
#include <QPointer>
#include <QVariantMap>

class LiveState;
class TrainingStore;
class bluetoothdevice;

/** Follows the running Standardtest, notes it with the stored training and compares the stored ones. */
class StandardTests : public QObject {
    Q_OBJECT
    /** The highest level to choose, the highest the app may set if it can set any. */
    Q_PROPERTY(int highestLevel READ highestLevel NOTIFY changed)
    /** A training has begun and is not stored yet: a test in it would not start fresh. */
    Q_PROPERTY(bool trainingBegun READ trainingBegun NOTIFY changed)

  public:
    explicit StandardTests(QObject *parent = nullptr) : QObject(parent) {}
    void setStore(TrainingStore *store);

    int highestLevel() const { return m_highestLevel; }
    bool trainingBegun() const { return m_trainingBegun; }

    /** After LiveState::update(). now: a clock in ms that never jumps. */
    void update(const LiveState &live, bluetoothdevice *device, qint64 now);
    /** The training goes on (Fortsetzen), plan: TrainingInfo::plan. A test in the middle does not count any more. */
    void resume(const QString &plan, const LiveState &live);
    /** The test of the current training, level 0 without one. */
    const StandardTest::Run &run() const { return m_run; }

    /** The id of the Vorgabe for MobeatzApp::loadPlan(). */
    Q_INVOKABLE QString planId(int level) const { return StandardTest::plan(level).id; }
    /** Of a Vorgabe, 0 if it is no Standardtest. */
    Q_INVOKABLE int levelOf(const QString &plan) const { return StandardTest::levelOf(plan); }
    /** The level of the last test, 0 before the first one. simulated: of the simulator. */
    Q_INVOKABLE int lastLevel(bool simulated) const;
    /** What a test at this level would be compared with, one or two sentences. */
    Q_INVOKABLE QString outlook(int level, bool simulated) const;
    /** The newest test at this level that counts, else the newest one. Empty without one. */
    Q_INVOKABLE QString latest(int level, bool simulated) const;
    Q_INVOKABLE bool isTest(const QString &id) const;
    /**
     * One test: level, counts, reasons, levelReported, power, heart, efficiency, firstHeart, secondHeart, heartRise,
     * comparison (with the test before) and trend (sentences, can be empty), change (1 better, -1 worse, 0), and
     * "others": the last tests at this level, newest first, with start and difference (why it is not compared).
     * Empty if the training is none.
     */
    Q_INVOKABLE QVariantMap result(const QString &id) const;

  signals:
    void changed();

  private:
    /** At this level, newest first. */
    QList<TrainingInfo> tests(int level, bool simulated) const;
    StandardTest::Result resultOf(const TrainingInfo &info) const;
    void store(const QString &id, bool isNew);

    TrainingStore *m_store = nullptr;
    QPointer<bluetoothdevice> m_device;
    mutable QHash<QString, StandardTest::Result> m_results; // reading a file takes long
    StandardTest::Run m_run;
    QString m_storedId; // of m_run, empty before it is stored
    bool m_started = false; // the plan of the test
    bool m_lost = false;    // the connection, since the last seconds
    bool m_trainingBegun = false;
    int m_highestLevel = 100;
    int m_seconds = 0;
    qint64 m_now = 0;
    qint64 m_pause[2] = {}; // ms, warming up and scored
};

#endif // MOBEATZ_STANDARDTESTS_H
