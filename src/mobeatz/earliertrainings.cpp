#include "earliertrainings.h"

#include "appfunctions.h"
#include "livestate.h"
#include "trainingstore.h"
#include "workthread.h"

#include <QTimer>
#include <cmath>

struct EarlierTrainings::Job {
    TrainingInfo info;
    QString path;
};

EarlierTrainings::~EarlierTrainings() {
    if (m_thread) {
        m_thread->requestInterruption();
        m_thread->wait();
        delete m_thread;
    }
}

void EarlierTrainings::setStore(TrainingStore *store) {
    m_store = store;
    connect(store, &TrainingStore::changed, this, &EarlierTrainings::updateSoon);
    connect(store, &TrainingStore::finished, this, [this](const QString &id) {
        if (m_live.seconds() > 0)
            m_today = id;
    });
    updateSoon();
}

void EarlierTrainings::open() {
    if (m_open)
        return;
    m_open = true;
    update();
}

void EarlierTrainings::trainingStarted() {
    if (m_today.isEmpty())
        return;
    m_today.clear();
    updateSoon();
}

void EarlierTrainings::trainingResumed(const QString &id) {
    m_today = id;
    updateSoon();
}

// An import changes the store many times in a row
void EarlierTrainings::updateSoon() {
    if (m_waiting || !m_open)
        return;
    m_waiting = true;
    QTimer::singleShot(100, this, [this] {
        m_waiting = false;
        update();
    });
}

void EarlierTrainings::update() {
    if (!m_open || m_thread)
        return; // looks again when the thread is done
    const QVector<Job> jobs = publish();
    if (!jobs.isEmpty()) {
        m_thread = new WorkThread([this, jobs] {
            for (const Job &job : jobs) {
                if (QThread::currentThread()->isInterruptionRequested())
                    return;
                const Training training = TrainingStore::read(job.info, job.path);
                Course course;
                course.seconds = job.info.seconds;
                course.step = qMax(1, (training.power.size() + points - 1) / points);
                for (const QVariant &watts : Training::condensed(training.power, course.step, true))
                    course.power.append(watts.toDouble());
                QMetaObject::invokeMethod(this, [this, course, id = job.info.id] {
                    m_known.insert(id, course);
                    publish();
                    emit changed();
                }, Qt::QueuedConnection);
            }
        });
        connect(m_thread, &QThread::finished, this, [this] {
            m_thread->deleteLater();
            m_thread = nullptr;
            update(); // what has changed in the meantime
        });
        m_thread->start(QThread::LowPriority);
    }
    emit changed();
}

QVector<EarlierTrainings::Job> EarlierTrainings::publish() {
    QVector<Job> jobs;
    QHash<QString, Course> known;
    m_courses.clear();
    m_count = 0;
    double efficiency = 0;
    int withEfficiency = 0;
    const bool on = m_store && AppFunctions::isOn(QStringLiteral("history"));
    for (TrainingInfo &info : on ? m_store->all() : QList<TrainingInfo>()) { // the newest first
        if (!Progress::counts(info) || info.id == m_today)
            continue;
        if (m_count == maximumCount)
            break;
        m_count++;
        if (info.efficiency() > 0 && std::isfinite(info.efficiency())) {
            efficiency += info.efficiency();
            withEfficiency++;
        }
        const Course course = m_known.value(info.id);
        if (course.seconds != info.seconds) {
            info.powerFactor = info.cadenceFactor = 1; // applied below, a correction needs no file
            jobs.append({info, m_store->pathOf(info.id)});
            continue;
        }
        known.insert(info.id, course);
        QVariantList power;
        for (const double watts : course.power)
            power.append(watts * info.powerFactor);
        if (!power.isEmpty())
            m_courses.prepend(QVariantMap{{QStringLiteral("id"), info.id},
                                          {QStringLiteral("seconds"), info.seconds},
                                          {QStringLiteral("step"), course.step},
                                          {QStringLiteral("power"), power}});
    }
    m_known = known;
    m_efficiency = withEfficiency ? efficiency / withEfficiency : qQNaN();
    return jobs;
}
