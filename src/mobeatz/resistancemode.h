#ifndef MOBEATZ_RESISTANCEMODE_H
#define MOBEATZ_RESISTANCEMODE_H

#include <QObject>
#include <QString>

/**
 * A control that sets the resistance by itself to hold a value, as the bar beside the views shows it (ResistanceBar).
 * It has its own owner in ResistanceControl and sends only through that. When the person sets a level by hand, or
 * another one gets the permission, it learns that from ResistanceControl::changed.
 */
class ResistanceMode : public QObject {
    Q_OBJECT
    /** The function is switched on. Without it nothing of this is to be seen. */
    Q_PROPERTY(bool offered READ offered NOTIFY changed)
    Q_PROPERTY(State state READ state NOTIFY changed)
    /** What it does now, or why it pauses. One short sentence. */
    Q_PROPERTY(QString status READ status NOTIFY changed)
    /** Why start() is not possible now, empty if it is. */
    Q_PROPERTY(QString refusal READ refusal NOTIFY changed)

  public:
    enum State {
        Off,
        Active,
        Paused, ///< By the hand, a lost connection or anything else. Only start() goes on
    };
    Q_ENUM(State)

    explicit ResistanceMode(QObject *parent = nullptr) : QObject(parent) {}

    virtual QString id() const = 0;
    /** On its button, short: "Puls". */
    virtual QString name() const = 0;
    virtual bool offered() const = 0;
    virtual State state() const = 0;
    virtual int target() const = 0;
    virtual void setTarget(int target) = 0; ///< Keeps it within its limits, stores it
    virtual int targetStep() const { return 1; } ///< Of one tap
    virtual QString unit() const = 0;
    virtual QString status() const = 0;
    virtual QString refusal() const = 0;

    /** The person switches it on, or lets it go on after a pause. False when it is not possible. */
    Q_INVOKABLE virtual bool start() = 0;
    /** The level stays. */
    Q_INVOKABLE virtual void stop() = 0;

  signals:
    void changed();
};

#endif // MOBEATZ_RESISTANCEMODE_H
