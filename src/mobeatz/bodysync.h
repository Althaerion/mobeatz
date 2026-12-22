#ifndef MOBEATZ_BODYSYNC_H
#define MOBEATZ_BODYSYNC_H

#include "bodydata.h"

#include <QJsonObject>
#include <QPointer>
#include <QTimer>

class HealthConnect;

/**
 * Keeps weight and height the same in Mobeatz and Health Connect: the newest entry counts, each on its own. In QML
 * "mobeatz.bodySync". It writes only what was changed here, so nothing goes back and forth: an adopted value is no change,
 * and neither is a value that another app repeats with a new time.
 */
class BodySync : public QObject {
    Q_OBJECT
    /** No value may change now: a training runs, or a page with a copy of the values is open. Made up for afterwards. */
    Q_PROPERTY(bool held READ held WRITE setHeld NOTIFY heldChanged)

  public:
    explicit BodySync(BodyData *body, BodyData::Clock clock = QDateTime::currentMSecsSinceEpoch, QObject *parent = nullptr);

    void setHealth(HealthConnect *health);
    bool held() const { return m_held; }
    void setHeld(bool held);

    /** Ends with checked(), at once if there is nothing to wait for. */
    Q_INVOKABLE void sync();

    /** Before values come from elsewhere, from a Datensicherung: what was seen before says nothing about them. */
    static void forget(const QString &key);

  signals:
    void heldChanged();
    /** What Health Connect knows is adopted, or it does not answer. */
    void checked();
    /** A value came from there, also after checked(). */
    void adopted();

  private:
    void onRead(const QJsonObject &body);
    void compare(const QString &key, const QJsonObject &known);

    BodyData *m_body;
    BodyData::Clock m_clock;
    QPointer<HealthConnect> m_health;
    QTimer m_deadline; // active while the answer is awaited
    bool m_held = false;
    bool m_again = false; // something was left out while it was held
};

#endif // MOBEATZ_BODYSYNC_H
