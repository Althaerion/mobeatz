#ifndef MOBEATZ_RESISTANCEBAR_H
#define MOBEATZ_RESISTANCEBAR_H

#include "resistancecontrol.h"
#include "resistancemode.h"

#include <QObject>
#include <QVariantList>
#include <QVector>

/**
 * The Widerstandsleiste beside every view: who sets the resistance (Betriebsart), the level with minus and plus, the
 * target of a regulation, and in one sentence what happens. It sends nothing itself.
 */
class ResistanceBar : public QObject {
    Q_OBJECT
    /** The trainer can be controlled. Stays as it is while the connection is broken: the views do not jump then. */
    Q_PROPERTY(bool offered READ offered NOTIFY changed)
    /** id and name of all that can be chosen now, "hand" is the first. */
    Q_PROPERTY(QVariantList modes READ modes NOTIFY modesChanged)
    /** id of the chosen one, or "plan" as long as a plan has or had the permission. */
    Q_PROPERTY(QString mode READ mode NOTIFY changed)
    /** The one the trainer has or is on its way to, 0 while unknown. */
    Q_PROPERTY(int level READ level NOTIFY changed)
    Q_PROPERTY(bool canLower READ canLower NOTIFY changed)
    Q_PROPERTY(bool canRaise READ canRaise NOTIFY changed)
    /** The regulation only says the level (ResistanceControl::guiding): wanted takes the place of minus and plus. */
    Q_PROPERTY(bool guiding READ guiding NOTIFY changed)
    /** The level the person should set. */
    Q_PROPERTY(int wanted READ wanted NOTIFY changed)
    /** How far that is: "noch +3", "noch −2" or "passt". */
    Q_PROPERTY(QString missing READ missing NOTIFY changed)
    /** Down, that matters more. */
    Q_PROPERTY(bool lowering READ lowering NOTIFY changed)
    /** Of a regulation, 0 without one. */
    Q_PROPERTY(int target READ target NOTIFY changed)
    Q_PROPERTY(QString unit READ unit NOTIFY changed)
    Q_PROPERTY(QString status READ status NOTIFY changed)
    /** The status needs attention. */
    Q_PROPERTY(bool warning READ warning NOTIFY changed)
    /** Of the one button. See act(). */
    Q_PROPERTY(QString action READ action NOTIFY changed)
    Q_PROPERTY(bool canAct READ canAct NOTIFY changed)

  public:
    ResistanceBar(ResistanceControl *control, const QVector<ResistanceMode *> &regulations, QObject *parent = nullptr);

    bool offered() const { return m_offered; }
    QVariantList modes() const;
    QString mode() const;
    int level() const { return m_control->expected(); }
    bool canLower() const { return m_control->controllable() && !guiding() && level() > 1; }
    bool canRaise() const { return m_control->controllable() && !guiding() && level() > 0 && level() < m_control->highest(); }
    bool guiding() const { return m_control->guiding(); }
    int wanted() const { return m_control->wanted(); }
    QString missing() const;
    bool lowering() const { return guiding() && wanted() < level(); }
    int target() const;
    QString unit() const;
    QString status() const;
    bool warning() const;
    QString action() const;
    bool canAct() const;

    /** Shows this one. A regulation begins only with start(), another one that is active ends. */
    Q_INVOKABLE void choose(const QString &mode);
    /** Minus or plus: one level by hand. A regulation or a plan pauses. */
    Q_INVOKABLE void step(int direction);
    Q_INVOKABLE void changeTarget(int direction);
    /** The button: stops, or lets it go on. False when the page with the settings should open instead. */
    Q_INVOKABLE bool act();

    /** After ResistanceControl::update() and the regulations. */
    void update(bluetoothdevice *device);

  signals:
    void changed();
    void modesChanged();

  private:
    ResistanceMode *current() const;
    /** What is chosen can work with this trainer: the hand sets the level by the app, a regulation may only say it. */
    bool usable() const { return m_control->controllable() || (current() && m_control->guides()); }
    bool planWaits() const { return !current() && m_control->interrupted() == ResistanceControl::Plan; }
    void refresh();

    ResistanceControl *m_control;
    QVector<ResistanceMode *> m_regulations;
    ResistanceMode *m_chosen = nullptr; // null for the hand
    bool m_offered = false;
    bool m_connected = false;
    QVariantList m_shown, m_shownModes; // all of the above, when the signals were sent last
};

#endif // MOBEATZ_RESISTANCEBAR_H
