#ifndef MOBEATZ_EVALUATIONSTATE_H
#define MOBEATZ_EVALUATIONSTATE_H

#include "evaluation.h"

#include <QObject>
#include <QPointer>
#include <QStringList>
#include <QVariantList>

class bluetoothdevice;

/** The evaluation mode of the connected trainer for QML: what it sends, where the shown values come from. */
class EvaluationState : public QObject {
    Q_OBJECT
    /** The driver supports the modes. */
    Q_PROPERTY(bool enabled READ enabled NOTIFY changed)
    /** Id of the mode, see Evaluation::id(). */
    Q_PROPERTY(QString mode READ mode NOTIFY changed)
    /** All modes: id, name. */
    Q_PROPERTY(QVariantList modes READ modes CONSTANT)
    /** The mode is kept for this trainer. Not without an address, as in the simulator. */
    Q_PROPERTY(bool remembered READ remembered NOTIFY changed)
    /** The driver that decodes the trainer. */
    Q_PROPERTY(QString driver READ driver NOTIFY changed)
    /** Power, cadence and resistance: metric (id in LiveState), raw (text), source (text of the shown value). */
    Q_PROPERTY(QVariantList values READ values NOTIFY changed)
    /** Gains, offsets and the cap of QZ that are set and change the values now. */
    Q_PROPERTY(QStringList gains READ gains NOTIFY changed)

  public:
    /** What the pages call this mode. */
    static QString name(Evaluation::Mode mode);
    explicit EvaluationState(QObject *parent = nullptr) : QObject(parent) {}

    bool enabled() const { return m_state.enabled; }
    QString mode() const { return m_state.mode; }
    QVariantList modes() const;
    bool remembered() const { return m_state.remembered; }
    QString driver() const { return m_state.driver; }
    QVariantList values() const { return m_state.values; }
    QStringList gains() const { return m_state.gains; }

    Q_INVOKABLE void setMode(const QString &id);

    /** Reads the device, null without one. Called some times a second by MobeatzApp. */
    void update(bluetoothdevice *device);

  signals:
    void changed();

  private:
    struct State {
        bool enabled = false;
        QString mode;
        bool remembered = false;
        QString driver;
        QVariantList values;
        QStringList gains;
        bool operator==(const State &other) const;
    };
    QPointer<bluetoothdevice> m_device;
    State m_state;
};

#endif // MOBEATZ_EVALUATIONSTATE_H
