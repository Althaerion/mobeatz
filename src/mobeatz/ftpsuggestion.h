#ifndef MOBEATZ_FTPSUGGESTION_H
#define MOBEATZ_FTPSUGGESTION_H

#include <QDateTime>
#include <QObject>
#include <QPointer>

class BodyData;
class TrainingStore;

/**
 * Suggests a higher FTP, in QML "mobeatz.ftpSuggestion": 95 percent of the best 20 minutes on a bike in the last weeks,
 * if that is above the entered one. Nothing changes before accept().
 *
 * Only trainings count that a real bike has recorded: with a raw recording, which neither a simulator nor an imported
 * file has, and not excluded from comparisons. The watts of other trainers are not comparable with those of a bike.
 */
class FtpSuggestion : public QObject {
    Q_OBJECT
    /** The FTP suggested, 0 without a suggestion. */
    Q_PROPERTY(int watts READ watts NOTIFY changed)
    /** The one it would replace. */
    Q_PROPERTY(int current READ current NOTIFY changed)
    /** Average of the best 20 minutes in W, and when that was. */
    Q_PROPERTY(int best READ best NOTIFY changed)
    Q_PROPERTY(QDateTime date READ date NOTIFY changed)

  public:
    static constexpr int days = 90; ///< Older trainings say little about now

    explicit FtpSuggestion(BodyData *body, QObject *parent = nullptr);
    void setStore(TrainingStore *store);

    int watts() const { return m_watts; }
    int current() const { return m_current; }
    int best() const { return m_best; }
    QDateTime date() const { return m_date; }

    Q_INVOKABLE void accept();
    /** Not again, unless there is a higher one. */
    Q_INVOKABLE void decline();

  signals:
    void changed();

  private:
    void update();

    BodyData *m_body;
    QPointer<TrainingStore> m_store;
    int m_watts = 0;
    int m_current = 0;
    int m_best = 0;
    QDateTime m_date;
};

#endif // MOBEATZ_FTPSUGGESTION_H
