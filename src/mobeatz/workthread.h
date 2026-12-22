#ifndef MOBEATZ_WORKTHREAD_H
#define MOBEATZ_WORKTHREAD_H

#include <QThread>
#include <functional>

// QThread::create() is missing in the Qt of the Android build
class WorkThread : public QThread {
public:
    explicit WorkThread(std::function<void()> work) : m_work(std::move(work)) {}

protected:
    void run() override { m_work(); }

private:
    const std::function<void()> m_work;
};

#endif // MOBEATZ_WORKTHREAD_H
