#ifndef MOBEATZ_BODYDATA_H
#define MOBEATZ_BODYDATA_H

#include <QDateTime>
#include <QObject>
#include <functional>

/** Weight, height, FTP and sex of the person, in QML "mobeatz.body". They are stored only in the settings of QZ, which
 *  computes with them: kilograms, centimeters and watts. What QZ writes there by itself (75 kg, 175 cm, 200 W, male)
 *  is not entered. Mobeatz adds when the values were changed and the weight confirmed, in milliseconds since 1970. */
class BodyData : public QObject {
    Q_OBJECT
    /** As shown in the fields, empty is not entered. */
    Q_PROPERTY(QString weight READ weight NOTIFY changed)
    Q_PROPERTY(QString height READ height NOTIFY changed)
    /** The highest power for about an hour, in watts. */
    Q_PROPERTY(QString ftp READ ftp NOTIFY changed)
    /** "Male", "Female" or empty, QZ knows only these. */
    Q_PROPERTY(QString sex READ sex NOTIFY changed)
    /** After how many days without a check it asks for the weight: 14, 30, 60 or 90, 0 is never. */
    Q_PROPERTY(int reminderDays READ reminderDays WRITE setReminderDays NOTIFY reminderDaysChanged)

  public:
    using Clock = std::function<qint64()>;
    explicit BodyData(Clock clock = QDateTime::currentMSecsSinceEpoch, QObject *parent = nullptr)
        : QObject(parent), m_clock(std::move(clock)) {}

    QString weight() const;
    QString height() const;
    QString ftp() const;
    QString sex() const;
    int reminderDays() const;
    void setReminderDays(int days);

    /** 0 is unknown: never entered, or entered before Mobeatz took notice of it. */
    qint64 weightChanged() const;
    qint64 heightChanged() const;
    qint64 weightConfirmed() const;

    /** Takes what was typed, all of it may be empty. Returns why it is refused, else an empty text. */
    Q_INVOKABLE QString save(const QString &weight, const QString &height, const QString &sex);

    /** The same with the FTP, nothing is stored if one of them is refused. */
    Q_INVOKABLE QString save(const QString &weight, const QString &height, const QString &sex, const QString &ftp);
    /** Only the FTP. */
    Q_INVOKABLE QString saveFtp(const QString &ftp);

    /** The weight is missing or was not checked for too long. */
    Q_INVOKABLE bool reminderDue() const;
    /** The typed weight, the same as before confirms it. Returns why it is refused, else an empty text. */
    Q_INVOKABLE QString answerReminder(const QString &weight);
    void confirmWeight();
    /** Asked without an answer: again the next day, for a missing weight after the chosen time. */
    Q_INVOKABLE void postponeReminder();

    /** Notices what the pages and profiles of QZ have changed. */
    void update();

    // For BodySync and Cycling. key: QZSettings::weight, height or ftp
    /** What is entered, in kilograms, centimeters or watts. NaN if it is missing. */
    static double number(const QString &key);
    static qint64 changedTime(const QString &key);
    /** Of the weight, 0 for the height: nobody asks for that. */
    static qint64 confirmedTime(const QString &key);
    static bool isPlausible(const QString &key, double number);
    /** Apart from what gets lost when an app rounds. */
    static bool isSame(const QString &key, double a, double b);
    /** A value that another app has got at this time. */
    void adopt(const QString &key, double number, qint64 time);

    /** Before a weight or height comes from elsewhere with its own times, or without any. */
    static void forgetTimes(const QString &key);

  signals:
    void changed();
    /** Apart from changed(), which resets the fields that somebody is typing in. */
    void reminderDaysChanged();

  private:
    QString check(const QString &weight, const QString &height) const;
    QString checkFtp(const QString &ftp) const;
    void write(const QString &key, const QString &text);
    bool isWithin(qint64 time, int days) const;

    Clock m_clock;
};

#endif // MOBEATZ_BODYDATA_H
