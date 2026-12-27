#ifndef MOBEATZ_ANDROIDSOUNDINPUT_H
#define MOBEATZ_ANDROIDSOUNDINPUT_H

#include "soundinput.h"

#include <QSharedPointer>
#include <atomic>

/** What a class in Java hears: MusicMicrophone.java or PhoneSound.java, both have the same methods. Android wants the
    same permission for both. */
class AndroidSoundInput : public SoundInput {
  public:
    /** The microphone inside the phone, never the one of a headset. There is none without Android. */
    static SoundInput *microphone();
    /** What the phone plays, also in a headset. There is none without Android. */
    static SoundInput *phoneSound();
#ifdef Q_OS_ANDROID
    ~AndroidSoundInput() override;
    void start(bool inTraining) override;
    void stop() override;
    State state() override;
    QString problem() const override { return m_problem; }
    QVector<SoundPiece> read() override;

  protected:
    struct Problems {
        QString denied;     ///< The person has not allowed it
        QString notStarted;
        QString ended;      ///< By Android
    };
    AndroidSoundInput(const char *javaClass, const Problems &problems) : m_class(javaClass), m_problems(problems) {}
    const char *javaClass() const { return m_class; }

  private:
    enum Answer { Open, Granted, Denied };
    void open();

    const char *m_class;
    Problems m_problems;
    State m_state = Off;
    bool m_inTraining = false;
    QString m_problem;
    QSharedPointer<std::atomic<int>> m_answer; // of the person, set on a thread of Android
#endif
};

#endif // MOBEATZ_ANDROIDSOUNDINPUT_H
