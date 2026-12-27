#ifndef MOBEATZ_RESISTANCECONTROL_H
#define MOBEATZ_RESISTANCECONTROL_H

#include <QObject>
#include <QPointer>
#include <QString>

#include "devices/bluetoothdevice.h"

/**
 * The one place that lets commands of the app for the resistance through to the trainer. Without the permission of the
 * person nothing goes out. One owner at a time has it: a plan, the controls by the pulse and by the power and the hand
 * exclude each other.
 * Nobody goes above the highest level of the person.
 *
 * It also watches the reported level after every command. When the person changes the level at the trainer, nothing
 * goes out until resume(). Trainers report late and pass the levels in between, that is no intervention.
 *
 * With a trainer that takes no levels, or when the person wants it so, the two regulations only say the level
 * (Halbautomatik): nothing goes out, wanted() tells it and the person sets it at the trainer. She takes some seconds and
 * passes the levels in between. Whatever level stands then is the one the regulation goes on with, never an intervention.
 *
 * A lost connection, or another trainer, takes the permission away: nobody knows what happened meanwhile. The hand takes
 * it, too. interrupted tells who had it, for a button that gives it back.
 */
class ResistanceControl : public QObject {
    Q_OBJECT
    Q_PROPERTY(Owner owner READ owner NOTIFY changed)
    /** Who had the permission when the connection was lost or the hand took it, until allow() is called again. */
    Q_PROPERTY(Owner interrupted READ interrupted NOTIFY changed)
    /** The trainer can set its resistance. False without a trainer. */
    Q_PROPERTY(bool controllable READ controllable NOTIFY changed)
    /** Why the trainer cannot set it, for the pages. Empty when it can. */
    Q_PROPERTY(QString refusal READ refusal NOTIFY changed)
    Q_PROPERTY(State state READ state NOTIFY changed)
    /** The commanded level, 0 without one. */
    Q_PROPERTY(int level READ level NOTIFY changed)
    /** The highest level that may be sent: that of the trainer, or a lower one of the person. */
    Q_PROPERTY(int highest READ highest NOTIFY changed)
    /** A regulation can work with it: the trainer tells its level. It may not take any. */
    Q_PROPERTY(bool regulable READ regulable NOTIFY changed)
    /** The next regulation that starts only says the level. Always so when the trainer takes none, else stored. */
    Q_PROPERTY(bool guides READ guides WRITE setGuides NOTIFY changed)
    /** The one that has the permission now does so. */
    Q_PROPERTY(bool guiding READ guiding NOTIFY changed)
    /** The level the person should set, 0 unless guiding. That of the trainer when it fits. */
    Q_PROPERTY(int wanted READ wanted NOTIFY changed)

  public:
    /** Who may set the resistance. */
    enum Owner { Nobody, Plan, HeartRate, Hand, Power };
    Q_ENUM(Owner)
    enum State {
        Idle,       ///< Nothing commanded since the permission or the connection
        Waiting,    ///< Sent, the trainer has not reported the level yet
        Following,  ///< The trainer reports the commanded level
        NoAnswer,   ///< The trainer did not react, or reports no level at all
        Intervened, ///< The person changed the level, nothing is sent until resume()
    };
    Q_ENUM(State)

    /** After a command the trainer has this long to arrive, ms. Until then levels on the way are no intervention. */
    static constexpr qint64 settlingTime = 10000;
    /** Another level has to last this long to count, ms. */
    static constexpr qint64 noticeTime = 2000;
    /** A trainer that comes nearer to the commanded level has this long for the next one on the way, ms. */
    static constexpr qint64 travelTime = 5000;
    /** While guiding: a level that was not wanted stands when it lasts this long, ms. In the recordings a person paused
        for 2 to 3 s on her way. */
    static constexpr qint64 standingTime = 4000;

    explicit ResistanceControl(QObject *parent = nullptr) : QObject(parent) {}
    /** The one of the app: homeform sends the programs of QZ through it. */
    static ResistanceControl *instance();

    Owner owner() const { return m_owner; }
    Owner interrupted() const { return m_interrupted; }
    State state() const { return m_state; }
    int level() const { return m_level; }
    bool controllable() const { return controllable(m_device); }
    /** Only for ellipticals. The driver horizontreadmill, which also runs some of them, sends no resistance:
        then the user can choose the other driver, see TrainerDriver. */
    static bool controllable(bluetoothdevice *device);
    QString refusal() const;
    /** The level the trainer reports, 0 while it has not reported one on this connection. */
    int reported() const;
    /** The level the trainer has or is on its way to, 0 while unknown. The next step begins here. */
    int expected() const;
    /** 0 when the trainer is not controllable, unless guiding. */
    int highest() const;
    bool regulable() const;
    bool guides() const;
    void setGuides(bool on);
    bool guiding() const { return m_guiding; }
    int wanted() const { return m_guiding ? m_wanted : 0; }
    /** The Höchststufe of the person, stored. A large one without. */
    static int maximumLevel();
    Q_INVOKABLE void setMaximumLevel(int level);
    /** The hand has it from a plan, whose next section takes it back. */
    bool returns() const { return m_owner == Hand && m_interrupted == Plan && !m_lost; }

    /** The person gives the permission, or takes it back with Nobody. Replaces the owner before. */
    Q_INVOKABLE void allow(Owner owner);
    /** This owner does not want it any more, also not back. Nothing happens to another one. */
    void release(Owner owner);
    /** The person wants this level, whoever sets it now. False without a controllable trainer. */
    bool setByHand(int level);
    /** Sends the level, at most the highest one of the trainer. False when it is not allowed or not possible now. */
    bool request(Owner owner, int level);
    /** Ends an intervention, the next request() is sent again. Only for the one who has the permission, or for a plan
        that lost it to the hand. */
    void resume(Owner owner);

    /** Reads the reported level. now: a clock in ms that never jumps. */
    void update(bluetoothdevice *device, qint64 now);

  public slots:
    // For the programs of QZ, as signals of trainprogram. They have the permission of a plan.
    void programSection() { resume(Plan); }
    void programResistance(resistance_t level) { request(Plan, level); }
    void programPower(int32_t power);

  signals:
    void changed();
    /** This level went to the trainer. */
    void sent(int level);
    /** Another level is wanted now while guiding, or that of the trainer fits. */
    void wantedChanged(int level, int wanted);
    /** The person set this level at the trainer. */
    void intervened(int level);

  private:
    void expect(int level);
    void want(int level);
    void follow(qint64 now); // the person, while guiding
    void setState(State state);

    QPointer<bluetoothdevice> m_device;
    bool m_connected = false;
    bool m_controllable = false; // as last told
    bool m_lost = false; // interrupted by a lost connection
    Owner m_owner = Nobody, m_interrupted = Nobody;
    State m_state = Idle;
    int m_level = 0;
    qint64 m_now = 0;
    int m_nearest = 0;      // so many levels were left on the way to the commanded one
    qint64 m_nearerAt = -1; // when that became fewer
    qint64 m_sentAt = -1; // the last command on this connection, -1 without one
    qint64 m_otherSince = -1; // the reported level differs since then
    int m_reportedBefore = 0; // when the level was sent, 0 for unknown
    bool m_held = false;      // the driver sends no level that the trainer still reports
    bool m_moved = false;     // the reported level changed since then
    int m_low = 0, m_high = 0; // the levels that late reports may still show
    // While guiding, m_level is the one that stands
    bool m_guiding = false;
    int m_wanted = 0;
    int m_seen = 0; // reported last
    qint64 m_seenSince = 0;
};

#endif // MOBEATZ_RESISTANCECONTROL_H
