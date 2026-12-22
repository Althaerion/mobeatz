#ifndef MOBEATZ_REPLAY_H
#define MOBEATZ_REPLAY_H

#include "training.h"
#include "trainingplan.h"

#include <QObject>
#include <QVariantMap>

class MobeatzApp;

/**
 * Trains a stored training again (Nachfahren): its levels are the Vorgabe while it runs along as the Vorlage. Both are
 * set together, and when one of them is taken away the other one goes too.
 */
class Replay : public QObject {
    Q_OBJECT
    /** The training that is trained again, or was up to the end of its levels in this training. Empty without one. */
    Q_PROPERTY(QString id READ id NOTIFY changed)

  public:
    /** A level is held at least this long, s. What is shorter belongs to the sections around it. So the next level is
        always announced at least this long before it comes. */
    static constexpr int shortestSection = 20;

    explicit Replay(MobeatzApp *app) : QObject(), m_app(app) {}
    void connectSignals();

    /** Why it cannot be trained again, in German. Empty when it can. */
    static QString refusal(const Training &training);
    /** The levels as sections. Together they are as long as the training. */
    static QVector<PlanSection> sections(const QVector<double> &resistance);

    QString id() const { return m_id; }
    /** What starting it would mean, for the question before: refusal, text, canAllow (the app could set the levels). */
    Q_INVOKABLE QVariantMap offer(const QString &id) const;
    /** For the next training. allowed: the person lets the app set the resistance. False if it cannot be trained. */
    Q_INVOKABLE bool start(const QString &id, bool allowed);
    Q_INVOKABLE void stop();

  signals:
    void changed();

  private:
    void setId(const QString &id);

    MobeatzApp *m_app;
    QString m_id;
};

#endif // MOBEATZ_REPLAY_H
