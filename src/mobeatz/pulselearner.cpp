#include "pulselearner.h"

#include "appfunctions.h"
#include "progress.h"
#include "pulsecontrol.h"
#include "trainingstore.h"
#include "workthread.h"

#include <QTimer>

PulseLearner::~PulseLearner() {
    if (m_thread) {
        m_thread->requestInterruption();
        m_thread->wait();
        delete m_thread;
    }
}

void PulseLearner::setStore(TrainingStore *store) {
    m_store = store;
    // An import changes the store many times in a row
    connect(store, &TrainingStore::changed, this, [this] {
        if (m_waiting)
            return;
        m_waiting = true;
        QTimer::singleShot(100, this, [this] {
            m_waiting = false;
            update();
        });
    });
    update();
}

void PulseLearner::update() {
    if (m_thread || !m_store || !AppFunctions::isOn(QStringLiteral("pulseControl")))
        return; // looks again when the thread is done
    QStringList known;
    QVector<QPair<TrainingInfo, QString>> trainings; // the oldest first: the newest counts most
    for (const TrainingInfo &info : m_store->all()) {
        // The control is only for ellipticals, and the same pulse has other watts on a bike
        if (!Progress::counts(info) || info.device == QStringLiteral("cycling") || !(info.averagePower > 0) || !(info.averageHeart > 0))
            continue;
        trainings.prepend({info, m_store->pathOf(info.id)});
        known << QStringLiteral("%1 %2 %3 %4").arg(info.id).arg(info.seconds).arg(info.powerFactor).arg(info.cadenceFactor);
        if (trainings.size() == maximumCount)
            break;
    }
    if (known == m_known)
        return;
    m_known = known;
    m_thread = new WorkThread([this, trainings] {
        PulseModel model;
        for (const auto &[info, path] : trainings) {
            if (QThread::currentThread()->isInterruptionRequested())
                return;
            const Training training = TrainingStore::read(info, path);
            if (!training.isValid())
                continue;
            model.begin();
            model.learn(training);
        }
        QMetaObject::invokeMethod(this, [this, model] { m_control.setLearned(model); }, Qt::QueuedConnection);
    });
    connect(m_thread, &QThread::finished, this, [this] {
        m_thread->deleteLater();
        m_thread = nullptr;
        update(); // what has changed in the meantime
    });
    m_thread->start(QThread::LowPriority);
}
