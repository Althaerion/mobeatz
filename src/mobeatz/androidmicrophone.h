#ifndef MOBEATZ_ANDROIDMICROPHONE_H
#define MOBEATZ_ANDROIDMICROPHONE_H

#include "soundinput.h"

#include <QSharedPointer>
#include <atomic>

/** The microphone inside the phone, never the one of a headset, see MusicMicrophone.java. */
class AndroidMicrophone : public SoundInput {
  public:
    /** The microphone of this system: there is none without Android. */
    static SoundInput *create();
#ifdef Q_OS_ANDROID
    ~AndroidMicrophone() override;
    QString obstacle() const override;
    void start(bool inTraining) override;
    void stop() override;
    State state() override;
    QString problem() const override { return m_problem; }
    QVector<SoundPiece> read() override;

  private:
    enum Answer { Open, Granted, Denied };
    void open();

    State m_state = Off;
    bool m_inTraining = false;
    QString m_problem;
    QSharedPointer<std::atomic<int>> m_answer; // of the person, set on a thread of Android
#endif
};

#endif // MOBEATZ_ANDROIDMICROPHONE_H
